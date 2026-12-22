#include <Arduino.h>
#include <atomic>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <LilyGoLib.h>
#include <LV_Helper.h>
#include <Preferences.h>
#include <SD.h>
#include <WebServer.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <esp_now.h>
#include <esp_wifi.h>

#include "sentinela_radio_protocol.h"

using namespace sentinela_radio;

namespace {
constexpr size_t MAX_ESTUFAS = 8;
constexpr uint32_t SEM_SINAL_MS = 45000;
constexpr uint32_t PUSH_NUVEM_MS = 60000;
constexpr char VERSAO_HUB[] = "hub-0.3.4";
// Leituras da estufa chegam a cada 10 s; na tela de sinal o Hub pergunta a
// cada 1,5 s para a medida andar junto com quem esta procurando o lugar.
constexpr uint32_t PING_SINAL_MS = 1500;
constexpr uint8_t JANELA_PING = 10;
constexpr uint8_t JANELA_RSSI = 5;
// Canal de reserva da rede da propriedade. Quando o Hub ainda nao tem as
// credenciais do roteador, precisa permanecer no mesmo canal da estufa para o
// ESP-NOW funcionar. Ao conectar no Wi-Fi salvo, o ESP32 acompanha o canal do
// roteador automaticamente.
constexpr uint8_t CANAL_WIFI_RESERVA = 8;

struct EstadoEstufa {
  bool usado = false;
  uint64_t chipId = 0;
  uint8_t mac[6]{};
  int16_t temperaturaF = 0;
  int16_t umidade = 0;
  int16_t temperaturaAlvoF = 0;
  int16_t umidadeAlvo = 0;
  uint16_t flags = 0;
  uint32_t sequencia = 0;
  uint32_t configRevisao = 0;
  int rssi = 0;
  uint32_t ligadoHaSegundos = 0;
  // Leitura chegou e ainda nao foi respondida. A resposta e o que faz a estufa
  // parar de trocar de canal; sai do laco, nao do callback do radio.
  bool respostaPendente = false;
  // O SD divide o SPI com a tela; gravar do callback do radio (tarefa do
  // Wi-Fi) disputava o barramento com o LVGL. Grava do laco.
  bool gravarSdPendente = false;
  unsigned long recebidoEmMs = 0;
  unsigned long enviadoNuvemEmMs = 0;
  // Sinal: o de QUALQUER pacote da estufa (leitura ou resposta), para a tela
  // de posicionamento. Media dos ultimos, porque um so pula muito.
  int rssiRecentes[JANELA_RSSI]{};
  uint8_t nRssi = 0;
  uint8_t idxRssi = 0;
  unsigned long ultimoPacoteMs = 0;
  // Perguntas da tela de sinal: quantas das ultimas foram respondidas.
  uint32_t idPing = 0;
  bool pingOk[JANELA_PING]{};
  uint8_t idxPing = 0;
  uint8_t nPing = 0;
  // Ultimo comando de verdade (do app), para a tela mostrar se aplicou.
  uint32_t idComandoPendente = 0;
  char comandoPendente[40]{};
  bool estavaOnline = false;
  // A estufa marcou na leitura que recebe longo alcance (firmware novo).
  bool longoAlcance = false;
};

// Confirmacao de comando que chegou pelo radio; o registro e do laco.
struct ConfirmacaoRecebida {
  uint64_t chipId;
  uint32_t idComando;
  uint8_t aplicado;
  uint8_t codigo;
};

struct Evento {
  unsigned long ms = 0;
  time_t hora = 0;
  char texto[44]{};
};

EstadoEstufa estufas[MAX_ESTUFAS];
WebServer servidor(80);
Preferences prefs;
bool sdOk = false;
uint32_t pacotesRecebidos = 0;
uint32_t pacotesInvalidos = 0;
int ultimoTamanho = 0;
uint8_t ultimoMac[6]{};
int ultimoRssi = 0;
ConfirmacaoRecebida filaConfirmacoes[4];
uint8_t nFilaConfirmacoes = 0;
Evento eventos[8];
uint8_t nEventos = 0;
String textoBateria = "";

// Telas: 0 = inicio; depois, para cada estufa, sinal e leituras.
int paginaTela = 0;
std::atomic<int> passosGiro{0};
std::atomic<int> cliquesGiro{0};
lv_obj_t* titulo = nullptr;
lv_obj_t* indicePagina = nullptr;
lv_obj_t* bateria = nullptr;
lv_obj_t* painelInicio = nullptr;
lv_obj_t* inicioResumo = nullptr;
lv_obj_t* inicioLista = nullptr;
lv_obj_t* inicioRodape = nullptr;
lv_obj_t* painelSinal = nullptr;
lv_obj_t* sinalDbm = nullptr;
lv_obj_t* sinalQualidade = nullptr;
lv_obj_t* sinalBarra = nullptr;
lv_obj_t* sinalDetalhe = nullptr;
lv_obj_t* painelLeituras = nullptr;
lv_obj_t* leituraTemp = nullptr;
lv_obj_t* leituraAjuste = nullptr;
lv_obj_t* leituraLinhas = nullptr;
lv_obj_t* leituraEventos = nullptr;
lv_obj_t* avisoTela = nullptr;
lv_obj_t* telaMenu = nullptr;
// Menu de comandos do botao do meio.
enum class Menu : uint8_t { fechado, lista, ajuste, umidade, inicio };
Menu menu = Menu::fechado;
// Desligado pelo menu da tela inicial, para carregar mais rapido. Nao e
// gravado: reiniciar sempre volta com o radio ligado, para ninguem esquecer o
// Hub surdo.
bool radioLigado = true;
int itemMenu = 0;
int valorEditado = 0;
std::atomic<int> voltasPedidas{0};
uint64_t chipMenu = 0;
unsigned long menuMexidoEm = 0;
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

String wifiSsid;
String wifiSenha;
String cloudUrl;
String tokenHub;
uint32_t proximoIdComando = 1;

String idHardware(uint64_t chipId) {
  char buffer[24];
  snprintf(buffer, sizeof(buffer), "ESP32_%012llX",
           static_cast<unsigned long long>(chipId));
  return String(buffer);
}

EstadoEstufa* localizar(uint64_t chipId, bool criar) {
  EstadoEstufa* livre = nullptr;
  for (auto& estufa : estufas) {
    if (estufa.usado && estufa.chipId == chipId) return &estufa;
    if (!estufa.usado && livre == nullptr) livre = &estufa;
  }
  if (!criar || livre == nullptr) return nullptr;
  livre->usado = true;
  livre->chipId = chipId;
  return livre;
}

// Estufa lembrada de antes de reiniciar, mas ainda nao ouvida: nao tem
// leitura nenhuma e nao pode aparecer para o app como se tivesse.
bool jaOuvida(const EstadoEstufa& e) { return e.usado && e.recebidoEmMs != 0; }

EstadoEstufa* localizarPorId(const String& id) {
  for (auto& estufa : estufas) {
    if (jaOuvida(estufa) && idHardware(estufa.chipId) == id) return &estufa;
  }
  return nullptr;
}

void jsonStatus(JsonDocument& doc, const EstadoEstufa& e) {
  JsonObject status = doc["status"].to<JsonObject>();
  status["idHardware"] = idHardware(e.chipId);
  // Horario de verdade so quando o hub tem relogio (pegou NTP pelo Wi-Fi da
  // casa). Antes ia o millis() do hub, que o app lia como 1970.
  const time_t agora = time(nullptr);
  if (agora > 1700000000) {
    status["timestampLeitura"] =
        static_cast<uint64_t>(agora) * 1000ULL - (millis() - e.recebidoEmMs);
  }
  status["temperaturaAtual"] = e.temperaturaF;
  status["umidadeAtual"] = e.umidade;
  const bool fogo = (e.flags & FlagsLeitura::alertaIncendio) != 0;
  status["alertaIncendio"] = fogo;
  // O app decide "fogo" por riscoIncendio/perigoChama, como no /status da
  // estufa. O radio traz uma bandeira so (chama ou temperatura de incendio),
  // entao vai nas duas: sem isto o fogo aparecia so como sirene.
  status["riscoIncendio"] = fogo;
  status["perigoChama"] = fogo;
  status["alarmeAtivo"] =
      fogo || ((e.flags & FlagsLeitura::alertaTemperatura) &&
               (e.flags & FlagsLeitura::buzzerAtivo) &&
               !(e.flags & FlagsLeitura::buzzerSilenciado));
  status["alertaTemperatura"] =
      (e.flags & FlagsLeitura::alertaTemperatura) != 0;
  status["sensorTemperaturaMudo"] =
      (e.flags & FlagsLeitura::sensorTemperaturaMudo) != 0;
  status["ventiladorLigado"] =
      (e.flags & FlagsLeitura::ventoinhaLigada) != 0;
  status["ventoinhaBloqueada"] =
      (e.flags & FlagsLeitura::ventoinhaBloqueada) != 0;
  status["ventoinhaAtiva"] =
      (e.flags & FlagsLeitura::ventoinhaAtiva) != 0;
  status["buzzerAtivo"] = (e.flags & FlagsLeitura::buzzerAtivo) != 0;
  status["modoSilencioso"] =
      (e.flags & FlagsLeitura::buzzerSilenciado) != 0;
  status["corStatus"] =
      (millis() - e.recebidoEmMs > SEM_SINAL_MS)
          ? "gray"
          : ((e.flags & (FlagsLeitura::alertaIncendio |
                         FlagsLeitura::alertaTemperatura))
                 ? "red"
                 : "green");
  status["aviso"] = millis() - e.recebidoEmMs > SEM_SINAL_MS
                          ? "Sem sinal via hub"
                          : "Recebido por ESP-NOW";
  status["temInternet"] = WiFi.status() == WL_CONNECTED;
  status["sinalWifi"] = e.rssi;
  status["ipLocal"] = WiFi.localIP().toString();
  status["viaHub"] = true;
  status["versaoFirmware"] = VERSAO_HUB;

  JsonObject config = doc["config"].to<JsonObject>();
  config["idHardware"] = idHardware(e.chipId);
  config["temperaturaMeta"] = e.temperaturaAlvoF;
  config["umidadeMeta"] = e.umidadeAlvo;
  config["modoSilencioso"] =
      (e.flags & FlagsLeitura::buzzerSilenciado) != 0;
  config["buzzerAtivo"] = (e.flags & FlagsLeitura::buzzerAtivo) != 0;
  config["ventoinhaBloqueada"] =
      (e.flags & FlagsLeitura::ventoinhaBloqueada) != 0;
  config["ventoinhaAtiva"] =
      (e.flags & FlagsLeitura::ventoinhaAtiva) != 0;
}

void anexarSd(const EstadoEstufa& e) {
  if (!sdOk) return;
  File arquivo = SD.open("/sentinela-leituras.jsonl", FILE_APPEND);
  if (!arquivo) return;
  JsonDocument linha;
  linha["ms"] = millis();
  linha["idHardware"] = idHardware(e.chipId);
  linha["temperaturaF"] = e.temperaturaF;
  linha["umidade"] = e.umidade;
  linha["sequencia"] = e.sequencia;
  serializeJson(linha, arquivo);
  arquivo.println();
  arquivo.close();
}

// Chamado com o mux preso.
void anotarSinal(EstadoEstufa* e, int rssi) {
  if (e == nullptr || rssi == 0) return;
  e->rssiRecentes[e->idxRssi] = rssi;
  e->idxRssi = (e->idxRssi + 1) % JANELA_RSSI;
  if (e->nRssi < JANELA_RSSI) ++e->nRssi;
  e->ultimoPacoteMs = millis();
}

#if ESP_ARDUINO_VERSION_MAJOR >= 3
void aoReceber(const esp_now_recv_info_t* info, const uint8_t* dados,
               int tamanho) {
  const uint8_t* mac = info->src_addr;
  const int rssi = info->rx_ctrl ? info->rx_ctrl->rssi : 0;
#else
void aoReceber(const uint8_t* mac, const uint8_t* dados, int tamanho) {
  const int rssi = 0;
#endif
  // Diagnostico: conta TUDO que chega pelo radio, valido ou nao. Com "0
  // estufas" e o que separa "nada chega" (canal, distancia, estufa sem o
  // firmware) de "chega e e recusado" (protocolo).
  portENTER_CRITICAL(&mux);
  ++pacotesRecebidos;
  ultimoTamanho = tamanho;
  memcpy(ultimoMac, mac, 6);
  ultimoRssi = rssi;
  portEXIT_CRITICAL(&mux);
  if (tamanho == sizeof(Leitura)) {
    Leitura pacote{};
    memcpy(&pacote, dados, sizeof(pacote));
    if (!valido(pacote, Tipo::leitura)) {
      portENTER_CRITICAL(&mux);
      ++pacotesInvalidos;
      portEXIT_CRITICAL(&mux);
      return;
    }
    portENTER_CRITICAL(&mux);
    EstadoEstufa* e = localizar(pacote.cabecalho.chipId, true);
    anotarSinal(e, rssi);
    // Confirme tambem uma repeticao valida. Ela normalmente significa que a
    // leitura chegou, mas a confirmacao anterior se perdeu; sem responder de
    // novo a estufa fica presa reenviando o mesmo pacote.
    if (e != nullptr) e->respostaPendente = true;
    // Estufa que reiniciou volta a contar do 1. So comparar a sequencia fazia o
    // hub ignorar a estufa ate a contagem nova passar a antiga - horas.
    const bool reiniciou =
        e != nullptr && pacote.ligadoHaSegundos < e->ligadoHaSegundos;
    if (e != nullptr &&
        (reiniciou || pacote.cabecalho.sequencia > e->sequencia)) {
      e->ligadoHaSegundos = pacote.ligadoHaSegundos;
      memcpy(e->mac, mac, 6);
      e->temperaturaF = pacote.temperaturaF;
      e->umidade = pacote.umidade;
      e->temperaturaAlvoF = pacote.temperaturaAlvoF;
      e->umidadeAlvo = pacote.umidadeAlvo;
      e->flags = pacote.flags;
      e->sequencia = pacote.cabecalho.sequencia;
      e->configRevisao = pacote.configRevisao;
      e->longoAlcance = (pacote.flags & FlagsLeitura::longoAlcance) != 0;
      e->rssi = rssi;
      e->recebidoEmMs = millis();
      e->gravarSdPendente = true;
    }
    portEXIT_CRITICAL(&mux);
  } else if (tamanho == sizeof(Confirmacao)) {
    // A estufa responde todo comando, inclusive a pergunta vazia da tela de
    // sinal. Antes o Hub descartava essas respostas.
    Confirmacao resposta{};
    memcpy(&resposta, dados, sizeof(resposta));
    if (!valido(resposta, Tipo::confirmacao)) {
      portENTER_CRITICAL(&mux);
      ++pacotesInvalidos;
      portEXIT_CRITICAL(&mux);
      return;
    }
    portENTER_CRITICAL(&mux);
    EstadoEstufa* e = localizar(resposta.cabecalho.chipId, false);
    if (e != nullptr) {
      anotarSinal(e, rssi);
      if (resposta.idComando != 0 && resposta.idComando == e->idPing) {
        e->pingOk[(e->idxPing + JANELA_PING - 1) % JANELA_PING] = true;
        e->idPing = 0;
      } else if (resposta.idComando != 0 && nFilaConfirmacoes < 4) {
        filaConfirmacoes[nFilaConfirmacoes++] = {
            resposta.cabecalho.chipId, resposta.idComando, resposta.aplicado,
            resposta.codigo};
      }
    }
    portEXIT_CRITICAL(&mux);
  }
}

// Longo alcance so para estufa que avisou que recebe; as antigas seguem a
// 1 Mbps. A taxa vale por peer, entao e reaplicada a cada envio (barato).
void ajustarTaxa(const uint8_t* mac, bool longoAlcance) {
  esp_now_rate_config_t taxa{};
  taxa.phymode = longoAlcance ? WIFI_PHY_MODE_LR : WIFI_PHY_MODE_11B;
  taxa.rate = longoAlcance ? WIFI_PHY_RATE_LORA_250K : WIFI_PHY_RATE_1M_L;
  esp_now_set_peer_rate_config(mac, &taxa);
}

void garantirPeer(const uint8_t* mac) {
  if (esp_now_is_peer_exist(mac)) return;
  esp_now_peer_info_t peer{};
  memcpy(peer.peer_addr, mac, 6);
  peer.channel = 0;
  peer.encrypt = false;
  esp_now_add_peer(&peer);
}

// Historico curto para a tela de leituras. So do laco (usa snprintf).
void registrarEvento(const char* formato, ...) {
  if (nEventos == 8) {
    memmove(&eventos[0], &eventos[1], sizeof(Evento) * 7);
    --nEventos;
  }
  Evento& ev = eventos[nEventos++];
  ev.ms = millis();
  ev.hora = time(nullptr);
  va_list args;
  va_start(args, formato);
  vsnprintf(ev.texto, sizeof(ev.texto), formato, args);
  va_end(args);
  Serial.printf("[hub] evento: %s\n", ev.texto);
}

String nomeCurto(uint64_t chipId) {
  char buffer[16];
  snprintf(buffer, sizeof(buffer), "Estufa %06llX",
           static_cast<unsigned long long>(chipId & 0xFFFFFF));
  return String(buffer);
}

void descreverComando(const Comando& c, char* saida, size_t tamanho) {
  saida[0] = 0;
  auto juntar = [&](const char* parte) {
    if (saida[0]) strlcat(saida, ", ", tamanho);
    strlcat(saida, parte, tamanho);
  };
  char parte[24];
  if (c.mascara & alterarTemperatura) {
    snprintf(parte, sizeof(parte), "ajuste %d F", c.temperaturaAlvoF);
    juntar(parte);
  }
  if (c.mascara & alterarUmidade) {
    snprintf(parte, sizeof(parte), "umidade %d%%", c.umidadeAlvo);
    juntar(parte);
  }
  if (c.mascara & alterarSilencio) juntar(c.silenciar ? "silenciar" : "tirar silencio");
  if (c.mascara & alterarBuzzer) juntar(c.buzzerAtivo ? "som ligado" : "som desligado");
  if (c.mascara & alterarTravaVentoinha)
    juntar(c.ventoinhaBloqueada ? "travar ventoinha" : "destravar ventoinha");
  if (c.mascara & alterarVentoinhaAtiva)
    juntar(c.ventoinhaAtiva ? "ventoinha auto" : "ventoinha desligada");
}

bool enviarComando(EstadoEstufa& e, JsonObjectConst entrada,
                   const char* origem = "App:") {
  Comando comando{};
  comando.cabecalho.tipo = Tipo::comando;
  comando.cabecalho.sequencia = ++proximoIdComando;
  comando.cabecalho.chipId = e.chipId;
  comando.idComando = proximoIdComando;
  // Horario do app (epoch ms), o mais novo dos que vierem. Sem nenhum, 0: a
  // estufa usa o relogio dela. Antes ia o millis() do hub, um "1970" que a
  // estufa descartava como pedido velho - silenciar e travar a ventoinha
  // pelo hub nunca funcionavam.
  comando.timestampMs = 0;
  for (const char* campo :
       {"tempTimestamp", "umidTimestamp", "modoSilenciosoTimestamp",
        "buzzerTimestamp", "ventoinhaBloqueadaTimestamp",
        "ventoinhaAtivaTimestamp"}) {
    const int64_t ts = entrada[campo] | static_cast<int64_t>(0);
    if (ts > comando.timestampMs) comando.timestampMs = ts;
  }
  if (!entrada["temperaturaMeta"].isNull()) {
    comando.mascara |= alterarTemperatura;
    comando.temperaturaAlvoF = entrada["temperaturaMeta"].as<int>();
  }
  if (!entrada["umidadeMeta"].isNull()) {
    comando.mascara |= alterarUmidade;
    comando.umidadeAlvo = entrada["umidadeMeta"].as<int>();
  }
  if (!entrada["modoSilencioso"].isNull()) {
    comando.mascara |= alterarSilencio;
    comando.silenciar = entrada["modoSilencioso"].as<bool>();
  }
  if (!entrada["buzzerAtivo"].isNull()) {
    comando.mascara |= alterarBuzzer;
    comando.buzzerAtivo = entrada["buzzerAtivo"].as<bool>();
  }
  if (!entrada["ventoinhaBloqueada"].isNull()) {
    comando.mascara |= alterarTravaVentoinha;
    comando.ventoinhaBloqueada = entrada["ventoinhaBloqueada"].as<bool>();
  }
  if (!entrada["ventoinhaAtiva"].isNull()) {
    comando.mascara |= alterarVentoinhaAtiva;
    comando.ventoinhaAtiva = entrada["ventoinhaAtiva"].as<bool>();
  }
  if (comando.mascara == 0) return false;
  assinar(comando);
  garantirPeer(e.mac);
  ajustarTaxa(e.mac, e.longoAlcance);
  const bool enviado =
      esp_now_send(e.mac, reinterpret_cast<const uint8_t*>(&comando),
                   sizeof(comando)) == ESP_OK;
  char texto[40];
  descreverComando(comando, texto, sizeof(texto));
  portENTER_CRITICAL(&mux);
  e.idComandoPendente = enviado ? comando.idComando : 0;
  strlcpy(e.comandoPendente, texto, sizeof(e.comandoPendente));
  portEXIT_CRITICAL(&mux);
  registrarEvento("%s %s", enviado ? origem : "Falhou:", texto);
  return enviado;
}

// Pergunta vazia (mascara 0): a estufa nao muda nada, so responde. Serve para
// medir o sinal nos dois sentidos enquanto a tela de sinal esta aberta.
void perguntarSinal(EstadoEstufa& e) {
  portENTER_CRITICAL(&mux);
  // MAC lembrado de antes de reiniciar tambem serve.
  uint8_t mac[6];
  memcpy(mac, e.mac, 6);
  const bool temMac = (mac[0] | mac[1] | mac[2] | mac[3] | mac[4] | mac[5]) != 0;
  const uint64_t chipId = e.chipId;
  const bool longo = e.longoAlcance;
  const uint32_t id = ++proximoIdComando;
  e.idPing = id;
  e.pingOk[e.idxPing] = false;
  e.idxPing = (e.idxPing + 1) % JANELA_PING;
  if (e.nPing < JANELA_PING) ++e.nPing;
  portEXIT_CRITICAL(&mux);
  if (!temMac) return;
  Comando pergunta{};
  pergunta.cabecalho.tipo = Tipo::comando;
  pergunta.cabecalho.sequencia = id;
  pergunta.cabecalho.chipId = chipId;
  pergunta.idComando = id;
  pergunta.mascara = 0;
  assinar(pergunta);
  garantirPeer(mac);
  ajustarTaxa(mac, longo);
  esp_now_send(mac, reinterpret_cast<const uint8_t*>(&pergunta),
               sizeof(pergunta));
}

// Confirmacoes de comandos do app e mudancas de online, no historico.
void processarEventosRadio() {
  ConfirmacaoRecebida fila[4];
  portENTER_CRITICAL(&mux);
  const uint8_t n = nFilaConfirmacoes;
  memcpy(fila, filaConfirmacoes, sizeof(fila));
  nFilaConfirmacoes = 0;
  portEXIT_CRITICAL(&mux);
  for (uint8_t i = 0; i < n; ++i) {
    EstadoEstufa* e = localizar(fila[i].chipId, false);
    if (e == nullptr) continue;
    char texto[40] = "comando";
    portENTER_CRITICAL(&mux);
    const bool eDoApp = fila[i].idComando == e->idComandoPendente;
    if (eDoApp) {
      strlcpy(texto, e->comandoPendente, sizeof(texto));
      e->idComandoPendente = 0;
    }
    portEXIT_CRITICAL(&mux);
    if (!eDoApp) continue;
    registrarEvento("%s %s", fila[i].aplicado ? "Aplicado:" : "Ignorado:", texto);
  }
  for (auto& e : estufas) {
    if (!e.usado || e.recebidoEmMs == 0) continue;
    const bool online = millis() - e.recebidoEmMs <= SEM_SINAL_MS;
    if (online == e.estavaOnline) continue;
    e.estavaOnline = online;
    registrarEvento("%s %s", nomeCurto(e.chipId).c_str(),
                    online ? "ouvida" : "sem sinal");
  }
}

void rotaEstufas() {
  JsonDocument doc;
  JsonArray lista = doc["estufas"].to<JsonArray>();
  for (const auto& e : estufas) {
    if (!jaOuvida(e)) continue;
    JsonObject item = lista.add<JsonObject>();
    item["idHardware"] = idHardware(e.chipId);
    item["nome"] = "Estufa " + idHardware(e.chipId).substring(12);
    item["temperaturaF"] = e.temperaturaF;
    item["umidade"] = e.umidade;
    item["online"] = millis() - e.recebidoEmMs <= SEM_SINAL_MS;
    item["rssi"] = e.rssi;
  }
  String saida;
  serializeJson(doc, saida);
  servidor.send(200, "application/json", saida);
}

void rotaStatus() {
  String id = servidor.arg("idHardware");
  EstadoEstufa* e = localizarPorId(id);
  if (e == nullptr) {
    servidor.send(404, "application/json", "{\"erro\":\"Estufa nao encontrada\"}");
    return;
  }
  JsonDocument doc;
  jsonStatus(doc, *e);
  String saida;
  serializeJson(doc, saida);
  servidor.send(200, "application/json", saida);
}

void rotaSincronizar() {
  JsonDocument entrada;
  if (deserializeJson(entrada, servidor.arg("plain"))) {
    servidor.send(400, "application/json", "{\"sucesso\":false}");
    return;
  }
  EstadoEstufa* e = localizarPorId(entrada["idHardware"] | "");
  if (e == nullptr || !enviarComando(*e, entrada.as<JsonObjectConst>())) {
    servidor.send(503, "application/json",
                  "{\"sucesso\":false,\"erro\":\"Sem resposta de radio\"}");
    return;
  }
  servidor.send(202, "application/json",
                "{\"sucesso\":true,\"estado\":\"enviado\"}");
}

String escaparHtml(const String& texto) {
  String saida;
  for (char c : texto) {
    if (c == '<') saida += "&lt;";
    else if (c == '>') saida += "&gt;";
    else if (c == '&') saida += "&amp;";
    else if (c == '\'') saida += "&#39;";
    else if (c == '"') saida += "&quot;";
    else saida += c;
  }
  return saida;
}

const char* ESTILO_PAGINA =
    "<!doctype html><meta charset=utf-8>"
    "<meta name=viewport content='width=device-width'>"
    "<style>body{font-family:sans-serif;background:#101216;color:#eee;"
    "padding:20px;max-width:480px;margin:auto}"
    "a,button{display:block;width:100%;box-sizing:border-box;padding:14px;"
    "margin:10px 0;background:#20242b;color:#9fe870;border:0;"
    "border-radius:12px;text-decoration:none;font-size:16px;text-align:center}"
    "select,input{width:100%;box-sizing:border-box;padding:12px;margin:6px 0;"
    "font-size:16px;border-radius:10px;border:1px solid #333;background:#181b20;"
    "color:#eee}.ok{color:#9fe870}.aviso{color:#f0b45a}small{color:#888}</style>";

// Pagina inicial: estado e o formulario do Wi-Fi da casa.
//
// O Wi-Fi da casa nao e so internet: o ESP-NOW so funciona com hub e estufa
// no MESMO canal, e a estufa ligada ao roteador fica no canal dele. Sem o hub
// entrar no mesmo roteador, ele fica no canal 1 da rede propria e nao ouve a
// estufa (18/12/2026).
void rotaPagina() {
  String pagina = ESTILO_PAGINA;
  pagina += "<h1>Sentinela Hub</h1>";
  int total = 0;
  for (const auto& e : estufas) total += jaOuvida(e) ? 1 : 0;
  pagina += "<p>" + String(total) + " estufa(s) encontrada(s). ";
  pagina += "<a href='/estufas'>Ver estufas (JSON)</a></p>";
  pagina += "<p><small>Bateria: " + escaparHtml(textoBateria) + ". Versao " +
            VERSAO_HUB + ". Radio: " + String(pacotesRecebidos) +
            " pacotes desde que ligou (" + String(pacotesInvalidos) +
            " recusados).</small></p>";

  pagina += "<h2>Wi-Fi da casa</h2>";
  if (WiFi.status() == WL_CONNECTED) {
    pagina += "<p class=ok>Conectado em <b>" + escaparHtml(WiFi.SSID()) +
              "</b> (canal " + String(WiFi.channel()) + ", IP " +
              WiFi.localIP().toString() + ").</p>";
  } else if (!wifiSsid.isEmpty()) {
    pagina += "<p class=aviso>Tentando entrar em <b>" + escaparHtml(wifiSsid) +
              "</b>. Se a senha estiver errada, salve de novo.</p>";
  } else {
    pagina += "<p class=aviso>Nenhum configurado. Escolha a MESMA rede em que "
              "as estufas estao.</p>";
  }

  // Busca bloqueia ~3 s; so a pagina espera, o radio segue recebendo.
  const int achadas = WiFi.scanNetworks();
  pagina += "<form method=post action='/wifi'><select name=ssid>";
  for (int i = 0; i < achadas; ++i) {
    const String nome = WiFi.SSID(i);
    if (nome.isEmpty() || nome == "Sentinela-Hub") continue;
    pagina += "<option value='" + escaparHtml(nome) + "'" +
              (nome == wifiSsid ? " selected" : "") + ">" + escaparHtml(nome) +
              " (" + String(WiFi.RSSI(i)) + " dBm, canal " +
              String(WiFi.channel(i)) + ")</option>";
  }
  WiFi.scanDelete();
  pagina += "</select><input name=senha type=password placeholder='Senha'>"
            "<button>Salvar e reiniciar</button></form>";
  if (!wifiSsid.isEmpty()) {
    pagina += "<form method=post action='/wifi/esquecer'>"
              "<button style='color:#f07070'>Esquecer Wi-Fi da casa</button>"
              "</form>";
  }
  pagina += "<p><small>A rede Sentinela-Hub continua no ar depois de "
            "conectar, no mesmo canal do roteador.</small></p>";
  servidor.send(200, "text/html; charset=utf-8", pagina);
}

void salvarWifiEReiniciar(const String& ssid, const String& senha) {
  prefs.begin("sent-hub", false);
  prefs.putString("ssid", ssid);
  prefs.putString("senha", senha);
  prefs.end();
  String pagina = ESTILO_PAGINA;
  pagina += ssid.isEmpty()
                ? String("<h1>Wi-Fi esquecido</h1>")
                : "<h1>Salvo</h1><p>Entrando em <b>" + escaparHtml(ssid) +
                      "</b>.</p>";
  pagina += "<p>O hub reinicia agora. Volte para a rede Sentinela-Hub e abra "
            "192.168.4.1 em uns 20 segundos para conferir.</p>";
  servidor.send(200, "text/html; charset=utf-8", pagina);
  delay(800);
  ESP.restart();
}

void rotaWifi() {
  const String ssid = servidor.arg("ssid");
  if (ssid.isEmpty()) {
    servidor.send(400, "text/plain; charset=utf-8", "Escolha uma rede.");
    return;
  }
  salvarWifiEReiniciar(ssid, servidor.arg("senha"));
}

void rotaEsquecerWifi() { salvarWifiEReiniciar("", ""); }

// Responde cada leitura com uma confirmacao (idComando 0). E o que diz a
// estufa "o hub esta neste canal": sem resposta, ela segue pulando de canal e
// so uma leitura em treze chegava.
void responderLeituras() {
  for (auto& e : estufas) {
    portENTER_CRITICAL(&mux);
    const bool gravar = e.usado && e.gravarSdPendente;
    e.gravarSdPendente = false;
    EstadoEstufa copia = e;
    portEXIT_CRITICAL(&mux);
    if (gravar) anexarSd(copia);
  }
  static uint32_t contadosAntes = 0;
  if (pacotesRecebidos != contadosAntes) {
    contadosAntes = pacotesRecebidos;
    Serial.printf("[hub] radio: %u pacotes (%u invalidos), ultimo %d bytes "
                  "de %02X:%02X:%02X:%02X:%02X:%02X, %d dBm\n",
                  (unsigned)pacotesRecebidos, (unsigned)pacotesInvalidos,
                  ultimoTamanho, ultimoMac[0], ultimoMac[1], ultimoMac[2],
                  ultimoMac[3], ultimoMac[4], ultimoMac[5], ultimoRssi);
  }
  for (auto& e : estufas) {
    uint8_t mac[6];
    uint64_t chipId;
    bool longo = false;
    portENTER_CRITICAL(&mux);
    const bool pendente = e.usado && e.respostaPendente;
    if (pendente) {
      e.respostaPendente = false;
      memcpy(mac, e.mac, 6);
      chipId = e.chipId;
      longo = e.longoAlcance;
    }
    portEXIT_CRITICAL(&mux);
    if (!pendente) continue;
    Confirmacao resposta{};
    resposta.cabecalho.tipo = Tipo::confirmacao;
    resposta.cabecalho.sequencia = ++proximoIdComando;
    resposta.cabecalho.chipId = chipId;
    resposta.idComando = 0;
    resposta.aplicado = 1;
    resposta.codigo = CODIGO_HUB_LONGO_ALCANCE;
    assinar(resposta);
    garantirPeer(mac);
    ajustarTaxa(mac, longo);
    esp_now_send(mac, reinterpret_cast<const uint8_t*>(&resposta),
                 sizeof(resposta));
  }
}

// O BQ27220 sai de fabrica para uma bateria de 3000 mAh e perde o ajuste se
// ficar sem bateria. A LilyGoLib acerta uma vez, anota na memoria que acertou
// e nao tenta mais: a placa ficou em 3000 e marcava 60% com a carga completa
// (1792 de 3000 mAh, visto em 22/12/2026). Confere a cada boot.
constexpr uint16_t CAPACIDADE_BATERIA_MAH = 1300;

void conferirMedidorBateria() {
  if (!(instance.getDeviceProbe() & HW_GAUGE_ONLINE)) return;
  if (!instance.gauge.refresh()) return;
  const uint16_t antes = instance.gauge.getDesignCapacity();
  if (antes == CAPACIDADE_BATERIA_MAH) return;
  const bool ok = instance.gauge.setNewCapacity(CAPACIDADE_BATERIA_MAH,
                                                CAPACIDADE_BATERIA_MAH);
  delay(100);
  instance.gauge.refresh();
  Serial.printf("[hub] medidor da bateria: %u -> %u mAh (%s)\n",
                (unsigned)antes, (unsigned)instance.gauge.getDesignCapacity(),
                ok ? "ok" : "falhou");
}

// Canto de cima, a direita. Na bateria: icone e porcentagem (vermelho abaixo
// de 15%). No USB: o simbolo do USB e, com bateria, a carga com um raio. Le o
// medidor BQ27220 e o carregador BQ25896 a cada 5 s, por I2C.
void atualizarBateria() {
  static unsigned long ultima = 0;
  static int ultimoPctValido = -1;
  if (ultima != 0 && millis() - ultima < 5000) return;
  ultima = millis();

  LilyGoPowerSnapshot energia{};
  const bool snapshotOk = instance.readPowerSnapshot(energia);
  const bool temBateria =
      snapshotOk && (!energia.batteryPresentValid || energia.batteryPresent);
  const bool noUsb = snapshotOk && energia.vbusPresent;
  // A biblioteca segue dizendo "charging" depois de a carga terminar.
  const bool carregando = energia.charging && !energia.chargeDone;
  if (temBateria && energia.batteryPercent.valid &&
      energia.batteryPercent.value >= 0 && energia.batteryPercent.value <= 100) {
    ultimoPctValido = (int)(energia.batteryPercent.value + 0.5f);
  } else if (temBateria && energia.batteryMv.valid &&
             energia.batteryMv.value > 2500) {
    // Medidor sem porcentagem (acontece logo depois de ligar): estima pela
    // tensao, 3,30 V vazia a 4,15 V cheia. Grosseiro, mas melhor que nada.
    const float v = energia.batteryMv.value;
    ultimoPctValido = constrain((int)((v - 3300.0f) / 8.5f), 0, 100);
  }

  if (ultimoPctValido < 0) {
    lv_label_set_text(bateria, noUsb ? LV_SYMBOL_USB : "");
    textoBateria = noUsb ? "no USB, sem leitura da bateria" : "sem leitura";
    return;
  }
  const int pct = constrain(ultimoPctValido, 0, 100);
  const char* icone = pct >= 90   ? LV_SYMBOL_BATTERY_FULL
                      : pct >= 65 ? LV_SYMBOL_BATTERY_3
                      : pct >= 40 ? LV_SYMBOL_BATTERY_2
                      : pct >= 15 ? LV_SYMBOL_BATTERY_1
                                  : LV_SYMBOL_BATTERY_EMPTY;
  if (noUsb) {
    lv_label_set_text_fmt(bateria, "%s %s %d%%", LV_SYMBOL_USB,
                          carregando ? LV_SYMBOL_CHARGE : icone, pct);
  } else {
    lv_label_set_text_fmt(bateria, "%s %d%%", icone, pct);
  }
  textoBateria = String(pct) + "% " +
                 (noUsb ? (carregando ? "(carregando no USB)" : "(no USB)")
                        : "(na bateria)");

  static int pctAnterior = -1;
  static bool usbAntes = false;
  if (pct != pctAnterior || noUsb != usbAntes) {
    pctAnterior = pct;
    usbAntes = noUsb;
    Serial.printf("[hub] bateria: %d%% %s, %.0f mV\n", pct,
                  noUsb ? "no USB" : "na bateria",
                  energia.batteryMv.valid ? energia.batteryMv.value : 0.0f);
  }
  lv_color_t cor = noUsb      ? lv_palette_main(LV_PALETTE_GREEN)
                   : pct < 15 ? lv_palette_main(LV_PALETTE_RED)
                   : pct < 30 ? lv_palette_main(LV_PALETTE_AMBER)
                              : lv_color_white();
  lv_obj_set_style_text_color(bateria, cor, 0);
}

// ---------------------------------------------------------------- telas

const lv_color_t COR_FUNDO = lv_color_hex(0x000000);
const lv_color_t COR_TEXTO = lv_color_hex(0xEEEEEE);
const lv_color_t COR_APAGADA = lv_color_hex(0x8A8F98);
const lv_color_t COR_VERDE = lv_color_hex(0x9FE870);
const lv_color_t COR_AMARELA = lv_color_hex(0xF0B45A);
const lv_color_t COR_VERMELHA = lv_color_hex(0xF07070);

lv_obj_t* criarRotulo(lv_obj_t* pai, const lv_font_t* fonte, lv_color_t cor) {
  lv_obj_t* r = lv_label_create(pai);
  lv_obj_set_style_text_font(r, fonte, 0);
  lv_obj_set_style_text_color(r, cor, 0);
  lv_label_set_text(r, "");
  return r;
}

lv_obj_t* criarPainel() {
  lv_obj_t* p = lv_obj_create(lv_screen_active());
  lv_obj_remove_style_all(p);
  lv_obj_set_size(p, 320, 148);
  lv_obj_align(p, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_obj_remove_flag(p, LV_OBJ_FLAG_SCROLLABLE);
  return p;
}

void montarTelas() {
  lv_obj_t* tela = lv_screen_active();
  lv_obj_set_style_bg_color(tela, COR_FUNDO, 0);
  lv_obj_set_style_bg_opa(tela, LV_OPA_COVER, 0);
  lv_obj_set_style_text_color(tela, COR_TEXTO, 0);

  titulo = criarRotulo(tela, &lv_font_montserrat_14, COR_VERDE);
  lv_obj_align(titulo, LV_ALIGN_TOP_LEFT, 8, 4);
  lv_label_set_text(titulo, "SENTINELA HUB");
  indicePagina = criarRotulo(tela, &lv_font_montserrat_12, COR_APAGADA);
  lv_obj_align(indicePagina, LV_ALIGN_TOP_MID, 30, 6);
  bateria = criarRotulo(tela, &lv_font_montserrat_14, COR_TEXTO);
  lv_obj_align(bateria, LV_ALIGN_TOP_RIGHT, -8, 4);

  painelInicio = criarPainel();
  inicioResumo = criarRotulo(painelInicio, &lv_font_montserrat_18, COR_TEXTO);
  lv_obj_align(inicioResumo, LV_ALIGN_TOP_LEFT, 10, 2);
  lv_label_set_text(inicioResumo, "Procurando estufas...");
  inicioLista = criarRotulo(painelInicio, &lv_font_montserrat_14, COR_TEXTO);
  lv_obj_align(inicioLista, LV_ALIGN_TOP_LEFT, 10, 30);
  lv_label_set_recolor(inicioLista, true);
  inicioRodape = criarRotulo(painelInicio, &lv_font_montserrat_12, COR_APAGADA);
  lv_obj_align(inicioRodape, LV_ALIGN_BOTTOM_LEFT, 10, -4);
  lv_label_set_text(inicioRodape, "Iniciando rede...");

  painelSinal = criarPainel();
  sinalDbm = criarRotulo(painelSinal, &lv_font_montserrat_28, COR_TEXTO);
  lv_obj_align(sinalDbm, LV_ALIGN_TOP_LEFT, 10, 2);
  sinalQualidade = criarRotulo(painelSinal, &lv_font_montserrat_20, COR_TEXTO);
  lv_obj_align(sinalQualidade, LV_ALIGN_TOP_RIGHT, -10, 8);
  sinalBarra = lv_bar_create(painelSinal);
  lv_obj_set_size(sinalBarra, 300, 12);
  lv_obj_align(sinalBarra, LV_ALIGN_TOP_MID, 0, 42);
  lv_bar_set_range(sinalBarra, 0, 100);
  lv_obj_set_style_bg_color(sinalBarra, lv_color_hex(0x262A31), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(sinalBarra, LV_OPA_COVER, LV_PART_MAIN);
  sinalDetalhe = criarRotulo(painelSinal, &lv_font_montserrat_14, COR_TEXTO);
  lv_obj_align(sinalDetalhe, LV_ALIGN_TOP_LEFT, 10, 62);

  painelLeituras = criarPainel();
  leituraTemp = criarRotulo(painelLeituras, &lv_font_montserrat_28, COR_TEXTO);
  lv_obj_align(leituraTemp, LV_ALIGN_TOP_LEFT, 10, 0);
  leituraAjuste = criarRotulo(painelLeituras, &lv_font_montserrat_14, COR_APAGADA);
  lv_obj_align(leituraAjuste, LV_ALIGN_TOP_RIGHT, -10, 4);
  leituraLinhas = criarRotulo(painelLeituras, &lv_font_montserrat_14, COR_TEXTO);
  lv_obj_align(leituraLinhas, LV_ALIGN_TOP_LEFT, 10, 34);
  lv_label_set_recolor(leituraLinhas, true);
  leituraEventos = criarRotulo(painelLeituras, &lv_font_montserrat_12, COR_APAGADA);
  lv_obj_align(leituraEventos, LV_ALIGN_TOP_LEFT, 10, 88);

  telaMenu = lv_label_create(tela);
  lv_obj_set_size(telaMenu, 320, 170);
  lv_obj_align(telaMenu, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_style_bg_color(telaMenu, COR_FUNDO, 0);
  lv_obj_set_style_bg_opa(telaMenu, LV_OPA_COVER, 0);
  lv_obj_set_style_text_font(telaMenu, &lv_font_montserrat_18, 0);
  lv_obj_set_style_pad_all(telaMenu, 10, 0);
  lv_label_set_recolor(telaMenu, true);
  lv_obj_add_flag(telaMenu, LV_OBJ_FLAG_HIDDEN);

  avisoTela = lv_label_create(tela);
  lv_obj_set_size(avisoTela, 320, 170);
  lv_obj_align(avisoTela, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_style_bg_color(avisoTela, COR_FUNDO, 0);
  lv_obj_set_style_bg_opa(avisoTela, LV_OPA_COVER, 0);
  lv_obj_set_style_text_font(avisoTela, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_align(avisoTela, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_pad_top(avisoTela, 50, 0);
  lv_obj_add_flag(avisoTela, LV_OBJ_FLAG_HIDDEN);
}

int estufasUsadas() {
  int n = 0;
  for (const auto& e : estufas) n += e.usado ? 1 : 0;
  return n;
}

EstadoEstufa* estufaDaPagina(int p) {
  if (p <= 0) return nullptr;
  int k = (p - 1) / 2;
  for (auto& e : estufas) {
    if (!e.usado) continue;
    if (k-- == 0) return &e;
  }
  return nullptr;
}

String haQuanto(unsigned long desdeMs) {
  const unsigned long s = (millis() - desdeMs) / 1000;
  if (s < 60) return String(s) + " s";
  if (s < 3600) return String(s / 60) + " min";
  return String(s / 3600) + " h";
}

// Faixas do ESP-NOW: abaixo de -85 dBm ja se perde boa parte; a -94 (o que a
// estufa da Bay mostrou em 20/12) chegava menos da metade.
const char* qualidadeSinal(int rssi, lv_color_t& cor) {
  if (rssi >= -70) { cor = COR_VERDE; return "Otimo"; }
  if (rssi >= -78) { cor = COR_VERDE; return "Bom"; }
  if (rssi >= -85) { cor = COR_AMARELA; return "Fraco"; }
  cor = COR_VERMELHA;
  return "Ruim";
}

void desenharInicio() {
  const int total = estufasUsadas();
  int online = 0;
  String lista;
  int mostradas = 0;
  if (!radioLigado) {
    lv_label_set_text(inicioResumo, "ESP-NOW desligado");
    lv_label_set_text(inicioLista,
                      "#F0B45A O Hub nao ouve as estufas#\n"
                      "#F0B45A nem atende o aplicativo.#\n"
                      "Economizando para carregar.");
    lv_label_set_text(inicioRodape, "Aperte a roda para ligar de novo");
    return;
  }
  for (const auto& e : estufas) {
    if (!e.usado) continue;
    const bool on = jaOuvida(e) && millis() - e.recebidoEmMs <= SEM_SINAL_MS;
    online += on ? 1 : 0;
    if (mostradas++ >= 4) continue;
    lista += on ? "#9FE870 " LV_SYMBOL_OK "# " : "#F07070 " LV_SYMBOL_CLOSE "# ";
    lista += nomeCurto(e.chipId) +
             (jaOuvida(e) ? "   " + String(e.temperaturaF) + " F   " +
                                String(e.umidade) + "%\n"
                          : String("   ainda nao ouvida\n"));
  }
  if (total == 0) {
    lv_label_set_text(inicioResumo, "Procurando estufas...");
    lista = "Nenhuma estufa ouvida ainda.\nO Hub precisa estar no mesmo\ncanal "
            "do Wi-Fi das estufas.";
  } else {
    lv_label_set_text_fmt(inicioResumo, "%d estufa(s), %d no ar", total, online);
  }
  lv_label_set_text(inicioLista, lista.c_str());
  const bool casa = WiFi.status() == WL_CONNECTED;
  const String ip = casa ? WiFi.localIP().toString() : WiFi.softAPIP().toString();
  lv_label_set_text_fmt(inicioRodape, "%s  %s   SD %s\nGire: estufas   Aperte: opcoes",
                        casa ? "Wi-Fi da casa" : "Rede propria", ip.c_str(),
                        sdOk ? "ok" : "ausente");
}

void desenharSinal(EstadoEstufa& e) {
  portENTER_CRITICAL(&mux);
  int soma = 0;
  const uint8_t n = e.nRssi;
  for (uint8_t i = 0; i < n; ++i) soma += e.rssiRecentes[i];
  const unsigned long ultimo = e.ultimoPacoteMs;
  uint8_t respondidas = 0;
  const uint8_t perguntas = e.nPing;
  for (uint8_t i = 0; i < perguntas; ++i) respondidas += e.pingOk[i] ? 1 : 0;
  // A ultima pergunta ainda pode estar a caminho: nao conta como perdida.
  const uint8_t contadas =
      perguntas > 0 && e.idPing != 0 ? perguntas - 1 : perguntas;
  portEXIT_CRITICAL(&mux);

  lv_label_set_text_fmt(titulo, "SINAL %06llX",
                        static_cast<unsigned long long>(e.chipId & 0xFFFFFF));
  const bool semSinal = n == 0 || millis() - ultimo > 15000;
  if (semSinal) {
    lv_label_set_text(sinalDbm, "-- dBm");
    lv_label_set_text(sinalQualidade, "Sem sinal");
    lv_obj_set_style_text_color(sinalQualidade, COR_VERMELHA, 0);
    lv_bar_set_value(sinalBarra, 0, LV_ANIM_OFF);
  } else {
    const int media = soma / n;
    lv_color_t cor;
    const char* nome = qualidadeSinal(media, cor);
    lv_label_set_text_fmt(sinalDbm, "%d dBm", media);
    lv_label_set_text(sinalQualidade, nome);
    lv_obj_set_style_text_color(sinalQualidade, cor, 0);
    lv_obj_set_style_bg_color(sinalBarra, cor, LV_PART_INDICATOR);
    lv_bar_set_value(sinalBarra, constrain((media + 100) * 2, 0, 100),
                     LV_ANIM_ON);
  }
  String detalhe = "Respostas: ";
  detalhe += contadas == 0 ? String("medindo...")
                           : String(respondidas) + " de " + String(contadas);
  detalhe += "\nUltimo pacote: ";
  detalhe += ultimo == 0 ? String("nenhum") : "ha " + haQuanto(ultimo);
  detalhe += e.longoAlcance ? "\nLongo alcance: ligado" : "\nLongo alcance: estufa antiga";
  detalhe += "\nBom acima de -78 dBm e 9 de 10.";
  lv_label_set_text(sinalDetalhe, detalhe.c_str());
}

void desenharLeituras(EstadoEstufa& e) {
  portENTER_CRITICAL(&mux);
  const EstadoEstufa c = e;
  portEXIT_CRITICAL(&mux);
  lv_label_set_text_fmt(titulo, "LEITURAS %06llX",
                        static_cast<unsigned long long>(c.chipId & 0xFFFFFF));
  const bool on = c.recebidoEmMs != 0 && millis() - c.recebidoEmMs <= SEM_SINAL_MS;
  lv_label_set_text_fmt(leituraTemp, "%d F", c.temperaturaF);
  lv_obj_set_style_text_color(leituraTemp, on ? COR_TEXTO : COR_APAGADA, 0);
  lv_label_set_text_fmt(leituraAjuste, "ajuste %d F\numidade %d%% / %d%%",
                        c.temperaturaAlvoF, c.umidade, c.umidadeAlvo);

  String linhas;
  if (c.flags & FlagsLeitura::alertaIncendio) linhas += "#F07070 INCENDIO#  ";
  if (c.flags & FlagsLeitura::alertaTemperatura) linhas += "#F0B45A Fora do ajuste#  ";
  if (c.flags & FlagsLeitura::sensorTemperaturaMudo) linhas += "#F07070 Sensor mudo#  ";
  if (c.flags & FlagsLeitura::ventoinhaBloqueada) linhas += "Ventoinha travada";
  else if (!(c.flags & FlagsLeitura::ventoinhaAtiva)) linhas += "Ventoinha desligada";
  else linhas += (c.flags & FlagsLeitura::ventoinhaLigada) ? "#9FE870 Ventoinha ligando#"
                                                           : "Ventoinha parada";
  if (c.flags & FlagsLeitura::buzzerSilenciado) linhas += "  Silencio";
  linhas += "\n";
  linhas += c.recebidoEmMs == 0 ? String("Sem leitura ainda")
                                : "Leitura ha " + haQuanto(c.recebidoEmMs);
  if (!on && c.recebidoEmMs != 0) linhas += "  #F07070 (sem sinal)#";
  lv_label_set_text(leituraLinhas, linhas.c_str());

  String historico;
  const int inicio = nEventos > 4 ? nEventos - 4 : 0;
  for (int i = nEventos - 1; i >= inicio; --i) {
    char quando[12];
    struct tm t;
    if (eventos[i].hora > 1700000000 && localtime_r(&eventos[i].hora, &t)) {
      strftime(quando, sizeof(quando), "%H:%M", &t);
    } else {
      snprintf(quando, sizeof(quando), "%s", haQuanto(eventos[i].ms).c_str());
    }
    historico += String(quando) + "  " + eventos[i].texto + "\n";
  }
  if (historico.isEmpty()) historico = "Nenhum comando pelo Hub ainda.";
  lv_label_set_text(leituraEventos, historico.c_str());
}

void mostrarPagina() {
  const int total = 1 + 2 * estufasUsadas();
  if (paginaTela >= total) paginaTela = 0;
  if (paginaTela < 0) paginaTela = total - 1;
  EstadoEstufa* e = estufaDaPagina(paginaTela);
  const bool sinal = e != nullptr && paginaTela % 2 == 1;
  const bool leituras = e != nullptr && paginaTela % 2 == 0;
  lv_obj_add_flag(painelInicio, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(painelSinal, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(painelLeituras, LV_OBJ_FLAG_HIDDEN);
  if (sinal) {
    lv_obj_remove_flag(painelSinal, LV_OBJ_FLAG_HIDDEN);
    desenharSinal(*e);
  } else if (leituras) {
    lv_obj_remove_flag(painelLeituras, LV_OBJ_FLAG_HIDDEN);
    desenharLeituras(*e);
  } else {
    lv_obj_remove_flag(painelInicio, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(titulo, "SENTINELA HUB");
    desenharInicio();
  }
  lv_label_set_text_fmt(indicePagina, total > 1 ? "%d/%d" : "", paginaTela + 1, total);
  // Logo depois do titulo, com folga: no meio fixo ficava colado no
  // "LEITURAS Estufa ..." (20/12/2026).
  lv_obj_update_layout(titulo);
  lv_obj_align_to(indicePagina, titulo, LV_ALIGN_OUT_RIGHT_MID, 12, 1);
}

// ------------------------------------------------------- comandos pelo Hub

enum ItemMenu { itemAjuste, itemUmidade, itemSilencio, itemVentoinha, itemVoltar };
constexpr int N_ITENS_MENU = 5;

long long agoraEpochMs() {
  const time_t t = time(nullptr);
  // Sem relogio (sem internet), 0: a estufa usa o horario dela.
  return t > 1700000000 ? static_cast<long long>(t) * 1000LL : 0;
}

String nomeItem(int i, const EstadoEstufa& e) {
  switch (i) {
    case itemAjuste: return "Mudar temperatura (" + String(e.temperaturaAlvoF) + " F)";
    case itemUmidade: return "Mudar umidade (" + String(e.umidadeAlvo) + "%)";
    case itemSilencio:
      return (e.flags & FlagsLeitura::buzzerSilenciado) ? "Tirar silencio"
                                                        : "Silenciar alarme";
    case itemVentoinha:
      return (e.flags & FlagsLeitura::ventoinhaAtiva) ? "Desligar ventoinha"
                                                      : "Ligar ventoinha";
    default: return "Voltar";
  }
}

void desenharMenu() {
  EstadoEstufa* e = localizar(chipMenu, false);
  if (e == nullptr) {
    menu = Menu::fechado;
    lv_obj_add_flag(telaMenu, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_remove_flag(telaMenu, LV_OBJ_FLAG_HIDDEN);
  String t = "#9FE870 COMANDOS#  " + nomeCurto(e->chipId) + "\n";
  if (menu == Menu::ajuste || menu == Menu::umidade) {
    const bool ajuste = menu == Menu::ajuste;
    const char* unidade = ajuste ? " F" : "%";
    t += String(ajuste ? "\nTemperatura" : "\nUmidade") + " atual: " +
         String(ajuste ? e->temperaturaAlvoF : e->umidadeAlvo) + unidade + "\n\n";
    t += "        #F0B45A <  " + String(valorEditado) + unidade + "  >#\n\n";
    t += "#8A8F98 Gire para mudar, aperte para enviar.#";
  } else {
    // 5 itens nao cabem com folga: mostra 4, rolando com a escolha.
    const int primeiro = constrain(itemMenu - 2, 0, N_ITENS_MENU - 4);
    for (int i = primeiro; i < primeiro + 4; ++i) {
      const String nome = nomeItem(i, *e);
      t += i == itemMenu ? "#F0B45A > " + nome + "#\n" : "   " + nome + "\n";
    }
    t += "#8A8F98 Cima: voltar. Roda: confirmar.#";
  }
  lv_label_set_text(telaMenu, t.c_str());
}

void fecharMenu() {
  menu = Menu::fechado;
  lv_obj_add_flag(telaMenu, LV_OBJ_FLAG_HIDDEN);
}

// ------------------------------------------------- radio, na tela inicial

constexpr uint8_t BRILHO_ECONOMIA = 3;

// Medido na placa em 22/12/2026, rodando so na bateria: 243 mA com tudo
// ligado; 242 sem o ESP-NOW; 162 sem o Wi-Fi; 96 com a tela no brilho 3; 84
// com a CPU a 80 MHz. So o ESP-NOW nao economiza nada, porque quem gasta e o
// receptor do Wi-Fi, que ele usa. Por isso desliga o radio inteiro.
void desligarRadio() {
  registrarEvento("ESP-NOW desligado");
  Serial.println("[hub] radio desligado pelo menu");
  radioLigado = false;
  paginaTela = 0;
  MDNS.end();
  esp_now_deinit();
  WiFi.mode(WIFI_OFF);
  instance.setBrightness(BRILHO_ECONOMIA);
  setCpuFrequencyMhz(80);
}

// Reinicia em vez de remontar Wi-Fi, ESP-NOW, servidor e mDNS um a um: e o
// caminho do boot, o mesmo ja usado ao trocar o Wi-Fi.
void ligarRadio() {
  lv_obj_remove_flag(avisoTela, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(avisoTela, "Ligando o ESP-NOW...");
  lv_timer_handler();
  Serial.println("[hub] radio ligado pelo menu; reiniciando");
  Serial.flush();
  delay(400);
  ESP.restart();
}

void desenharMenuInicio() {
  const char* itens[] = {radioLigado ? "Desligar ESP-NOW" : "Ligar ESP-NOW",
                         "Voltar"};
  String t = "#9FE870 OPCOES DO HUB#\n";
  for (int i = 0; i < 2; ++i) {
    t += i == itemMenu ? "#F0B45A > " + String(itens[i]) + "#\n"
                       : "   " + String(itens[i]) + "\n";
  }
  t += radioLigado ? "\n#8A8F98 Desligado carrega mais rapido,#\n"
                     "#8A8F98 mas o Hub para de funcionar.#"
                   : "\n#8A8F98 O Hub reinicia ao ligar.#";
  lv_obj_remove_flag(telaMenu, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(telaMenu, t.c_str());
}

void abrirMenuInicio() {
  menu = Menu::inicio;
  // Ligado, comeca no "Voltar": dois apertos seguidos na roda nao podem
  // desligar o Hub sem querer.
  itemMenu = radioLigado ? 1 : 0;
  menuMexidoEm = millis();
  desenharMenuInicio();
}

void tratarMenuInicio(int giro, int cliques, int voltas) {
  if (giro != 0) {
    menuMexidoEm = millis();
    itemMenu = constrain(itemMenu + giro, 0, 1);
    desenharMenuInicio();
  }
  if (voltas > 0 || millis() - menuMexidoEm > 20000) {
    fecharMenu();
    return;
  }
  if (cliques == 0) return;
  const bool trocar = itemMenu == 0;
  fecharMenu();
  if (!trocar) return;
  if (radioLigado) desligarRadio();
  else ligarRadio();
}

void abrirMenu(EstadoEstufa& e) {
  chipMenu = e.chipId;
  menu = Menu::lista;
  itemMenu = 0;
  menuMexidoEm = millis();
  desenharMenu();
}

void enviarDoHub(EstadoEstufa& e, JsonDocument& pedido) {
  if (!enviarComando(e, pedido.as<JsonObjectConst>(), "Hub:")) {
    registrarEvento("Falhou: estufa sem MAC ainda");
  }
}

void tratarMenu(int giro, int cliques, int voltas) {
  if (giro != 0 || cliques != 0 || voltas != 0) menuMexidoEm = millis();
  if (voltas > 0) {
    if (menu == Menu::lista) {
      fecharMenu();
      return;
    }
    menu = Menu::lista;
    giro = 0;
    cliques = 0;
  }
  // Esquecido aberto: fecha sozinho sem mandar nada.
  if (millis() - menuMexidoEm > 20000) {
    fecharMenu();
    return;
  }
  EstadoEstufa* e = localizar(chipMenu, false);
  if (e == nullptr) {
    fecharMenu();
    return;
  }
  if (menu == Menu::ajuste || menu == Menu::umidade) {
    const bool ajuste = menu == Menu::ajuste;
    valorEditado = ajuste ? constrain(valorEditado + giro, 50, 200)
                          : constrain(valorEditado + giro, 10, 100);
    if (cliques > 0) {
      const int atual = ajuste ? e->temperaturaAlvoF : e->umidadeAlvo;
      if (valorEditado != atual) {
        JsonDocument pedido;
        pedido[ajuste ? "temperaturaMeta" : "umidadeMeta"] = valorEditado;
        pedido[ajuste ? "tempTimestamp" : "umidTimestamp"] = agoraEpochMs();
        enviarDoHub(*e, pedido);
      }
      fecharMenu();
      return;
    }
  } else {
    itemMenu = ((itemMenu + giro) % N_ITENS_MENU + N_ITENS_MENU) % N_ITENS_MENU;
    if (cliques > 0) {
      JsonDocument pedido;
      switch (itemMenu) {
        case itemAjuste:
          menu = Menu::ajuste;
          valorEditado = e->temperaturaAlvoF;
          break;
        case itemUmidade:
          menu = Menu::umidade;
          valorEditado = e->umidadeAlvo;
          break;
        case itemSilencio:
          pedido["modoSilencioso"] = !(e->flags & FlagsLeitura::buzzerSilenciado);
          pedido["modoSilenciosoTimestamp"] = agoraEpochMs();
          enviarDoHub(*e, pedido);
          fecharMenu();
          return;
        case itemVentoinha:
          pedido["ventoinhaAtiva"] = !(e->flags & FlagsLeitura::ventoinhaAtiva);
          pedido["ventoinhaAtivaTimestamp"] = agoraEpochMs();
          enviarDoHub(*e, pedido);
          fecharMenu();
          return;
        default:
          fecharMenu();
          return;
      }
    }
  }
  // Chamado a cada volta do laco: so redesenha quando mexe ou a cada 1 s.
  static unsigned long ultimoDesenho = 0;
  if (giro != 0 || cliques != 0 || voltas != 0 ||
      millis() - ultimoDesenho > 1000) {
    ultimoDesenho = millis();
    desenharMenu();
  }
}

// Botao giratorio (em cima): girar troca de tela. Apertar abre os comandos
// nas telas de uma estufa; na tela inicial, as opcoes do Hub.
// A LilyGoLib entrega o giro numa fila que so se le esperando ate 50 ms; uma
// tarefa propria le, para nao travar o laco do servidor e do radio.
void tarefaGiro(void*) {
  for (;;) {
    const RotaryMsg_t m = instance.getRotary();
    // Horario aumenta o numero e avanca a tela. Na placa do usuario o
    // horario chega como UP (testado em 20/12/2026).
    if (m.dir == ROTARY_DIR_UP) ++passosGiro;
    else if (m.dir == ROTARY_DIR_DOWN) --passosGiro;
    if (m.centerBtnClicked) ++cliquesGiro;
  }
}

void desligar() {
  lv_obj_remove_flag(avisoTela, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(avisoTela, "Desligado.\n\nAperte o botao de cima\npara ligar.");
  for (int i = 0; i < 20; ++i) {
    lv_timer_handler();
    delay(50);
  }
  Serial.println("[hub] desligando (acorda pelo botao de cima)");
  Serial.flush();
  esp_now_deinit();
  WiFi.mode(WIFI_OFF);
  // Sono profundo com a tela e os perifericos desligados; o botao de cima
  // (GPIO6) acorda, e acordar e ligar de novo do zero.
  instance.sleep(WAKEUP_SRC_BUTTON);
}

// Botao de cima (GPIO6, o unico alem da roda e do reset): clique curto volta
// (fecha o menu ou volta a pagina), segurar 2 s desliga. Ao ligar por ele, ele
// ainda esta apertado: so vale depois de soltar uma vez.
void verificarBotaoCima() {
  static bool liberado = false;
  static unsigned long apertadoDesde = 0;
  static bool armado = false;
  const bool apertado = digitalRead(BOARD_USER_KEY) == LOW;
  if (!liberado) {
    liberado = !apertado;
    return;
  }
  if (apertado) {
    if (apertadoDesde == 0) apertadoDesde = millis();
    if (!armado && millis() - apertadoDesde >= 2000) {
      armado = true;
      lv_obj_remove_flag(avisoTela, LV_OBJ_FLAG_HIDDEN);
      lv_label_set_text(avisoTela, "Solte para desligar");
    }
    return;
  }
  if (armado) desligar();
  // Clique curto (soltou antes dos 2 s): voltar.
  if (apertadoDesde != 0 && millis() - apertadoDesde >= 30) ++voltasPedidas;
  apertadoDesde = 0;
}

void atualizarTela() {
  atualizarBateria();
  const int giro = passosGiro.exchange(0);
  const int cliques = cliquesGiro.exchange(0);
  const int voltas = voltasPedidas.exchange(0);
  const bool mudou = giro != 0 || cliques != 0 || voltas != 0;
  if (menu != Menu::fechado) {
    if (menu == Menu::inicio) tratarMenuInicio(giro, cliques, voltas);
    else tratarMenu(giro, cliques, voltas);
    if (menu != Menu::fechado) return;
  } else {
    // Voltar fora do menu: para a tela inicial.
    if (voltas > 0) paginaTela = 0;
    // Sem radio so existe a tela inicial: sinal e comandos nao funcionariam.
    if (radioLigado) paginaTela += giro;
    EstadoEstufa* alvo = estufaDaPagina(paginaTela);
    if (cliques > 0 && alvo != nullptr) {
      abrirMenu(*alvo);
      return;
    }
    if (cliques > 0) {
      abrirMenuInicio();
      return;
    }
  }
  static unsigned long ultima = 0;
  EstadoEstufa* e = estufaDaPagina(paginaTela);
  const bool naTelaDeSinal = e != nullptr && paginaTela % 2 == 1;
  // Na tela de sinal pergunta a estufa a cada 1,5 s.
  static unsigned long ultimoPing = 0;
  if (naTelaDeSinal && millis() - ultimoPing >= PING_SINAL_MS) {
    ultimoPing = millis();
    perguntarSinal(*e);
  }
  if (!mudou && millis() - ultima < (naTelaDeSinal ? 300u : 1000u)) return;
  ultima = millis();
  mostrarPagina();
}

// Estufas ja ouvidas (chip e MAC) ficam gravadas: depois de reiniciar, a tela
// de sinal ja existe e o Hub ja pergunta, mesmo antes de ouvir uma leitura.
// E o caso de quem liga o Hub longe e anda procurando o lugar.
struct EstufaGravada {
  uint64_t chipId;
  uint8_t mac[6];
};

void lembrarEstufas() {
  if (!prefs.begin("sent-hub", true)) return;
  EstufaGravada lista[MAX_ESTUFAS]{};
  const size_t lidos = prefs.isKey("estufas")
                           ? prefs.getBytes("estufas", lista, sizeof(lista))
                           : 0;
  prefs.end();
  for (size_t i = 0; i < lidos / sizeof(EstufaGravada); ++i) {
    EstadoEstufa* e = localizar(lista[i].chipId, true);
    if (e != nullptr) memcpy(e->mac, lista[i].mac, 6);
  }
}

void gravarEstufasSeMudou() {
  static unsigned long ultima = 0;
  if (millis() - ultima < 30000) return;
  ultima = millis();
  EstufaGravada lista[MAX_ESTUFAS]{};
  size_t n = 0;
  portENTER_CRITICAL(&mux);
  for (const auto& e : estufas) {
    if (!e.usado) continue;
    lista[n].chipId = e.chipId;
    memcpy(lista[n].mac, e.mac, 6);
    ++n;
  }
  portEXIT_CRITICAL(&mux);
  static EstufaGravada gravada[MAX_ESTUFAS]{};
  static bool conferida = false;
  if (!conferida) {
    conferida = true;
    if (prefs.begin("sent-hub", true)) {
      if (prefs.isKey("estufas")) prefs.getBytes("estufas", gravada, sizeof(gravada));
      prefs.end();
    }
  }
  if (memcmp(lista, gravada, sizeof(lista)) == 0) return;
  if (!prefs.begin("sent-hub", false)) return;
  prefs.putBytes("estufas", lista, n * sizeof(EstufaGravada));
  prefs.end();
  memcpy(gravada, lista, sizeof(lista));
  Serial.printf("[hub] %u estufa(s) gravada(s)\n", (unsigned)n);
}

void carregarConfig() {
  // Abra em leitura/escrita para criar o namespace no primeiro boot. Abrir
  // somente para leitura quando ele ainda nao existe gera NOT_FOUND no log.
  if (!prefs.begin("sent-hub", false)) return;
  wifiSsid = prefs.isKey("ssid") ? prefs.getString("ssid") : "";
  wifiSenha = prefs.isKey("senha") ? prefs.getString("senha") : "";
  cloudUrl = prefs.isKey("cloud")
                 ? prefs.getString("cloud")
                 : "https://estufa-server.onrender.com";
  tokenHub = prefs.isKey("token") ? prefs.getString("token") : "";
  prefs.end();
}

void iniciarWifi() {
  WiFi.mode(WIFI_AP_STA);
  // Recebe longo alcance (LR) alem de 11b/g/n, para o ESP-NOW. Tem de vir
  // ANTES de entrar no roteador: ligado depois, o Hub caiu da rede da casa e
  // nao voltou (20/12/2026). A estufa liga no boot e reconecta em 2 s.
  esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G |
                                         WIFI_PROTOCOL_11N | WIFI_PROTOCOL_LR);
  // O AP fica em 11b/g/n. O LR ligado acima fica guardado na memoria do Wi-Fi
  // e passa a valer tambem para o AP: a rede some para celular e PC, mesmo
  // com softAP devolvendo true. Visto na estufa em 21/12/2026 (protocolo do AP
  // 0xf); la sumiu a rede do modo de configuracao.
  esp_wifi_set_protocol(WIFI_IF_AP, WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G |
                                        WIFI_PROTOCOL_11N);
  WiFi.softAP("Sentinela-Hub", "sentinela123", CANAL_WIFI_RESERVA);
  if (!wifiSsid.isEmpty()) {
    WiFi.begin(wifiSsid.c_str(), wifiSenha.c_str());
    // Relogio para o timestampLeitura do /status. Pega sozinho quando a
    // conexao sair; sem internet o hub so nao informa o horario.
    configTime(0, 0, "pool.ntp.org", "a.st1.ntp.br");
    // Horario de Brasilia so para a tela; o timestampLeitura segue em UTC.
    setenv("TZ", "<-03>3", 1);
    tzset();
  }
}

void iniciarRadio() {
  // Sem economia de energia: conectado ao roteador, o ESP32 dorme entre os
  // beacons e perde os pacotes ESP-NOW que chegam nesse intervalo. A estufa
  // ja faz o mesmo (rede.ino); o hub nao fazia.
  WiFi.setSleep(false);
  const esp_err_t r = esp_now_init();
  Serial.printf("[hub] ESP-NOW: %s\n", r == ESP_OK ? "iniciado" : esp_err_to_name(r));
  if (r != ESP_OK) return;
  if (wifiSsid.isEmpty()) {
    const esp_err_t canal =
        esp_wifi_set_channel(CANAL_WIFI_RESERVA, WIFI_SECOND_CHAN_NONE);
    Serial.printf("[hub] canal ESP-NOW de reserva: %u (%s)\n",
                  CANAL_WIFI_RESERVA, esp_err_to_name(canal));
  }
  esp_now_register_recv_cb(aoReceber);
  esp_now_peer_info_t broadcast{};
  memset(broadcast.peer_addr, 0xFF, 6);
  broadcast.channel = 0;
  broadcast.encrypt = false;
  esp_now_add_peer(&broadcast);
}

// "Estou aqui" a cada 5 s, em broadcast. A estufa que ouve fixa o canal no do
// hub sem precisar que uma leitura dela chegue antes - e o log dela ("hub
// encontrado") mostra que o caminho hub -> estufa funciona.
void anunciarHub() {
  static unsigned long ultimo = 0;
  if (millis() - ultimo < 5000) return;
  ultimo = millis();
  Confirmacao aviso{};
  aviso.cabecalho.tipo = Tipo::confirmacao;
  aviso.cabecalho.sequencia = ++proximoIdComando;
  aviso.idComando = 0;
  aviso.aplicado = 1;
  // O anuncio segue a 1 Mbps, que toda estufa ouve; o codigo diz que este
  // hub recebe longo alcance.
  aviso.codigo = CODIGO_HUB_LONGO_ALCANCE;
  assinar(aviso);
  static const uint8_t TODOS[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  const esp_err_t r =
      esp_now_send(TODOS, reinterpret_cast<const uint8_t*>(&aviso), sizeof(aviso));
  static esp_err_t ultimoErro = ESP_OK;
  if (r != ultimoErro) {
    ultimoErro = r;
    Serial.printf("[hub] anuncio: %s (canal %d)\n", esp_err_to_name(r),
                  WiFi.channel());
  }
}
}  // namespace

void setup() {
  Serial.begin(115200);
  Serial.printf("[hub] boot %s\n", VERSAO_HUB);
  instance.begin();
  Serial.println("[hub] placa inicializada");
  conferirMedidorBateria();
  beginLvglHelper(instance);
  instance.setBrightness(DEVICE_MAX_BRIGHTNESS_LEVEL);

  montarTelas();
  // O giro e lido pela tarefaGiro; o leitor do LVGL disputaria a mesma fila.
  if (lv_indev_t* giro = lv_get_encoder_indev()) lv_indev_delete(giro);
  xTaskCreate(tarefaGiro, "giro", 3072, nullptr, 2, nullptr);
  pinMode(BOARD_USER_KEY, INPUT_PULLUP);

  // Entrega a primeira tela antes de tocar no radio ou no microSD. No modelo
  // Plus, SD/CC1101/nRF24 compartilham o SPI; uma falha de montagem nao pode
  // deixar o usuario olhando para uma tela preta sem diagnostico.
  for (int i = 0; i < 8; ++i) {
    lv_timer_handler();
    delay(5);
  }

  carregarConfig();
  lembrarEstufas();
  iniciarWifi();
  iniciarRadio();

  // O instance.begin() ja monta o microSD. A versao de diagnostico 0.1.1 tirou
  // a linha que guardava o resultado, e o rodape dizia "SD: ausente" com o
  // cartao funcionando (18/12/2026). Se o begin nao montou, tenta uma vez.
  sdOk = instance.isCardReady() || instance.installSD();
  Serial.printf("[hub] microSD: %s\n", sdOk ? "montado" : "ausente");

  servidor.on("/", HTTP_GET, rotaPagina);
  servidor.on("/estufas", HTTP_GET, rotaEstufas);
  servidor.on("/status", HTTP_GET, rotaStatus);
  servidor.on("/sincronizar", HTTP_POST, rotaSincronizar);
  servidor.on("/wifi", HTTP_POST, rotaWifi);
  servidor.on("/wifi/esquecer", HTTP_POST, rotaEsquecerWifi);
  servidor.begin();

  // Nome fixo na rede, como a estufa tem o dela (sentinela-xxxx.local): o IP
  // que o roteador entrega muda, o nome nao. Vale na rede da casa e na
  // Sentinela-Hub. O app ja resolve .local como sempre resolveu.
  if (MDNS.begin("sentinela-hub")) {
    MDNS.addService("http", "tcp", 80);
    Serial.println("[hub] mDNS: sentinela-hub.local");
  } else {
    Serial.println("[hub] mDNS: falhou");
  }
}

// Se cair do roteador, tenta de novo a cada 30 s. Antes o Hub dependia so da
// reconexao automatica, e ficava fora sem aviso.
void vigiarWifiCasa() {
  static unsigned long foraDesde = 0;
  if (wifiSsid.isEmpty() || WiFi.status() == WL_CONNECTED) {
    foraDesde = 0;
    return;
  }
  if (foraDesde == 0) foraDesde = millis();
  if (millis() - foraDesde < 30000) return;
  foraDesde = millis();
  Serial.println("[hub] Wi-Fi da casa fora; tentando de novo");
  WiFi.disconnect();
  WiFi.begin(wifiSsid.c_str(), wifiSenha.c_str());
}

void loop() {
  // Com o radio desligado nada disto pode rodar: vigiarWifiCasa ligaria o
  // Wi-Fi de volta sozinho.
  if (radioLigado) {
    servidor.handleClient();
    vigiarWifiCasa();
    responderLeituras();
    processarEventosRadio();
    gravarEstufasSeMudou();
    anunciarHub();
  }
  verificarBotaoCima();
  atualizarTela();
  lv_timer_handler();
  delay(2);
}
