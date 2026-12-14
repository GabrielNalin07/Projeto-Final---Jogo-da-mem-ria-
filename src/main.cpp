

#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <Bounce2.h>

const char *WIFI_SSID = "SENAI EDUCACIONAL";
const char *WIFI_PASSWORD = "info@134";
const char *MQTT_SERVER = "broker.emqx.io";
const int MQTT_PORT = 1883;

// Topicos (os mesmos da central). Broker publico: troque "blackout" por um
// nome so seu IGUAL EM TODOS OS CODIGOS
#define EQUIPE "blackout"
const char *TOPICO_RESULTADO = EQUIPE "/memoria/resultado";
const char *TOPICO_NOVA_PARTIDA = EQUIPE "/central/nova_partida";
const char *TOPICO_FRAGMENTOS = EQUIPE "/central/fragmentos";
const char *TOPICO_PEDIDO = EQUIPE "/central/pedido";

#define LED_AZUL 14
#define LED_VERMELHO 21
#define LED_VERDE 26
#define LED_AMARELO 19

#define BOTAO_AZUL 13
#define BOTAO_VERMELHO 15
#define BOTAO_VERDE 25
#define BOTAO_AMARELO 22

#define BUZZER 4

const int leds[] = {
    LED_AZUL, LED_VERMELHO, LED_VERDE, LED_AMARELO};

const int totalRodadas = 4;
const int rodadas[] = {2, 3, 4, 5};

int sequencia[5];

int rodada = 0;
int posicao = 0;
int indiceSequencia = 0;
int ultimoBotao = -1;

// Estados: 0 a 10 sao os do jogo; os da partida sao:
// 11 = sem partida: a central ainda nao comecou (LEDs apagados)
// 12 = esperando a vez: outra missao vem antes (LEDs apagados)
// 13 = missao liberada: os 4 LEDs piscam ate alguem apertar um botao
int estado = 11;

unsigned long tempoAnterior = 0;

const unsigned long tempoLED = 750;
const unsigned long tempoIntervalo = 350;
const unsigned long tempoEntreFases = 1800;
const unsigned long tempoErro = 1500;
const unsigned long tempoResposta = 150;

Bounce2::Button botaoAzul = Bounce2::Button();
Bounce2::Button botaoVermelho = Bounce2::Button();
Bounce2::Button botaoVerde = Bounce2::Button();
Bounce2::Button botaoAmarelo = Bounce2::Button();

WiFiClient espClient;
PubSubClient mqtt(espClient);

unsigned long ultimaTentativaWifi = 0;
unsigned long ultimaTentativaMqtt = 0;
unsigned long esperaMqtt = 3000; // cresce ate 15 s enquanto o broker nao responde
bool wifiAvisado = false;

int errosPendentes = 0;
bool conclusaoPendente = false;
bool aguardandoConfirmacao = false; // vitoria enviada, central ainda nao confirmou
unsigned long ultimoEnvioConclusao = 0;
const unsigned long REENVIO_CONCLUSAO_MS = 5000;

String partidaAtual = ""; // id da partida (vem da central); "" = sem partida

// Ultimos fragmentos recebidos (podem chegar antes do aviso da partida)
String fragPartida = "";
bool fragMemoria = false;   // a central ja mostra o fragmento da memoria
String fragAtiva = "todas"; // missao liberada agora pela central

void apagarLeds();
void acenderTodos(bool aceso);
bool algumBotaoApertado();
void gerarSequencia();
void apresentarSequencia();
void aguardarJogador();
void validarResposta();
void registrarErro();
bool enviarEvento(const char *evento);
void enviarPendentes();
void reiniciarJogo();
void liberarMissao();
void comecarPartida(const String &id);
void pararSemPartida();
void marcarConcluida();
void aplicarEstadoCentral();
void callback(char *topic, byte *payload, unsigned int length);
void pedirEstado();
void manterConexao();
void verificarSerial();
void apitoInicioFim();
void apitoErro();

