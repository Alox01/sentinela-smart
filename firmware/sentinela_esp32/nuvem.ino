// Todo cliente da nuvem nasce aqui, para nenhum escapar sem prazo. Eram tres
// construcoes identicas, e as tres sem timeout - consertar uma e esquecer as
// outras seria o caminho natural sem um lugar so.
//
// O setTimeout do HTTPClient NAO cobre o aperto de mao TLS: ele vale para a
// leitura da resposta. O aperto de mao tem prazo proprio, no cliente seguro, e
// e ele que chegava aos 120 s.
void prepararConexaoNuvem(WiFiClientSecure &cliente, HTTPClient &http) {
  cliente.setInsecure();  // nao valida certificado (simplifica; ok para o TCC)
  cliente.setHandshakeTimeout(TIMEOUT_HANDSHAKE_S);
  http.setConnectTimeout(TIMEOUT_CONEXAO_MS);
  http.setTimeout(TIMEOUT_RESPOSTA_MS);
}

// Por que o aparelho ligou desta vez. "O display apagou e voltou" tem duas
// causas que parecem iguais de fora e se consertam de jeitos diferentes: o laco
// parado esperando a rede, com o visor congelado, ou o chip reiniciando de
// verdade. Sem esta linha nao dava para separar as duas.
//
// No ESP32 o botao EN costuma ser reportado como ligar na energia, e nao como
// reset externo - por isso os dois dividem a mesma frase.
const char* motivoDoReinicio() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:   return "ligado na energia (ou botao EN)";
    case ESP_RST_SW:        return "reinicio pedido pelo proprio firmware";
    case ESP_RST_PANIC:     return "TRAVOU: excecao no codigo";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:       return "TRAVOU: cao de guarda";
    case ESP_RST_BROWNOUT:  return "QUEDA DE TENSAO";
    case ESP_RST_EXT:       return "reset externo";
    case ESP_RST_DEEPSLEEP: return "saiu do sono profundo";
    default:                return "desconhecido";
  }
}

