#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <LilyGoLib.h>
#include <LV_Helper.h>
#include <Preferences.h>
#include <SD.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

#include "sentinela_radio_protocol.h"

using namespace sentinela_radio;

namespace {
constexpr size_t MAX_ESTUFAS = 8;
constexpr uint32_t SEM_SINAL_MS = 45000;
constexpr uint32_t PUSH_NUVEM_MS = 60000;
constexpr char VERSAO[] = "hub-0.1.1-diagnostico";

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
  unsigned long recebidoEmMs = 0;
  unsigned long enviadoNuvemEmMs = 0;
};

EstadoEstufa estufas[MAX_ESTUFAS];
WebServer servidor(80);
Preferences prefs;
bool sdOk = false;
lv_obj_t* titulo = nullptr;
lv_obj_t* resumo = nullptr;
lv_obj_t* rodape = nullptr;
lv_obj_t* bateria = nullptr;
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

EstadoEstufa* localizarPorId(const String& id) {
  for (auto& estufa : estufas) {
    if (estufa.usado && idHardware(estufa.chipId) == id) return &estufa;
  }
  return nullptr;
}

void jsonStatus(JsonDocument& doc, const EstadoEstufa& e) {
  JsonObject status = doc["status"].to<JsonObject>();
  status["idHardware"] = idHardware(e.chipId);
  status["timestampLeitura"] = static_cast<uint64_t>(millis());
  status["temperaturaAtual"] = e.temperaturaF;
  status["umidadeAtual"] = e.umidade;
  status["alertaIncendio"] = (e.flags & FlagsLeitura::alertaIncendio) != 0;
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
  status["versaoFirmware"] = VERSAO;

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

#if ESP_ARDUINO_VERSION_MAJOR >= 3
void aoReceber(const esp_now_recv_info_t* info, const uint8_t* dados,
               int tamanho) {
  const uint8_t* mac = info->src_addr;
  const int rssi = info->rx_ctrl ? info->rx_ctrl->rssi : 0;
#else
void aoReceber(const uint8_t* mac, const uint8_t* dados, int tamanho) {
  const int rssi = 0;
#endif
  if (tamanho == sizeof(Leitura)) {
    Leitura pacote{};
    memcpy(&pacote, dados, sizeof(pacote));
    if (!valido(pacote, Tipo::leitura)) return;
    portENTER_CRITICAL(&mux);
    EstadoEstufa* e = localizar(pacote.cabecalho.chipId, true);
    if (e != nullptr && pacote.cabecalho.sequencia >= e->sequencia) {
      memcpy(e->mac, mac, 6);
      e->temperaturaF = pacote.temperaturaF;
      e->umidade = pacote.umidade;
      e->temperaturaAlvoF = pacote.temperaturaAlvoF;
      e->umidadeAlvo = pacote.umidadeAlvo;
      e->flags = pacote.flags;
      e->sequencia = pacote.cabecalho.sequencia;
      e->configRevisao = pacote.configRevisao;
      e->rssi = rssi;
      e->recebidoEmMs = millis();
    }
    portEXIT_CRITICAL(&mux);
    if (e != nullptr) anexarSd(*e);
  }
}

void garantirPeer(const uint8_t* mac) {
  if (esp_now_is_peer_exist(mac)) return;
  esp_now_peer_info_t peer{};
  memcpy(peer.peer_addr, mac, 6);
  peer.channel = 0;
  peer.encrypt = false;
  esp_now_add_peer(&peer);
}

bool enviarComando(EstadoEstufa& e, JsonObjectConst entrada) {
  Comando comando{};
  comando.cabecalho.tipo = Tipo::comando;
  comando.cabecalho.sequencia = ++proximoIdComando;
  comando.cabecalho.chipId = e.chipId;
  comando.idComando = proximoIdComando;
  comando.timestampMs = millis();
  if (!entrada["temperaturaMeta"].isNull()) {
    comando.mascara |= alterarTemperatura;
    comando.temperaturaAlvoF = entrada["temperaturaMeta"].as<int>();
    comando.timestampMs = entrada["tempTimestamp"] | comando.timestampMs;
  }
  if (!entrada["umidadeMeta"].isNull()) {
    comando.mascara |= alterarUmidade;
    comando.umidadeAlvo = entrada["umidadeMeta"].as<int>();
    comando.timestampMs = entrada["umidTimestamp"] | comando.timestampMs;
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
  return esp_now_send(e.mac, reinterpret_cast<const uint8_t*>(&comando),
                      sizeof(comando)) == ESP_OK;
}

void rotaEstufas() {
  JsonDocument doc;
  JsonArray lista = doc["estufas"].to<JsonArray>();
  for (const auto& e : estufas) {
    if (!e.usado) continue;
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

void rotaPagina() {
  String pagina =
      "<!doctype html><meta name=viewport content='width=device-width'>"
      "<style>body{font-family:sans-serif;background:#101216;color:#eee;padding:20px}"
      "a{display:block;padding:16px;margin:10px 0;background:#20242b;color:#9fe870;"
      "border-radius:12px;text-decoration:none}</style><h1>Sentinela Hub</h1>"
      "<p>Central ESP-NOW ativa. Use o aplicativo para monitorar e comandar.</p>"
      "<a href='/estufas'>Ver estufas em JSON</a>";
  servidor.send(200, "text/html; charset=utf-8", pagina);
}

// Canto de cima, a direita: icone em 5 niveis, porcentagem e raio quando
// carregando. Le o medidor BQ27220 e o carregador BQ25896 a cada 5 s; a
// leitura e por I2C e nao precisa ser mais frequente que isso.
void atualizarBateria() {
  static unsigned long ultima = 0;
  if (ultima != 0 && millis() - ultima < 5000) return;
  ultima = millis();

  LilyGoPowerSnapshot energia;
  if (!instance.readPowerSnapshot(energia) || !energia.batteryPercent.valid ||
      (energia.batteryPresentValid && !energia.batteryPresent)) {
    // Sem bateria (so no USB) ou medidor fora: mostra so a tomada, se houver.
    lv_label_set_text(bateria, energia.vbusPresent ? LV_SYMBOL_USB : "");
    return;
  }

  int pct = (int)(energia.batteryPercent.value + 0.5f);
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  const char* icone = pct >= 90   ? LV_SYMBOL_BATTERY_FULL
                      : pct >= 65 ? LV_SYMBOL_BATTERY_3
                      : pct >= 40 ? LV_SYMBOL_BATTERY_2
                      : pct >= 15 ? LV_SYMBOL_BATTERY_1
                                  : LV_SYMBOL_BATTERY_EMPTY;
  const char* raio = energia.charging ? LV_SYMBOL_CHARGE " " : "";
  lv_label_set_text_fmt(bateria, "%s%s %d%%", raio, icone, pct);

  static int pctAnterior = -1;
  static bool carregandoAntes = false;
  if (pct != pctAnterior || energia.charging != carregandoAntes) {
    pctAnterior = pct;
    carregandoAntes = energia.charging;
    Serial.printf("[hub] bateria: %d%% %s (USB %s)\n", pct,
                  energia.charging ? "carregando" : "sem carregar",
                  energia.vbusPresent ? "ligado" : "desligado");
  }

  lv_color_t cor = energia.charging ? lv_palette_main(LV_PALETTE_GREEN)
                   : pct < 15       ? lv_palette_main(LV_PALETTE_RED)
                                    : lv_color_white();
  lv_obj_set_style_text_color(bateria, cor, 0);
}

void atualizarTela() {
  atualizarBateria();
  static unsigned long ultima = 0;
  if (millis() - ultima < 1000) return;
  ultima = millis();
  int total = 0;
  int online = 0;
  for (const auto& e : estufas) {
    if (!e.usado) continue;
    ++total;
    if (millis() - e.recebidoEmMs <= SEM_SINAL_MS) ++online;
  }
  lv_label_set_text_fmt(resumo, "%d estufa(s)  |  %d online", total, online);
  const String ip = WiFi.status() == WL_CONNECTED
                        ? WiFi.localIP().toString()
                        : WiFi.softAPIP().toString();
  lv_label_set_text_fmt(rodape, "Wi-Fi: %s   SD: %s\n%s",
                        WiFi.status() == WL_CONNECTED ? "casa" : "proprio",
                        sdOk ? "OK" : "ausente", ip.c_str());
}

void carregarConfig() {
  prefs.begin("sent-hub", true);
  wifiSsid = prefs.getString("ssid", "");
  wifiSenha = prefs.getString("senha", "");
  cloudUrl = prefs.getString("cloud", "https://estufa-server.onrender.com");
  tokenHub = prefs.getString("token", "");
  prefs.end();
}

void iniciarWifi() {
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP("Sentinela-Hub", "sentinela123");
  if (!wifiSsid.isEmpty()) {
    WiFi.begin(wifiSsid.c_str(), wifiSenha.c_str());
  }
}

void iniciarRadio() {
  if (esp_now_init() != ESP_OK) return;
  esp_now_register_recv_cb(aoReceber);
}
}  // namespace

void setup() {
  Serial.begin(115200);
  Serial.println("[hub] boot 0.1.1");
  instance.begin();
  Serial.println("[hub] placa inicializada");
  beginLvglHelper(instance);
  instance.setBrightness(DEVICE_MAX_BRIGHTNESS_LEVEL);

  titulo = lv_label_create(lv_screen_active());
  lv_label_set_text(titulo, "SENTINELA HUB");
  lv_obj_align(titulo, LV_ALIGN_TOP_MID, 0, 14);
  resumo = lv_label_create(lv_screen_active());
  lv_label_set_text(resumo, "Aguardando estufas...");
  lv_obj_align(resumo, LV_ALIGN_CENTER, 0, -5);
  rodape = lv_label_create(lv_screen_active());
  lv_obj_set_style_text_align(rodape, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(rodape, LV_ALIGN_BOTTOM_MID, 0, -12);
  lv_label_set_text(rodape, "Iniciando rede...");
  bateria = lv_label_create(lv_screen_active());
  lv_obj_align(bateria, LV_ALIGN_TOP_RIGHT, -6, 4);
  lv_label_set_text(bateria, "");

  // Entrega a primeira tela antes de tocar no radio ou no microSD. No modelo
  // Plus, SD/CC1101/nRF24 compartilham o SPI; uma falha de montagem nao pode
  // deixar o usuario olhando para uma tela preta sem diagnostico.
  for (int i = 0; i < 8; ++i) {
    lv_timer_handler();
    delay(5);
  }

  carregarConfig();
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
  servidor.begin();
}

void loop() {
  servidor.handleClient();
  atualizarTela();
  lv_timer_handler();
  delay(2);
}