//inicio e fim
void apitoInicioFim()
{
  tone(BUZZER, 1000);
  delay(180);
  noTone(BUZZER);
}

//erro
void apitoErro()
{
  tone(BUZZER, 1800);
  delay(100);
  noTone(BUZZER);
  delay(100);
  tone(BUZZER, 1800);
  delay(100);
  noTone(BUZZER);
}

void apagarLeds()
{
  digitalWrite(LED_AZUL, LOW);
  digitalWrite(LED_VERMELHO, LOW);
  digitalWrite(LED_VERDE, LOW);
  digitalWrite(LED_AMARELO, LOW);
}



void acenderTodos(bool aceso)
{
  for (int i = 0; i < 4; i++)
  {
    digitalWrite(leds[i], aceso ? HIGH : LOW);
  }
}

bool algumBotaoApertado()
{
  return botaoAzul.fell() || botaoVermelho.fell() ||
         botaoVerde.fell() || botaoAmarelo.fell();
}

void gerarSequencia()
{
  if (indiceSequencia < rodadas[totalRodadas - 1])
  {
    sequencia[indiceSequencia] = random(0, 4);
    indiceSequencia++;
  }
  else
  {
    indiceSequencia = 0;
    estado = 1;

    Serial.print("Rodada: ");
    Serial.println(rodada + 1);
  }
}

void apresentarSequencia()
{
  if (indiceSequencia < rodadas[rodada])
  {
    apagarLeds();

    if (sequencia[indiceSequencia] == 0)
    {
      digitalWrite(LED_AZUL, HIGH);
    }

    if (sequencia[indiceSequencia] == 1)
    {
      digitalWrite(LED_VERMELHO, HIGH);
    }

    if (sequencia[indiceSequencia] == 2)
    {
      digitalWrite(LED_VERDE, HIGH);
    }

    if (sequencia[indiceSequencia] == 3)
    {
      digitalWrite(LED_AMARELO, HIGH);
    }

    tempoAnterior = millis();
    estado = 2;
  }
  else
  {
    apagarLeds();
    posicao = 0;
    estado = 3;

    Serial.println("Sua vez!");
  }
}

void aguardarJogador()
{
  if (botaoAzul.fell())
  {
    ultimoBotao = 0;
    digitalWrite(LED_AZUL, HIGH);
    estado = 4;
    tempoAnterior = millis();
  }
  else if (botaoVermelho.fell())
  {
    ultimoBotao = 1;
    digitalWrite(LED_VERMELHO, HIGH);
    estado = 4;
    tempoAnterior = millis();
  }
  else if (botaoVerde.fell())
  {
    ultimoBotao = 2;
    digitalWrite(LED_VERDE, HIGH);
    estado = 4;
    tempoAnterior = millis();
  }
  else if (botaoAmarelo.fell())
  {
    ultimoBotao = 3;
    digitalWrite(LED_AMARELO, HIGH);
    estado = 4;
    tempoAnterior = millis();
  }
}

void validarResposta()
{
  if (millis() - tempoAnterior >= tempoResposta)
  {
    apagarLeds();

    if (ultimoBotao == sequencia[posicao])
    {
      Serial.println("Resposta correta!");
      posicao++;

      if (posicao >= rodadas[rodada])
      {
        estado = 5;
      }
      else
      {
        estado = 3;
      }
    }
    else
    {
      Serial.println("Resposta incorreta! (+10 s na central)");
      apitoErro();
      registrarErro();
      estado = 6;
      tempoAnterior = millis();
    }
  }
}

// Toda mensagem leva o id da partida: sem ele a central ignora (e o
// fragmento nunca aparecia na tela dela)
bool enviarEvento(const char *evento)
{
  if (!mqtt.connected() || partidaAtual.length() == 0)
  {
    return false;
  }

  JsonDocument doc;
  doc["disp"] = "ESP-Memoria";
  doc["evento"] = evento;
  doc["partida"] = partidaAtual;

  char mensagem[160];
  serializeJson(doc, mensagem);

  bool enviado = mqtt.publish(TOPICO_RESULTADO, mensagem);

  if (enviado)
  {
    Serial.print("Enviado para a central: ");
    Serial.println(mensagem);
  }

  return enviado;
}