// Empurra a leitura atual para a nuvem (POST /leitura), que guarda o estado ao
// vivo por aparelho para o /status remoto refletir este ESP em vez do simulador.
// Roda na tarefa da nuvem, no nucleo 0: o handshake HTTPS de 1-2 s nao segura o
// laco de controle.
void empurrarLeituraNuvem() {
  if (strlen(CLOUD_URL) == 0) return;
  if (WiFi.status() != WL_CONNECTED) return;

  JsonDocument doc;
  doc["idHardware"] = idHardware;
  doc["timestampLeitura"] = nowMs();
  doc["temperaturaAtual"] = temperaturaF;
  doc["umidadeAtual"] = umidade;
  doc["temEnergia"] = true;
  doc["temInternet"] = true;
  doc["sinalWifi"] = wifiSinalPercent();
  // Endereco do aparelho na rede local. Vai junto porque, ate aqui, o nome mDNS
  // era a UNICA porta local do app - e quando ele falha (sufixo, roteador ou
  // celular que nao resolve .local) nao sobrava nada, com a nuvem funcionando
  // escondendo o problema. Com o endereco guardado, o app ganha uma segunda
  // porta e da para dizer de fora onde o aparelho esta.
  doc["ipLocal"] = WiFi.localIP().toString();
  doc["alarmeAtivo"] = alarmeAtivoAgora();
  // A CONDICAO de temperatura fora da faixa, separada de `alarmeAtivo` (que diz
  // se a sirene esta tocando agora). Os dois divergem quando o produtor desliga
  // a sirene deste aparelho ou pede os 10 min de silencio - e o aviso no celular
  // nao pode depender disso: ele tem tela de preferencias propria, e desligar a
  // sirene da estufa e um pedido sobre o barulho ali, nao sobre ser avisado.
  doc["alertaTemperatura"] = alertaTemperatura;
  doc["alertaIncendio"] = (alertaLuz || riscoIncendioAgora());
  doc["segundosAteReativarAlarme"] = segundosAteReativarAlarme();
  // A falha que ja virou alarme (5 min seguidos). A nuvem manda push por ele e o
  // app mostra que a temperatura na tela e a ultima lida.
  doc["sensorTemperaturaMudo"] = alertaSensorMudo;
  doc["perigoChama"] = alertaLuz;
  doc["riscoIncendio"] = riscoIncendioAgora();
  // Nomes herdados do contrato da nuvem, que nao se mudam sem mexer no servidor
  // e no app junto. `aquecedorLigado` e o PEDIDO do termostato
  // (ledControleLigado); `ventiladorLigado` e o rele de fato, que difere com a
  // trava, o fogo ou as esperas. Nao ha aquecedor nem umidificador.
  doc["aquecedorLigado"] = ledControleLigado;
  doc["ventiladorLigado"] = ventoinhaLigada;
  doc["ventoinhaBloqueada"] = ventoinhaBloqueada;  // ver handleStatus()
  doc["ventoinhaAtiva"] = ventoinhaAtiva;
  doc["segundosAteDestravar"] = segundosAteDestravarVentoinha();
  doc["segundosAteLiberarAposChama"] =
      alertaLuz ? 0 : segundosAteLiberarAposChama();
  doc["modoRecuperacaoVentoinha"] = modoRecuperacaoVentoinha;
  doc["pausaRecuperacaoVentoinha"] = pausaRecuperacaoVentoinha;
  doc["segundosAteAlternarRecuperacao"] =
      segundosAteAlternarRecuperacao();
  doc["umidificadorLigado"] = false;
  doc["faseAtual"] = fasePorAlvo(temperaturaAlvoF);
  doc["aviso"] = avisoAtual();
  doc["corStatus"] = corStatusAtual();
  doc["fonte"] = "hardware";
  // Vai junto da leitura para dar para saber, pela nuvem, qual firmware cada
  // aparelho em campo esta rodando - sem isso so olhando o Serial no local.
  doc["versaoFirmware"] = VERSAO_FIRMWARE;
  doc["tetoAjusteF"] = ALVO_MAXIMO_F;  // 165 padrao, 200 fogo alto

  JsonObject config = doc["config"].to<JsonObject>();
  config["idHardware"] = idHardware;
  config["temperaturaMeta"] = temperaturaAlvoF;
  config["tempTimestamp"] = tempTimestamp;
  config["umidadeMeta"] = umidadeAlvo;
  config["umidTimestamp"] = umidTimestamp;
  config["modoSilencioso"] = estaSilenciado();
  config["modoSilenciosoTimestamp"] = modoSilenciosoTimestamp;
  config["buzzerAtivo"] = buzzerTemperaturaAtivo;
  config["buzzerTimestamp"] = buzzerTimestamp;
  config["ventoinhaBloqueada"] = ventoinhaBloqueada;
  config["ventoinhaBloqueadaTimestamp"] = ventoinhaBloqueadaTimestamp;
  config["ventoinhaAtiva"] = ventoinhaAtiva;
  config["ventoinhaAtivaTimestamp"] = ventoinhaAtivaTimestamp;
  escreverConfigVentoinha(config);

  String corpo;
  serializeJson(doc, corpo);

  WiFiClientSecure cliente;
  HTTPClient http;
  prepararConexaoNuvem(cliente, http);
  String url = String(CLOUD_URL) + "/leitura";
  if (!http.begin(cliente, url)) return;
  http.addHeader("Content-Type", "application/json");
  travarEstado();
  const String chaveDoEnvio = tokenAparelho;
  soltarEstado();
  if (chaveDoEnvio.length() > 0) {
    http.addHeader("X-Device-Token", chaveDoEnvio);
  }
  int codigo = http.POST(corpo);
  registrar("Push nuvem -> HTTP " + String(codigo));
  http.end();

  // A nuvem so aceita esta leitura se ja conhecer a chave que foi junto (ou se
  // ela for a universal). Aceitou uma chave propria: o registro ou a troca que
  // sincronizarChaveNuvem() tentava ja valeu la. Sem isto, uma troca cuja
  // resposta se perdeu no caminho (a nuvem gravou, o aparelho estourou o prazo)
  // ficava tentando de novo a cada 20 s com a chave ANTIGA - que a nuvem ja
  // tinha descartado - e levando 401 para sempre, com uma chamada HTTPS
  // bloqueante a mais em cada ciclo. Visto no Serial em 14/09/2026.
  travarEstado();
  const bool faltavaConfirmar =
      !chaveRegistradaNaNuvem || chaveAnterior.length() > 0;
  const bool registroDadoPorFeito =
      chaveRegistradaNaNuvem && chaveAnterior.length() == 0;
  soltarEstado();
  if (codigo == 200 && faltavaConfirmar && chaveDoEnvio != DEVICE_TOKEN) {
    registrar(F("A nuvem ja aceita a chave deste aparelho."));
    marcarChaveRegistrada();
  }

  // 401 com o registro dado como concluido: a nuvem nao conhece mais esta chave.
  // Acontece quando a chave e gerada de novo aqui, quando a flash e apagada
  // inteira na gravacao, ou quando um registro ficou pela metade - e, ate agora,
  // o aparelho repetia o 401 para sempre, uma chamada HTTPS desperdicada por
  // ciclo, sem nunca tentar se apresentar de novo. Reabre a tentativa de
  // registro: se a nuvem tiver mesmo outra chave, ela responde 409 e
  // sincronizarChaveNuvem() desiste sozinha, entao isto nao vira laco.
  if (codigo == 401 && registroDadoPorFeito && chaveDoEnvio != DEVICE_TOKEN) {
    registrar(F("A nuvem recusou a chave: vou registrar de novo."));
    travarEstado();
    chaveRegistradaNaNuvem = false;
    soltarEstado();
    pedidoGravarChave = true;
  }
}

