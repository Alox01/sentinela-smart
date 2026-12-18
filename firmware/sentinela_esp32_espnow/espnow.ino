#include <esp_now.h>
#include <esp_wifi.h>
#include "../sentinela_radio_protocol.h"

using namespace sentinela_radio;

// O hub e descoberto por broadcast. Depois da primeira resposta, seu MAC fica
// salvo em RAM. A busca percorre canais quando o roteador muda sem depender do
// painel administrado pelo provedor.
uint8_t macHub[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
bool hubConhecido = false;
uint8_t canalEspNow = 1;
uint32_t sequenciaRadio = 0;
unsigned long ultimaLeituraRadioMs = 0;
unsigned long ultimaRespostaHubMs = 0;
unsigned long ultimaBuscaCanalMs = 0;
const unsigned long INTERVALO_RADIO_MS = 10000;
const unsigned long HUB_PERDIDO_MS = 45000;

void cadastrarPeerHub(const uint8_t* mac) {
  memcpy(macHub, mac, 6);
  esp_now_del_peer(macHub);
  esp_now_peer_info_t peer{};
  memcpy(peer.peer_addr, macHub, 6);
  peer.channel = 0;
  peer.encrypt = false;  // prototipo: ativar LMK no pareamento antes do campo
  esp_now_add_peer(&peer);
  hubConhecido = true;
  ultimaRespostaHubMs = millis();
}

void confirmarComando(uint32_t idComando, bool aplicado, uint8_t codigo) {
  if (!hubConhecido) return;
  Confirmacao resposta{};
  resposta.cabecalho.tipo = Tipo::confirmacao;
  resposta.cabecalho.sequencia = ++sequenciaRadio;
  resposta.cabecalho.chipId = ESP.getEfuseMac() & 0xFFFFFFFFFFFFULL;
  resposta.idComando = idComando;
  resposta.aplicado = aplicado ? 1 : 0;
  resposta.codigo = codigo;
  assinar(resposta);
  esp_now_send(macHub, reinterpret_cast<const uint8_t*>(&resposta),
               sizeof(resposta));
}

void aplicarComandoRadio(const Comando& comando) {
  if (!valido(comando, Tipo::comando)) return;
  JsonDocument entrada;
  const long long ts = comando.timestampMs > 0 ? comando.timestampMs : nowMs();
  if (comando.mascara & alterarTemperatura) {
    entrada["temperaturaMeta"] = comando.temperaturaAlvoF;
    entrada["tempTimestamp"] = ts;
  }
  if (comando.mascara & alterarUmidade) {
    entrada["umidadeMeta"] = comando.umidadeAlvo;
    entrada["umidTimestamp"] = ts;
  }
  if (comando.mascara & alterarSilencio) {
    entrada["modoSilencioso"] = comando.silenciar != 0;
    entrada["modoSilenciosoTimestamp"] = ts;
  }
  if (comando.mascara & alterarBuzzer) {
    entrada["buzzerAtivo"] = comando.buzzerAtivo != 0;
    entrada["buzzerTimestamp"] = ts;
  }
  if (comando.mascara & alterarTravaVentoinha) {
    entrada["ventoinhaBloqueada"] = comando.ventoinhaBloqueada != 0;
    entrada["ventoinhaBloqueadaTimestamp"] = ts;
  }
  if (comando.mascara & alterarVentoinhaAtiva) {
    entrada["ventoinhaAtiva"] = comando.ventoinhaAtiva != 0;
    entrada["ventoinhaAtivaTimestamp"] = ts;
  }
  JsonDocument resultado;
  JsonArray aplicadas = resultado["aplicadas"].to<JsonArray>();
  JsonArray ignoradas = resultado["ignoradas"].to<JsonArray>();
  travarEstado();
  aplicarAjustes(entrada.as<JsonObjectConst>(), aplicadas, ignoradas);
  soltarEstado();
  confirmarComando(comando.idComando, !aplicadas.isNull(), 0);
}

#if ESP_ARDUINO_VERSION_MAJOR >= 3
void aoReceberEspNow(const esp_now_recv_info_t* info, const uint8_t* dados,
                     int tamanho) {
  const uint8_t* mac = info->src_addr;
#else
void aoReceberEspNow(const uint8_t* mac, const uint8_t* dados, int tamanho) {
#endif
  if (tamanho == sizeof(Comando)) {
    cadastrarPeerHub(mac);
    Comando comando{};
    memcpy(&comando, dados, sizeof(comando));
    aplicarComandoRadio(comando);
  }
}

void iniciarEspNow() {
  WiFi.mode(WIFI_STA);
  if (esp_now_init() != ESP_OK) {
    registrar(F("ESP-NOW falhou ao iniciar"));
    return;
  }
  esp_now_register_recv_cb(aoReceberEspNow);
  esp_now_peer_info_t broadcast{};
  memset(broadcast.peer_addr, 0xFF, 6);
  broadcast.channel = 0;
  broadcast.encrypt = false;
  esp_now_add_peer(&broadcast);
  registrar(F("ESP-NOW iniciado"));
}

void enviarLeituraEspNow() {
  Leitura pacote{};
  pacote.cabecalho.tipo = Tipo::leitura;
  pacote.cabecalho.sequencia = ++sequenciaRadio;
  pacote.cabecalho.chipId = ESP.getEfuseMac() & 0xFFFFFFFFFFFFULL;
  pacote.temperaturaF = temperaturaF;
  pacote.umidade = umidade;
  pacote.temperaturaAlvoF = temperaturaAlvoF;
  pacote.umidadeAlvo = umidadeAlvo;
  if (leituraOk) pacote.flags |= FlagsLeitura::leituraOk;
  if (umidadeOk) pacote.flags |= FlagsLeitura::umidadeOk;
  if (alertaTemperatura) pacote.flags |= FlagsLeitura::alertaTemperatura;
  if (alertaLuz || temperaturaF >= limiteFogoF())
    pacote.flags |= FlagsLeitura::alertaIncendio;
  if (alertaSensorMudo) pacote.flags |= FlagsLeitura::sensorTemperaturaMudo;
  if (ventoinhaLigada) pacote.flags |= FlagsLeitura::ventoinhaLigada;
  if (ventoinhaBloqueada) pacote.flags |= FlagsLeitura::ventoinhaBloqueada;
  if (ventoinhaAtiva) pacote.flags |= FlagsLeitura::ventoinhaAtiva;
  if (buzzerTemperaturaAtivo) pacote.flags |= FlagsLeitura::buzzerAtivo;
  if (estaSilenciado()) pacote.flags |= FlagsLeitura::buzzerSilenciado;
  pacote.ligadoHaSegundos = millis() / 1000;
  pacote.configRevisao = configRevisao;
  assinar(pacote);
  const uint8_t* destino = hubConhecido ? macHub : nullptr;
  esp_now_send(destino, reinterpret_cast<const uint8_t*>(&pacote),
               sizeof(pacote));
}

void manterEspNow() {
  const unsigned long agora = millis();
  if (agora - ultimaLeituraRadioMs >= INTERVALO_RADIO_MS) {
    ultimaLeituraRadioMs = agora;
    enviarLeituraEspNow();
  }
  if (hubConhecido && agora - ultimaRespostaHubMs > HUB_PERDIDO_MS) {
    hubConhecido = false;
    memset(macHub, 0xFF, sizeof(macHub));
  }
  // Quando nao ha Wi-Fi normal, percorre canais. Se estiver conectado, o canal
  // do roteador manda e a descoberta acontece nele.
  if (!hubConhecido && WiFi.status() != WL_CONNECTED &&
      agora - ultimaBuscaCanalMs >= 1200) {
    ultimaBuscaCanalMs = agora;
    canalEspNow = canalEspNow >= 13 ? 1 : canalEspNow + 1;
    esp_wifi_set_channel(canalEspNow, WIFI_SECOND_CHAN_NONE);
    enviarLeituraEspNow();
  }
}