// Envia o que ficou guardado (sem conexao) e reenvia a vitoria a cada 5 s
// ate a central confirmar (o fragmento da memoria aparece nos fragmentos)
void enviarPendentes()
{
  while (errosPendentes > 0 && enviarEvento("erro"))
  {
    errosPendentes--;
  }

  if (conclusaoPendente && enviarEvento("missao_concluida"))
  {
    conclusaoPendente = false;
    aguardandoConfirmacao = true;
    ultimoEnvioConclusao = millis();
  }

  if (aguardandoConfirmacao &&
      millis() - ultimoEnvioConclusao >= REENVIO_CONCLUSAO_MS &&
      enviarEvento("missao_concluida"))
  {
    ultimoEnvioConclusao = millis();
  }
}

void registrarErro()
{
  errosPendentes++;
  enviarPendentes();
}

// Partida nova: zera o jogo e espera a vez da memoria
void reiniciarJogo()
{
  apagarLeds();
  rodada = 0;
  posicao = 0;
  indiceSequencia = 0;
  ultimoBotao = -1;
  errosPendentes = 0;
  conclusaoPendente = false;
  aguardandoConfirmacao = false;
  estado = 12;
  Serial.println("Nova partida: jogo da memoria esperando a sua vez.");
}

// A vez da memoria chegou: apita e pisca ate alguem apertar um botao
void liberarMissao()
{
  estado = 13;
  Serial.println("Missao da memoria liberada! Aperte um botao para comecar.");
  apitoInicioFim();
}

void comecarPartida(const String &id)
{
  partidaAtual = id;
  reiniciarJogo();

  // Partida de teste (sem central): ja comeca liberada
  if (id == "teste")
  {
    liberarMissao();
  }
}

// A central esta esperando o inicio: modulo parado
void pararSemPartida()
{
  partidaAtual = "";
  apagarLeds();
  errosPendentes = 0;
  conclusaoPendente = false;
  aguardandoConfirmacao = false;
  estado = 11;
  Serial.println("Aguardando a central comecar a partida.");
}

// A central ja registrou a memoria (confirmacao, ou modulo reiniciado)
void marcarConcluida()
{
  if (aguardandoConfirmacao)
  {
    Serial.println("Central confirmou a missao da memoria.");
  }

  errosPendentes = 0;
  conclusaoPendente = false;
  aguardandoConfirmacao = false;

  if (estado != 8)
  {
    apagarLeds();
    Serial.println("Missao da memoria ja concluida nesta partida.");
    estado = 8;
  }
}

// Fragmentos da central: confirmacao da missao e vez de cada missao
// (fragAtiva = "todas" quando a central nao usa sequencia)
void aplicarEstadoCentral()
{
  if (fragMemoria)
  {
    marcarConcluida();
    return;
  }

  bool liberada = fragAtiva == "todas" || fragAtiva == "memoria";

  if (liberada && estado == 12)
  {
    liberarMissao();
  }
  else if (!liberada && estado != 11 && estado != 12 && estado != 7 && estado != 8)
  {
    apagarLeds();
    estado = 12; // a central diz que ainda nao e a vez da memoria
  }
}