// ---- Diario curto na memoria ----
//
// Com o aparelho fechado na caixa nao ha Monitor Serial, e e justamente em campo
// que se precisa saber o que aconteceu. Guarda as ultimas linhas e serve em
// /log, pelo navegador do celular. Fica so na RAM: reiniciou, perdeu - o que
// importa aqui e o passado recente, nao o historico.
void registrar(const String& linha) {
  Serial.println(linha);
  if (trancaDiario == NULL) return;
  xSemaphoreTake(trancaDiario, portMAX_DELAY);
  diario[diarioProx] = String(millis() / 1000) + "s  " + linha;
  diarioProx = (diarioProx + 1) % LOG_LINHAS;
  xSemaphoreGive(trancaDiario);
}

void handleLog() {
  String saida;
  saida.reserve(LOG_LINHAS * 56);
  // Comeca na posicao seguinte a ultima escrita: assim sai da mais antiga para a
  // mais nova, que e como se le um diario. Copia tudo com a tranca na mao e
  // responde depois: a resposta pela rede e lenta e nao pode segurar quem quer
  // registrar.
  if (trancaDiario != NULL) xSemaphoreTake(trancaDiario, portMAX_DELAY);
  for (int i = 0; i < LOG_LINHAS; i++) {
    const String& linha = diario[(diarioProx + i) % LOG_LINHAS];
    if (linha.length() > 0) {
      saida += linha;
      saida += '\n';
    }
  }
  if (trancaDiario != NULL) xSemaphoreGive(trancaDiario);
  if (saida.length() == 0) saida = F("(sem registros ainda)\n");
  server.send(200, "text/plain; charset=utf-8", saida);
}

// A nuvem conhece a chave atual: para de tentar registrar ou trocar.
void marcarChaveRegistrada() {
  travarEstado();
  chaveRegistradaNaNuvem = true;
  chaveAnterior = "";
  soltarEstado();
  // Quem grava e o laco, em gravarPendenciasDeChave(): esta funcao roda na
  // tarefa de rede, no outro nucleo, e o Preferences nao aceita dois donos.
  pedidoGravarChave = true;
}

