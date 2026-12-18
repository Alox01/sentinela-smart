// epoch em milissegundos quando o NTP sincronizou; senao, fallback para millis().
long long nowMs() {
  time_t agora = time(nullptr);
  if (agora > 1700000000) {  // relogio plausivel (apos ~2023)
    return (long long)agora * 1000LL;
  }
  return (long long)millis();
}

// Converte o RSSI em algo que o produtor consiga ler. Aproximacao grosseira de
// proposito: serve para dizer "fraco" ou "bom", nao para medir.
int wifiSinalPercent() {
  if (WiFi.status() != WL_CONNECTED) return 0;
  long rssi = WiFi.RSSI();
  if (rssi <= -100) return 0;
  if (rssi >= -50) return 100;
  return (int)(2 * (rssi + 100));
}

// Nome da fase da cura correspondente ao ajuste atual. E vocabulario do
// produtor, nao do sistema: e assim que ele fala da estufada.
const char* fasePorAlvo(int alvo) {
  return logica::fasePorAlvo(alvo);
}

// Limite de incendio por temperatura. Espelha limiteFogo de logica.js: o
// aparelho e a nuvem precisam concordar sobre o que e fogo, e ate a v1.16.0 nao
// concordavam - o firmware usava 175 fixo enquanto o servidor ja acompanhava o
// ajuste. Com ajuste em 172, um alarmava aos 175 e o outro so aos 177.
//
// Acompanhar o ajuste importa porque a folga entre a maxima de trabalho
// (165 F) e o limite e de so 10 F, e o sensor fica no ar mais quente da estufa.
// Quem pede um ajuste alto de proposito nao deveria receber alarme de incendio
// por ter conseguido o que pediu.
// A regra vive em tres linguagens - aqui, em logica.js e em limiar_incendio.dart
// - e ja divergiu em campo. Com o teto de 165 F o ramo de cima virou inalcancavel,
// mas ele FICA: o teto e decisao de produto e pode mudar; a regra e do dominio.
// Apagar aqui e nao apagar nos outros dois seria recriar a divergencia de julho.
int limiteFogoF() {
  return logica::limiteFogoF(temperaturaAlvoF);
}

// Chave aleatoria de 32 hex (128 bits). Aleatoria e por aparelho e melhor que
// escolhida pelo produtor por dois motivos: nao repete entre aparelhos e nao e
// adivinhavel. `esp_random()` usa o gerador de hardware.
String gerarChaveAleatoria() {
  const char* hex = "0123456789abcdef";
  String chave;
  chave.reserve(32);
  for (int i = 0; i < 32; i++) chave += hex[esp_random() & 0x0F];
  return chave;
}

// Ha fogo agora? Chama vista pelo sensor de luz OU temperatura acima do limite
// de incendio. Nunca depende de umidade, e nunca e silenciavel por ajuste.
bool riscoIncendioAgora() {
  return leituraOk && temperaturaF > limiteFogoF();
}

// O silencio expirou? Comparacao com sinal para sobreviver ao rollover do
// millis() (~49 dias): negativo significa que o limite ainda esta no futuro.
bool estaSilenciado() {
  if (silencioAteMillis == 0) return false;
  if (logica::instanteChegou(millis(), silencioAteMillis)) {
    silencioAteMillis = 0;  // prazo vencido: volta a apitar
    return false;
  }
  return true;
}

unsigned long segundosAteReativarAlarme() {
  if (!estaSilenciado()) return 0;
  const unsigned long restanteMs = silencioAteMillis - millis();
  return (restanteMs + 999) / 1000;
}

// Silenciar e sempre "por 10 minutos a partir de agora" - nunca um liga/desliga.
// Apertar o botao de novo apenas reinicia o prazo, em vez de fazer a sirene
// voltar na hora, que era o comportamento antigo.
void silenciarPorPrazo() {
  silencioAteMillis = millis() + TEMPO_SILENCIO_MS;
  if (silencioAteMillis == 0) silencioAteMillis = 1;  // 0 e "nao silenciado"
  // Fotografa o fogo deste instante: e dele que o produtor esta ciente.
  luzCobertaPeloSilencio = alertaLuz;
  tempIncendioCobertaPeloSilencio = riscoIncendioAgora();
  digitalWrite(BUZZER, LOW);
  buzzerLigadoAgora = false;
}

// Rodada a cada ciclo enquanto o silencio vale. Responde se apareceu fogo que o
// silencio NAO cobre, e ao mesmo tempo descobre as causas que cessaram - uma
// chama que apaga e volta e fogo novo, e ninguem esta ciente dela ainda.
bool fogoNovoDuranteSilencio() {
  bool luzAgora = alertaLuz;
  bool tempAgora = riscoIncendioAgora();
  bool novo = (luzAgora && !luzCobertaPeloSilencio)
              || (tempAgora && !tempIncendioCobertaPeloSilencio);
  if (!luzAgora) luzCobertaPeloSilencio = false;
  if (!tempAgora) tempIncendioCobertaPeloSilencio = false;
  return novo;
}

// Encerra o silencio na hora, sem esperar o prazo vencer.
void reativarAlarme() {
  silencioAteMillis = 0;
  ultimoTempoBuzzer = 0;
}

// Sirene fisica ligada agora? Incendio ou temperatura fora da faixa. Os dois
// aceitam silencio temporario; fogo novo cancela o silencio em atualizarSaidas().
bool alarmeAtivoAgora() {
  if (!alertaLuz && !alertaTemperatura && !alertaSensorMudo) return false;
  // O silencio de 10 min cobre todos os alarmes, inclusive o fogo que ja estava
  // acontecendo quando o botao foi apertado. Fogo novo cancela o silencio em
  // atualizarSaidas(), entao aqui basta consultar.
  if (estaSilenciado()) return false;
  // Buzzer de temperatura desligado cala so o alarme comum.
  if (!alertaLuz && !buzzerTemperaturaAtivo && !riscoIncendioAgora()) {
    return false;
  }
  return true;
}

// Textos que o produtor le (aparecem no app e no corpo do push), entao vao
// acentuados. O JSON e UTF-8; o visor de 7 segmentos nao mostra texto de
// qualquer forma, entao nao ha motivo para escrever sem acento.
String avisoAtual() {
  if (alertaLuz) return "Sensor de chama ativado";
  if (riscoIncendioAgora()) return "Risco de incêndio";
  if (alertaTemperatura) {
    return temperaturaF > temperaturaAlvoF ? "Temperatura alta" : "Temperatura baixa";
  }
  if (!leituraOk) return "Sem leitura de temperatura";
  return "Estável";
}

// Cor do cartao no app, derivada do mesmo estado que gera o aviso.
String corStatusAtual() {
  if (alertaLuz || riscoIncendioAgora()) return "red";
  if (alertaTemperatura) return temperaturaF > temperaturaAlvoF ? "orange" : "purple";
  return "green";
}

// Confere a chave de quem esta mandando um comando. Leitura e livre na rede
// local; alterar o aparelho exige a chave dele.
bool tokenValido() {
  String esperado = tokenAparelho;
  if (esperado.length() == 0) return true;  // sem token = liberado

  String recebido = "";
  if (server.hasHeader("Authorization")) {
    String h = server.header("Authorization");
    if (h.startsWith("Bearer ")) recebido = h.substring(7);
  }
  if (recebido.length() == 0 && server.hasHeader("X-Device-Token")) {
    recebido = server.header("X-Device-Token");
  }
  if (recebido.length() == 0 && server.hasHeader("X-API-Token")) {
    recebido = server.header("X-API-Token");
  }
  recebido.trim();
  return recebido == esperado;
}