void callback(char *topic, byte *payload, unsigned int length)
{
  JsonDocument doc;

  if (deserializeJson(doc, payload, length))
  {
    return; // mensagem invalida: ignora
  }

  const char *id = doc["partida"] | "";

  if (strcmp(topic, TOPICO_NOVA_PARTIDA) == 0)
  {
    const char *msg = doc["msg"] | "";

    if (strcmp(msg, "aguardando_inicio") == 0)
    {
      // A partida de teste (comando T) continua ate a central comecar uma
      if (estado != 11 && partidaAtual != "teste")
      {
        pararSemPartida();
      }
    }
    else if (id[0] != '\0' && partidaAtual != id)
    {
      comecarPartida(id); // a mesma partida repetida e ignorada

      // Os fragmentos desta partida chegaram antes do aviso
      if (fragPartida == id)
      {
        aplicarEstadoCentral();
      }
    }
  }
  else if (strcmp(topic, TOPICO_FRAGMENTOS) == 0)
  {
    // Guarda mesmo de outra partida (o aviso da partida pode vir depois)
    const char *memoria = doc["memoria"] | "-";
    fragPartida = id;
    fragMemoria = memoria[0] >= '0' && memoria[0] <= '9';
    fragAtiva = doc["ativa"] | "todas";

    if (partidaAtual.length() > 0 && partidaAtual == id)
    {
      aplicarEstadoCentral();
    }
  }
}

// Pede o estado da partida a central, que responde com o aviso e os
// fragmentos (nao depende das mensagens retidas do broker)
void pedirEstado()
{
  JsonDocument doc;
  doc["disp"] = "ESP-Memoria";
  doc["msg"] = "pedido_estado";
  doc["partida"] = partidaAtual;

  char mensagem[128];
  serializeJson(doc, mensagem);
  mqtt.publish(TOPICO_PEDIDO, mensagem);
}

void manterConexao()
{
  if (WiFi.status() != WL_CONNECTED)
  {
    wifiAvisado = false;

    // O ESP32 ja tenta reconectar sozinho; aqui so um empurrao a cada 30 s
    if (millis() - ultimaTentativaWifi >= 30000)
    {
      ultimaTentativaWifi = millis();
      Serial.println("Wi-Fi desconectado. Tentando reconectar...");
      WiFi.reconnect();
    }

    return;
  }

  if (!wifiAvisado)
  {
    wifiAvisado = true;
    Serial.print("Wi-Fi conectado! IP: ");
    Serial.println(WiFi.localIP());
  }

  if (mqtt.connected())
  {
    mqtt.loop();
    enviarPendentes();
    return;
  }

  // Intervalo entre tentativas cresce (3, 6, 12, 15 s) para o jogo
  // continuar respondendo aos botoes mesmo sem broker
  if (millis() - ultimaTentativaMqtt < esperaMqtt)
  {
    return;
  }

  // ID unico por placa: os 3 ultimos bytes do MAC (os 3 primeiros sao
  // iguais em todo ESP32)
  String clientId =
      "BlackoutMemoria-" +
      String((uint32_t)(ESP.getEfuseMac() >> 16), HEX);

  Serial.println("Conectando ao MQTT...");
  bool conectou = mqtt.connect(clientId.c_str());
  ultimaTentativaMqtt = millis(); // conta a espera a partir do FIM da tentativa

  if (conectou)
  {
    Serial.println("MQTT conectado!");
    esperaMqtt = 3000;
    mqtt.subscribe(TOPICO_NOVA_PARTIDA);
    mqtt.subscribe(TOPICO_FRAGMENTOS);
    pedirEstado(); // a central responde com a partida atual
    enviarPendentes();
  }
  else
  {
    Serial.print("Falha MQTT: ");
    Serial.println(mqtt.state());
    esperaMqtt = min(esperaMqtt * 2, 15000UL);
  }
}

// Comando de teste pelo Monitor Serial: T = jogar sem a central
void verificarSerial()
{
  if (!Serial.available())
  {
    return;
  }

  char comando = Serial.read();

  if (comando == 'T' || comando == 't')
  {
    comecarPartida("teste");
  }
}