// Conta a propria chave para a nuvem, para ela deixar de depender da chave
// global. Registro simples enquanto o aparelho nunca teve chave la (TOFU);
// rotacao quando ha uma anterior guardada, porque ai a nuvem tem outra e so
// aceita a troca de quem provar posse da antiga.
//
// Roda de vez em quando, nao uma vez so: a primeira tentativa pode cair com a
// nuvem hibernada ou a internet fora, e nesse caso a chave nova nao pode ficar
// valendo apenas aqui.
void sincronizarChaveNuvem() {
  if (strlen(CLOUD_URL) == 0) return;
  if (WiFi.status() != WL_CONNECTED) return;
  // Fotografa as chaves e solta: daqui para baixo ha HTTPS, que leva segundos,
  // e segurar a tranca durante ele prenderia o /sincronizar do outro nucleo.
  travarEstado();
  const bool jaRegistrada = chaveRegistradaNaNuvem;
  const String anterior = chaveAnterior;
  const String atual = tokenAparelho;
  soltarEstado();
  if (jaRegistrada && anterior.length() == 0) return;
  if (atual.length() == 0) return;
  // Mesma regra do resto: emergencia manda, e o handshake HTTPS trava o loop.
  if (alertaLuz || riscoIncendioAgora()) return;

  const bool rotacionando = anterior.length() > 0;

  JsonDocument doc;
  doc["idHardware"] = idHardware;
  if (rotacionando) {
    doc["chaveAtual"] = anterior;
    doc["chaveNova"] = atual;
  } else {
    doc["chave"] = atual;
  }
  String corpo;
  serializeJson(doc, corpo);

  WiFiClientSecure cliente;
  HTTPClient http;
  prepararConexaoNuvem(cliente, http);
  String url = String(CLOUD_URL)
               + (rotacionando ? "/aparelhos/chave/rotacionar" : "/aparelhos/chave");
  if (!http.begin(cliente, url)) return;
  http.addHeader("Content-Type", "application/json");
  // Autentica com a credencial que a nuvem AINDA conhece: a anterior durante uma
  // rotacao, a atual quando e o primeiro registro.
  http.addHeader("X-Device-Token", rotacionando ? anterior : atual);
  int codigo = http.POST(corpo);
  http.end();

  registrar("Chave -> nuvem HTTP " + String(codigo));

  if (codigo == 200) {
    marcarChaveRegistrada();
    registrar(F("Chave registrada na nuvem."));
    return;
  }

  // 409: a nuvem ja tem chave para este aparelho e nao e esta. Sem a anterior
  // guardada nao ha como provar posse, entao insistir nao resolve - so o modo de
  // configuracao (presenca fisica) desfaz isso. Para de tentar para nao ficar
  // batendo na nuvem a cada ciclo.
  if (codigo == 409) {
    travarEstado();
    chaveRegistradaNaNuvem = true;
    soltarEstado();
    pedidoGravarChave = true;
    registrar(F("A nuvem ja tem outra chave para este aparelho."));
  }
}

// Busca na nuvem um ajuste feito pelo app quando o celular estava longe da
// propriedade. O aparelho nao e alcancavel de fora (fica atras do roteador do
// produtor), entao quem procura e ele. O servidor entrega o comando uma vez; o
// POST /leitura seguinte ja leva a config nova e serve de confirmacao. Se algo
// se perder, o app reenvia pela fila de pendencias que ele ja mantem.
void buscarComandosNuvem() {
  if (strlen(CLOUD_URL) == 0) return;
  if (WiFi.status() != WL_CONNECTED) return;
  // Durante um incendio, nada que venha de longe muda o aparelho: nem silencio,
  // nem trava, nem ajuste. Decisao do produtor (07/12/2026): quem calaria a
  // sirene pela nuvem nao esta vendo o fogo, e quem esta perto precisa ouvi-la.
  // Na rede local (/sincronizar) os comandos continuam valendo, e o botao
  // preto tambem - ai a pessoa esta na propriedade.
  //
  // O motivo antigo era outro - o HTTPS travava o laco de controle por 1-2 s -
  // e deixou de valer quando a nuvem foi para o nucleo 0. A regra ficou pelo
  // motivo novo. Os comandos nao se perdem: ficam na fila da nuvem e chegam na
  // primeira busca depois que o fogo acabar.
  if (alertaLuz || riscoIncendioAgora()) return;

  WiFiClientSecure cliente;
  HTTPClient http;
  prepararConexaoNuvem(cliente, http);
  String url = String(CLOUD_URL) + "/comandos?idHardware=" + idHardware;
  if (!http.begin(cliente, url)) return;
  travarEstado();
  const String chaveDaBusca = tokenAparelho;
  soltarEstado();
  if (chaveDaBusca.length() > 0) {
    http.addHeader("X-Device-Token", chaveDaBusca);
  }

  int codigo = http.GET();
  if (codigo != 200) {
    http.end();
    return;
  }

  JsonDocument resposta;
  DeserializationError erro = deserializeJson(resposta, http.getString());
  http.end();
  if (erro) return;

  JsonObjectConst comando = resposta["comando"].as<JsonObjectConst>();
  if (comando.isNull()) return;  // nada esperando por este aparelho

  JsonDocument descartavel;
  JsonArray aplicadas = descartavel["a"].to<JsonArray>();
  JsonArray ignoradas = descartavel["i"].to<JsonArray>();
  travarEstado();
  aplicarAjustes(comando, aplicadas, ignoradas);
  soltarEstado();
  if (aplicadas.size() == 0) return;

  // Confirma na hora, em vez de esperar o proximo push: e a leitura empurrada
  // que avisa a nuvem que o comando foi obedecido, e ate ela chegar o app fica
  // mostrando "aguardando o aparelho".
  ultimoPushNuvem = millis() - PUSH_INTERVAL_MS;

  Serial.print("Comando da nuvem aplicado. Campos: ");
  Serial.println(aplicadas.size());
}
