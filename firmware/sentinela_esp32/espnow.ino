// Transporte ESP-NOW para o Sentinela Hub. Entra em todo binario; compilado com
// -DSENTINELA_SEM_ESPNOW este arquivo fica vazio para o compilador.
#ifdef SENTINELA_ESPNOW
//
// Os includes do protocolo e do esp_now ficam no arquivo principal: o Arduino
// gera os prototipos das funcoes de todas as abas antes da primeira funcao, e
// os tipos (Comando, esp_now_recv_info_t) precisam existir ali.
//
// Sem `using namespace`: o protocolo tem nomes como leituraOk e
// ventoinhaAtiva, iguais a variaveis globais do sketch, e o "using" vazava
// para as outras abas e deixava 30 referencias ambiguas (18/12/2026).
namespace sr = sentinela_radio;

// O hub e descoberto por broadcast e responde a cada leitura. Na primeira
// resposta o MAC dele fica guardado e a estufa para de trocar de canal.
uint8_t macHub[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
bool hubConhecido = false;
bool espNowIniciado = false;
uint8_t canalEspNow = 1;
uint32_t sequenciaRadio = 0;
unsigned long ultimaLeituraRadioMs = 0;
unsigned long ultimaRespostaHubMs = 0;
unsigned long ultimaBuscaCanalMs = 0;
const unsigned long INTERVALO_RADIO_MS = 10000;
const unsigned long HUB_PERDIDO_MS = 45000;

// O callback do ESP-NOW roda na tarefa do Wi-Fi. Ali so se copia; quem aplica
// o comando e o laco, como acontece com o que vem da nuvem e do /sincronizar.
portMUX_TYPE muxRadio = portMUX_INITIALIZER_UNLOCKED;
sr::Comando comandoRecebido;
bool haComandoRecebido = false;
uint8_t macComandoRecebido[6];
bool haRespostaDoHub = false;
uint8_t macRespostaDoHub[6];
// Longo alcance (LR, 250 kbps): cada lado so manda nele para quem disse que
// recebe. Dentro de casa o hub ouvia a estufa a -90 dBm e perdia leituras
// (20/12/2026); o LR aguenta uns 6 a 8 dB a mais.
bool hubLongoAlcance = false;
bool haHubLongoAlcance = false;

void aplicarTaxaHub() {
  if (!hubConhecido || !hubLongoAlcance) return;
  esp_now_rate_config_t taxa{};
  taxa.phymode = WIFI_PHY_MODE_LR;
  taxa.rate = WIFI_PHY_RATE_LORA_250K;
  esp_now_set_peer_rate_config(macHub, &taxa);
}

void cadastrarPeerHub(const uint8_t* mac) {
  if (!hubConhecido || memcmp(macHub, mac, 6) != 0) {
    if (hubConhecido) esp_now_del_peer(macHub);
    memcpy(macHub, mac, 6);
    if (!esp_now_is_peer_exist(macHub)) {
      esp_now_peer_info_t peer{};
      memcpy(peer.peer_addr, macHub, 6);
      peer.channel = 0;      // canal atual do radio
      peer.encrypt = false;  // prototipo: ativar LMK no pareamento antes do campo
      esp_now_add_peer(&peer);
    }
    hubConhecido = true;
    aplicarTaxaHub();
    registrar(F("ESP-NOW: hub encontrado"));
  }
  ultimaRespostaHubMs = millis();
}

void confirmarComando(uint32_t idComando, bool aplicado, uint8_t codigo) {
  if (!hubConhecido) return;
  sr::Confirmacao resposta{};
  resposta.cabecalho.tipo = sr::Tipo::confirmacao;
  resposta.cabecalho.sequencia = ++sequenciaRadio;
  resposta.cabecalho.chipId = ESP.getEfuseMac() & 0xFFFFFFFFFFFFULL;
  resposta.idComando = idComando;
  resposta.aplicado = aplicado ? 1 : 0;
  resposta.codigo = codigo;
  sr::assinar(resposta);
  esp_now_send(macHub, reinterpret_cast<const uint8_t*>(&resposta),
               sizeof(resposta));
}

// Nome completo no parametro: o prototipo gerado pelo Arduino fica antes do
// apelido `sr`.
void aplicarComandoRadio(const sentinela_radio::Comando& comando) {
  // Sem horario do app, usa o relogio da propria estufa. O hub manda 0 quando
  // nao recebeu horario; antes mandava o millis() dele, um "1970" que perdia
  // para qualquer ajuste ja gravado e era descartado em silencio.
  const long long ts = comando.timestampMs > 0 ? comando.timestampMs : nowMs();
  JsonDocument entrada;
  if (comando.mascara & sr::alterarTemperatura) {
    entrada["temperaturaMeta"] = comando.temperaturaAlvoF;
    entrada["tempTimestamp"] = ts;
  }
  if (comando.mascara & sr::alterarUmidade) {
    entrada["umidadeMeta"] = comando.umidadeAlvo;
    entrada["umidTimestamp"] = ts;
  }
  if (comando.mascara & sr::alterarSilencio) {
    entrada["modoSilencioso"] = comando.silenciar != 0;
    entrada["modoSilenciosoTimestamp"] = ts;
  }
  if (comando.mascara & sr::alterarBuzzer) {
    entrada["buzzerAtivo"] = comando.buzzerAtivo != 0;
    entrada["buzzerTimestamp"] = ts;
  }
  if (comando.mascara & sr::alterarTravaVentoinha) {
    entrada["ventoinhaBloqueada"] = comando.ventoinhaBloqueada != 0;
    entrada["ventoinhaBloqueadaTimestamp"] = ts;
  }
  if (comando.mascara & sr::alterarVentoinhaAtiva) {
    entrada["ventoinhaAtiva"] = comando.ventoinhaAtiva != 0;
    entrada["ventoinhaAtivaTimestamp"] = ts;
  }
  JsonDocument resultado;
  JsonArray aplicadas = resultado["aplicadas"].to<JsonArray>();
  JsonArray ignoradas = resultado["ignoradas"].to<JsonArray>();
  travarEstado();
  aplicarAjustes(entrada.as<JsonObjectConst>(), aplicadas, ignoradas);
  soltarEstado();
  // Antes: !aplicadas.isNull(), sempre verdadeiro. Agora diz a verdade.
  confirmarComando(comando.idComando, aplicadas.size() > 0,
                   ignoradas.size() > 0 ? 1 : 0);
}

#if ESP_ARDUINO_VERSION_MAJOR >= 3
void aoReceberEspNow(const esp_now_recv_info_t* info, const uint8_t* dados,
                     int tamanho) {
  const uint8_t* mac = info->src_addr;
#else
void aoReceberEspNow(const uint8_t* mac, const uint8_t* dados, int tamanho) {
#endif
  if (tamanho == sizeof(sr::Comando)) {
    sr::Comando comando;
    memcpy(&comando, dados, sizeof(comando));
    if (!sr::valido(comando, sr::Tipo::comando)) return;
    portENTER_CRITICAL(&muxRadio);
    comandoRecebido = comando;
    memcpy(macComandoRecebido, mac, 6);
    haComandoRecebido = true;
    portEXIT_CRITICAL(&muxRadio);
  } else if (tamanho == sizeof(sr::Confirmacao)) {
    // Resposta do hub a uma leitura (idComando 0). E o que fixa o canal.
    sr::Confirmacao resposta;
    memcpy(&resposta, dados, sizeof(resposta));
    if (!sr::valido(resposta, sr::Tipo::confirmacao)) return;
    portENTER_CRITICAL(&muxRadio);
    memcpy(macRespostaDoHub, mac, 6);
    haRespostaDoHub = true;
    if (resposta.idComando == 0 &&
        resposta.codigo == sr::CODIGO_HUB_LONGO_ALCANCE) {
      haHubLongoAlcance = true;
    }
    portEXIT_CRITICAL(&muxRadio);
  }
}

void iniciarEspNow() {
  // Nao troca o modo do radio: no setup ele ja esta em STA (conectarWifi) e no
  // modo de configuracao em AP. Forcar STA aqui derrubaria a rede de config.
  if (WiFi.getMode() == WIFI_OFF) return;
  if (esp_now_init() != ESP_OK) {
    registrar(F("ESP-NOW falhou ao iniciar"));
    return;
  }
  // Recebe tambem longo alcance, sem deixar de falar 11b/g/n com o roteador.
  if (WiFi.getMode() & WIFI_MODE_STA) {
    esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G |
                                           WIFI_PROTOCOL_11N | WIFI_PROTOCOL_LR);
  }
  hubLongoAlcance = false;
  esp_now_register_recv_cb(aoReceberEspNow);
  esp_now_peer_info_t broadcast{};
  memset(broadcast.peer_addr, 0xFF, 6);
  broadcast.channel = 0;
  broadcast.encrypt = false;
  esp_now_add_peer(&broadcast);
  hubConhecido = false;
  espNowIniciado = true;
  registrar(F("ESP-NOW iniciado"));
}

void enviarLeituraEspNow() {
  sr::Leitura pacote{};
  pacote.cabecalho.tipo = sr::Tipo::leitura;
  pacote.cabecalho.sequencia = ++sequenciaRadio;
  pacote.cabecalho.chipId = ESP.getEfuseMac() & 0xFFFFFFFFFFFFULL;
  pacote.temperaturaF = temperaturaF;
  pacote.umidade = umidade;
  pacote.temperaturaAlvoF = temperaturaAlvoF;
  pacote.umidadeAlvo = umidadeAlvo;
  if (leituraOk) pacote.flags |= sr::FlagsLeitura::leituraOk;
  if (umidadeOk) pacote.flags |= sr::FlagsLeitura::umidadeOk;
  if (alertaTemperatura) pacote.flags |= sr::FlagsLeitura::alertaTemperatura;
  if (alertaLuz || (leituraOk && temperaturaF > limiteFogoF()))
    pacote.flags |= sr::FlagsLeitura::alertaIncendio;
  if (alertaSensorMudo)
    pacote.flags |= sr::FlagsLeitura::sensorTemperaturaMudo;
  if (ventoinhaLigada) pacote.flags |= sr::FlagsLeitura::ventoinhaLigada;
  if (ventoinhaBloqueada) pacote.flags |= sr::FlagsLeitura::ventoinhaBloqueada;
  if (ventoinhaAtiva) pacote.flags |= sr::FlagsLeitura::ventoinhaAtiva;
  if (buzzerTemperaturaAtivo) pacote.flags |= sr::FlagsLeitura::buzzerAtivo;
  if (estaSilenciado()) pacote.flags |= sr::FlagsLeitura::buzzerSilenciado;
  pacote.flags |= sr::FlagsLeitura::longoAlcance;
  pacote.ligadoHaSegundos = millis() / 1000;
  pacote.configRevisao = configRevisao;
  sr::assinar(pacote);
  const uint8_t* destino = hubConhecido ? macHub : nullptr;
  esp_now_send(destino, reinterpret_cast<const uint8_t*>(&pacote),
               sizeof(pacote));
}

// Desliga o ESP-NOW ANTES de desmontar o Wi-Fi. WiFi.disconnect(true) leva o
// radio a WIFI_OFF e o nucleo chama esp_wifi_deinit(), que desfaz o ESP-NOW por
// baixo - mas espNowIniciado continuava true quando o modo seguinte subia na
// mesma volta do laco, e cada envio dali em diante falhava com "esp now not
// init" (visto no aparelho em 21/12/2026). manterEspNow() liga de novo sozinho
// quando o radio voltar.
void pararEspNow() {
  if (!espNowIniciado) return;
  esp_now_unregister_recv_cb();
  esp_now_deinit();
  espNowIniciado = false;
  hubConhecido = false;
  hubLongoAlcance = false;
  memset(macHub, 0xFF, sizeof(macHub));
}

void manterEspNow() {
  // A remontagem do radio (rede.ino) passa por WIFI_OFF, que desfaz o
  // ESP-NOW. Antes ele nao voltava mais ate reiniciar - justamente quando o
  // roteador caiu, que e o caso para o qual o hub existe.
  // Estufa sem Wi-Fi da casa configurado: conectarWifi() nem liga o radio, e o
  // ESP-NOW nunca subia - logo na propriedade sem internet, onde o hub e a
  // unica ponte. Liga em STA so para o ESP-NOW. Na remontagem, nao: ali o
  // desligado e de proposito e rede.ino religa sozinho.
  if (WiFi.getMode() == WIFI_OFF && wifiSsid.length() == 0 &&
      !radioDesligadoParaRemontar && !modoConfig) {
    WiFi.mode(WIFI_STA);
  }
  if (WiFi.getMode() == WIFI_OFF) {
    if (espNowIniciado) {
      espNowIniciado = false;
      hubConhecido = false;
      memset(macHub, 0xFF, sizeof(macHub));
    }
    return;
  }
  if (!espNowIniciado) iniciarEspNow();
  if (!espNowIniciado) return;

  bool temComando = false;
  sr::Comando comando;
  uint8_t macComando[6];
  bool temResposta = false;
  uint8_t macResposta[6];
  portENTER_CRITICAL(&muxRadio);
  if (haComandoRecebido) {
    comando = comandoRecebido;
    memcpy(macComando, macComandoRecebido, 6);
    haComandoRecebido = false;
    temComando = true;
  }
  if (haRespostaDoHub) {
    memcpy(macResposta, macRespostaDoHub, 6);
    haRespostaDoHub = false;
    temResposta = true;
  }
  portEXIT_CRITICAL(&muxRadio);
  bool hubAvisouLongoAlcance = false;
  portENTER_CRITICAL(&muxRadio);
  hubAvisouLongoAlcance = haHubLongoAlcance;
  haHubLongoAlcance = false;
  portEXIT_CRITICAL(&muxRadio);
  if (temResposta) cadastrarPeerHub(macResposta);
  if (hubAvisouLongoAlcance && !hubLongoAlcance && hubConhecido) {
    hubLongoAlcance = true;
    aplicarTaxaHub();
    registrar(F("ESP-NOW: longo alcance com o hub"));
  }
  if (temComando) {
    cadastrarPeerHub(macComando);
    aplicarComandoRadio(comando);
    // Leitura nova ja com o comando aplicado. Esperar o ritmo normal (10 s)
    // deixava o Hub mostrando o valor antigo, e no app o ajuste parecia voltar
    // sozinho ate a proxima leitura.
    ultimaLeituraRadioMs = millis();
    enviarLeituraEspNow();
  }

  const unsigned long agora = millis();
  if (agora - ultimaLeituraRadioMs >= INTERVALO_RADIO_MS) {
    ultimaLeituraRadioMs = agora;
    enviarLeituraEspNow();
  }
  if (hubConhecido && agora - ultimaRespostaHubMs > HUB_PERDIDO_MS) {
    hubConhecido = false;
    esp_now_del_peer(macHub);
    memset(macHub, 0xFF, sizeof(macHub));
    registrar(F("ESP-NOW: hub sem resposta, procurando de novo"));
  }
  // Sem Wi-Fi normal e sem hub, percorre os canais 1-13. Conectada, o canal do
  // roteador manda. No modo de configuracao NUNCA: trocar o canal derruba o
  // celular da rede Sentinela-Config e a atualizacao pelo Wi-Fi.
  if (!hubConhecido && !modoConfig && WiFi.status() != WL_CONNECTED &&
      agora - ultimaBuscaCanalMs >= 1200) {
    ultimaBuscaCanalMs = agora;
    canalEspNow = canalEspNow >= 13 ? 1 : canalEspNow + 1;
    esp_wifi_set_channel(canalEspNow, WIFI_SECOND_CHAN_NONE);
    enviarLeituraEspNow();
  }
}

#endif  // SENTINELA_ESPNOW