//setup
void setup()
{
  Serial.begin(115200);

  pinMode(LED_AZUL, OUTPUT);
  pinMode(LED_VERMELHO, OUTPUT);
  pinMode(LED_VERDE, OUTPUT);
  pinMode(LED_AMARELO, OUTPUT);
  pinMode(BUZZER, OUTPUT);
  digitalWrite(BUZZER, LOW);

  botaoAzul.attach(BOTAO_AZUL, INPUT_PULLUP);
  botaoVermelho.attach(BOTAO_VERMELHO, INPUT_PULLUP);
  botaoVerde.attach(BOTAO_VERDE, INPUT_PULLUP);
  botaoAmarelo.attach(BOTAO_AMARELO, INPUT_PULLUP);

  botaoAzul.interval(10);
  botaoVermelho.interval(10);
  botaoVerde.interval(10);
  botaoAmarelo.interval(10);

  botaoAzul.setPressedState(LOW);
  botaoVermelho.setPressedState(LOW);
  botaoVerde.setPressedState(LOW);
  botaoAmarelo.setPressedState(LOW);

  apagarLeds();

  randomSeed(esp_random());

  // Wi-Fi
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  // MQTT
  mqtt.setServer(MQTT_SERVER, MQTT_PORT);
  mqtt.setCallback(callback);
  mqtt.setBufferSize(512);  // os fragmentos da central passam de 200 bytes
  mqtt.setSocketTimeout(3); // espera maxima pela resposta do broker
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  espClient.setConnectionTimeout(2000); // core 3.x+: limite da conexao TCP
#endif

  Serial.println("JOGO DA MEMORIA INICIADO!");
  Serial.println("Aguardando a central comecar a partida (T = teste sem a central).");

  estado = 11;

  // Apito
  apitoInicioFim();
}

//LOOP
void loop()
{
  manterConexao();
  verificarSerial();

  botaoAzul.update();
  botaoVermelho.update();
  botaoVerde.update();
  botaoAmarelo.update();

  if (estado == 11 || estado == 12)
  {
    // Sem partida ou esperando a vez: LEDs apagados, botoes nao fazem nada
  }
  else if (estado == 13)
  {
    // Missao liberada: LEDs piscam ate alguem apertar um botao
    acenderTodos((millis() / 500) % 2 == 0);

    if (algumBotaoApertado())
    {
      apagarLeds();
      rodada = 0;
      indiceSequencia = 0;
      estado = 0;
    }
  }
  else if (estado == 0)
  {
    gerarSequencia();
  }
  else if (estado == 1)
  {
    apresentarSequencia();
  }
  else if (estado == 2)
  {
    if (millis() - tempoAnterior >= tempoLED)
    {
      apagarLeds();
      tempoAnterior = millis();
      estado = 9;
    }
  }
  else if (estado == 9)
  {
    if (millis() - tempoAnterior >= tempoIntervalo)
    {
      indiceSequencia++;
      estado = 1;
    }
  }
  else if (estado == 3)
  {
    aguardarJogador();
  }
  else if (estado == 4)
  {
    validarResposta();
  }
  else if (estado == 5)
  {
    Serial.println("Rodada concluida!");
    apagarLeds();
    rodada++;

    if (rodada >= totalRodadas)
    {
      estado = 7;
    }
    else
    {
      tempoAnterior = millis();
      estado = 10;
    }
  }
  else if (estado == 10)
  {
    if (millis() - tempoAnterior >= tempoEntreFases)
    {
      indiceSequencia = 0;
      Serial.print("Rodada: ");
      Serial.println(rodada + 1);
      estado = 1;
    }
  }
  else if (estado == 6)
  {
    if (millis() - tempoAnterior >= tempoErro)
    {
      apagarLeds();
      indiceSequencia = 0;
      estado = 1;
    }
  }
  else if (estado == 7)
  {
    Serial.println("MISSAO CONCLUIDA!");
    apitoInicioFim();

    // A central sorteia a senha e mostra o fragmento da memoria na tela
    // dela quando recebe a vitoria (com o id da partida)
    conclusaoPendente = true;
    enviarPendentes();
    estado = 8;
  }
}