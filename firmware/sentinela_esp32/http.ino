// ============================================================
//  HANDLERS HTTP (contrato do app)
// ============================================================
// Estado completo em JSON: leitura, ajustes, alarme e identidade. E a rota que
// a nuvem e o app usam para saber tudo de uma vez.
void handleStatus() {
  JsonDocument doc;

  JsonObject status = doc["status"].to<JsonObject>();
  status["idHardware"] = idHardware;
  status["timestampLeitura"] = nowMs();
  status["temperaturaAtual"] = temperaturaF;
  status["umidadeAtual"] = umidade;
  status["temEnergia"] = true;  // sem sensor de tensao ainda
  status["temInternet"] = (WiFi.status() == WL_CONNECTED);
  status["sinalWifi"] = wifiSinalPercent();
  status["ipLocal"] = WiFi.localIP().toString();  // ver empurrarLeituraNuvem()
  status["alarmeAtivo"] = alarmeAtivoAgora();
  status["segundosAteReativarAlarme"] = segundosAteReativarAlarme();
  status["alertaTemperatura"] = alertaTemperatura;  // ver comentario em empurrarLeituraNuvem()
  status["alertaIncendio"] = (alertaLuz || riscoIncendioAgora());
  status["perigoChama"] = alertaLuz;
  status["riscoIncendio"] = riscoIncendioAgora();
  status["aquecedorLigado"] = ledControleLigado;  // nomes: ver empurrarLeituraNuvem()
  status["ventiladorLigado"] = ventoinhaLigada;
  // O que o icone da ventoinha no app precisa: travada, e quanto falta para
  // soltar sozinha; e a espera depois da chama, que so o botao encerra.
  status["ventoinhaBloqueada"] = ventoinhaBloqueada;
  status["ventoinhaAtiva"] = ventoinhaAtiva;
  status["segundosAteDestravar"] = segundosAteDestravarVentoinha();
  status["segundosAteLiberarAposChama"] =
      alertaLuz ? 0 : segundosAteLiberarAposChama();
  status["modoRecuperacaoVentoinha"] = modoRecuperacaoVentoinha;
  status["pausaRecuperacaoVentoinha"] = pausaRecuperacaoVentoinha;
  status["segundosAteAlternarRecuperacao"] =
      segundosAteAlternarRecuperacao();
  status["umidificadorLigado"] = false;
  status["faseAtual"] = fasePorAlvo(temperaturaAlvoF);
  status["aviso"] = avisoAtual();
  status["corStatus"] = corStatusAtual();
  // Faltava so aqui. `/dados` e o envio para a nuvem sempre mandaram a versao;
  // `/status` nao — e e ele que o app le quando esta LOCAL. O resultado era
  // "Firmware: Desconhecida" justamente na conexao direta com o aparelho, que e
  // onde a pergunta "o que esta gravado nele?" mais aparece.
  status["versaoFirmware"] = VERSAO_FIRMWARE;
  status["tetoAjusteF"] = ALVO_MAXIMO_F;  // 165 padrao, 200 fogo alto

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

  String saida;
  serializeJson(doc, saida);
  server.send(200, "application/json", saida);
}

// Formato enxuto, compativel com o app desde antes de /status existir. No modo
// de configuracao a raiz vira o formulario, mas /dados continua JSON.
void handleSimple() {
  // No ponto de acesso a raiz e o formulario, nao o JSON: quem abre o navegador
  // ali esta configurando o aparelho, nao consultando leitura.
  // So a raiz vira formulario: `/dados` segue devolvendo JSON mesmo aqui, e e
  // por ele que o app descobre o nome local para mostrar ao produtor.
  if (modoConfig && server.uri() == "/") {
    handleConfigPagina();
    return;
  }

  JsonDocument doc;
  doc["temperaturaF"] = temperaturaF;
  doc["umidade"] = umidade;
  doc["temperaturaAlvoF"] = temperaturaAlvoF;
  doc["umidadeAlvo"] = umidadeAlvo;
  doc["margemF"] = margemVigente();
  doc["margemAbaixoF"] = margemVigenteAbaixo();
  doc["alertaTemperatura"] = alertaTemperatura;
  doc["alertaLuz"] = alertaLuz;
  doc["mostrandoUmidade"] = mostrandoUmidade;
  doc["modoAjuste"] = modoAjuste;
  doc["buzzerSilenciado"] = estaSilenciado();
  doc["segundosAteReativarAlarme"] = segundosAteReativarAlarme();
  // A DECISAO do controle de temperatura. O nome vem de quando ela so acendia um
  // LED; esse LED nao existe mais no aparelho, e hoje quem obedece a ela e o
  // rele da ventoinha.
  doc["ledControleLigado"] = ledControleLigado;
  // O estado REAL do rele, que e o que se quer ver em campo. Difere da linha
  // acima com a trava manual, com fogo, acima de 165 F ou durante as esperas.
  doc["ventoinhaLigada"] = ventoinhaLigada;
  doc["ventoinhaBloqueada"] = ventoinhaBloqueada;
  doc["ventoinhaAtiva"] = ventoinhaAtiva;
  doc["segundosAteDestravar"] = segundosAteDestravarVentoinha();
  doc["segundosAteLiberarAposChama"] = segundosAteLiberarAposChama();
  doc["modoRecuperacaoVentoinha"] = modoRecuperacaoVentoinha;
  doc["pausaRecuperacaoVentoinha"] = pausaRecuperacaoVentoinha;
  doc["segundosAteAlternarRecuperacao"] =
      segundosAteAlternarRecuperacao();
  doc["leituraOk"] = leituraOk;
  doc["sensorTemperaturaMudo"] = alertaSensorMudo;
  doc["umidadeOk"] = umidadeOk;
  // Os dois vao no /dados para serem lidos pelo navegador do celular, sem
  // computador: e assim que se investiga em campo, onde nao ha Serial. Tempo
  // ligado menor que o tempo que voce esta ali quer dizer que ele reiniciou.
  doc["motivoReinicio"] = motivoDoReinicio();
  // Memoria livre agora e o pior momento desde que ligou. O arquivo usa String
  // em tudo - diario, respostas, concatenacao a cada evento -, e isso fragmenta
  // o heap ao longo de semanas. Sem estes dois, um reinicio no decimo dia de
  // estufada nao tem como ser atribuido a nada. O minimo e o que importa: ele
  // guarda o fundo do poco mesmo que a medida de agora esteja folgada.
  doc["heapLivre"] = ESP.getFreeHeap();
  doc["heapMinimo"] = ESP.getMinFreeHeap();
  // Folga de pilha da tarefa de rede, em bytes. Os 12 KB dela foram escolhidos
  // por estimativa e nunca medidos; o handshake TLS e o que mais consome.
  // Ja vem em BYTES: no port Xtensa o StackType_t e uint8_t, diferente do
  // FreeRTOS de manual, onde a conta sai em palavras e se multiplica por 4.
  // Multiplicar aqui reportaria quatro vezes mais folga do que existe.
  doc["pilhaNuvemLivre"] =
      tarefaNuvemHandle != NULL
          ? (uint32_t)uxTaskGetStackHighWaterMark(tarefaNuvemHandle)
          : 0;
  doc["ligadoHaSegundos"] = millis() / 1000;
  // O que a rede andou fazendo enquanto ninguem olhava. Numero alto aqui com
  // "ligado na energia" no motivo quer dizer que o aparelho NAO reiniciou: foi
  // o radio que travou e voltou sozinho, e isso e outra investigacao.
  doc["remontagensDoRadio"] = remontagensDoRadio;
  doc["segundosSemRede"] =
      wifiCaiuEmMs == 0 ? 0 : (millis() - wifiCaiuEmMs) / 1000;
  doc["ip"] = WiFi.localIP().toString();
  doc["nomeLocal"] = nomeLocal + ".local";
  doc["tokenConfigurado"] = (tokenAparelho.length() > 0);
  doc["versaoFirmware"] = VERSAO_FIRMWARE;
  doc["tetoAjusteF"] = ALVO_MAXIMO_F;  // 165 padrao, 200 fogo alto

  String saida;
  serializeJson(doc, saida);
  server.send(200, "application/json", saida);
}

// Aplica ajustes com Last-Write-Wins por campo. Vale tanto para o comando que
// chega direto do app na rede local (POST /sincronizar) quanto para o que o
// aparelho busca na nuvem: e a mesma regra, entao e o mesmo caminho.
void aplicarAjustes(JsonObjectConst entrada, JsonArray aplicadas,
                    JsonArray ignoradas) {
  // Temperatura (LWW por tempTimestamp).
  if (!entrada["temperaturaMeta"].isNull()) {
    long long ts = entrada["tempTimestamp"].as<long long>();
    if (ts > tempTimestamp) {
      definirTemperaturaAlvo((int)round(entrada["temperaturaMeta"].as<float>()));
      tempTimestamp = ts;
      configSuja = true;
      configRevisao++;
      aplicadas.add("temperaturaMeta");
    } else {
      ignoradas.add("temperaturaMeta");
    }
  }

  // Umidade (LWW por umidTimestamp). Registrada, nao atuada fisicamente.
  if (!entrada["umidadeMeta"].isNull()) {
    long long ts = entrada["umidTimestamp"].as<long long>();
    if (ts > umidTimestamp) {
      definirUmidadeAlvo((int)round(entrada["umidadeMeta"].as<float>()));
      umidTimestamp = ts;
      configSuja = true;
      configRevisao++;
      aplicadas.add("umidadeMeta");
    } else {
      ignoradas.add("umidadeMeta");
    }
  }

  // Silenciar (aceita modoSilencioso ou o formato antigo {"comando":"silenciar"}).
  bool temModo = !entrada["modoSilencioso"].isNull();
  bool ehComandoSilenciar =
      entrada["comando"].is<const char*>() &&
      String((const char*)entrada["comando"]) == "silenciar";
  if (temModo || ehComandoSilenciar) {
    long long ts = entrada["modoSilenciosoTimestamp"].isNull()
                       ? nowMs()
                       : entrada["modoSilenciosoTimestamp"].as<long long>();
    if (ts > modoSilenciosoTimestamp) {
      bool silenciar = temModo ? entrada["modoSilencioso"].as<bool>() : true;
      if (silenciar) {
        silenciarPorPrazo();
      } else {
        reativarAlarme();
      }
      modoSilenciosoTimestamp = ts;
      aplicadas.add("modoSilencioso");
    } else {
      ignoradas.add("modoSilencioso");
    }
  }

  // Liga/desliga o buzzer do alarme de temperatura (LWW por buzzerTimestamp).
  // Fogo nao passa por aqui - continua tocando sempre (ver atualizarSaidas).
  if (!entrada["buzzerAtivo"].isNull()) {
    long long ts = entrada["buzzerTimestamp"].isNull()
                       ? nowMs()
                       : entrada["buzzerTimestamp"].as<long long>();
    if (ts > buzzerTimestamp) {
      buzzerTemperaturaAtivo = entrada["buzzerAtivo"].as<bool>();
      buzzerTimestamp = ts;
      configSuja = true;
      configRevisao++;
      aplicadas.add("buzzerAtivo");
    } else {
      ignoradas.add("buzzerAtivo");
    }
  }

  // Trava da ventoinha pelo app (LWW por ventoinhaBloqueadaTimestamp). Mesmo
  // efeito do botao preto, com uma diferenca de proposito: daqui nao se
  // encerra a espera depois da chama. Isso pede alguem olhando a fornalha, e o
  // app pode estar longe dela. Destravar devolve ao termostato, como no botao.
  // Quem chama ja segura trancaEstado.
  if (!entrada["ventoinhaBloqueada"].isNull()) {
    long long ts = entrada["ventoinhaBloqueadaTimestamp"].isNull()
                       ? nowMs()
                       : entrada["ventoinhaBloqueadaTimestamp"].as<long long>();
    if (ts > ventoinhaBloqueadaTimestamp) {
      bool travar = entrada["ventoinhaBloqueada"].as<bool>();
      // Pedido de travar que ficou preso na nuvem mais que a propria trava
      // duraria (aparelho sem internet, por exemplo) nao trava mais nada: ela
      // ja teria soltado sozinha, e parar a ventoinha agora pegaria todo mundo
      // de surpresa. O carimbo anda mesmo assim, para a nuvem dar o pedido por
      // entregue. So com relogio de verdade - sem ele nao ha como comparar.
      if (travar && logica::pedidoDeTravaVelho(
                        nowMs(), ts,
                        (long long)TEMPO_MAXIMO_TRAVA_VENTOINHA_MS)) {
        registrar(F("Pedido de travar a ventoinha chegou velho demais: ignorado"));
        ventoinhaBloqueadaTimestamp = ts;
        ignoradas.add("ventoinhaBloqueada");
        return;
      }
      if (travar != ventoinhaBloqueada) {
        ventoinhaBloqueada = travar;
        ventoinhaBloqueadaDesdeMs = travar ? millis() : 0;
        registrar(travar ? F("Ventoinha travada pelo app")
                         : F("Ventoinha destravada pelo app: o ajuste manda"));
        forcarReescritaVisor();
      } else if (travar) {
        // Travar o que ja esta travado recomeca os 5 min, como no botao.
        ventoinhaBloqueadaDesdeMs = millis();
      }
      ventoinhaBloqueadaTimestamp = ts;
      aplicadas.add("ventoinhaBloqueada");
    } else {
      ignoradas.add("ventoinhaBloqueada");
    }
  }

  if (!entrada["ventoinhaAtiva"].isNull()) {
    long long ts = entrada["ventoinhaAtivaTimestamp"].isNull()
                       ? nowMs()
                       : entrada["ventoinhaAtivaTimestamp"].as<long long>();
    if (ts > ventoinhaAtivaTimestamp) {
      ventoinhaAtiva = entrada["ventoinhaAtiva"].as<bool>();
      ventoinhaAtivaTimestamp = ts;
      configSuja = true;
      configRevisao++;
      aplicadas.add("ventoinhaAtiva");
      registrar(ventoinhaAtiva ? F("Ventoinha habilitada pelo app")
                               : F("Ventoinha desligada pelo app"));
      forcarReescritaVisor();
    } else {
      ignoradas.add("ventoinhaAtiva");
    }
  }

  // Histerese e recuperacao escolhidas no app. Vao juntas, com um carimbo so,
  // para o "mais novo vence" decidir as tres de uma vez. Campo que faltar fica
  // como esta; valor fora da regra (passos de 0,5, liga 0,5..5, desliga 0..5)
  // recusa o pacote inteiro em vez de aplicar metade.
  JsonObjectConst ventCfg = entrada["ventoinhaConfig"];
  if (!ventCfg.isNull()) {
    long long ts = entrada["ventoinhaConfigTimestamp"].isNull()
                       ? nowMs()
                       : entrada["ventoinhaConfigTimestamp"].as<long long>();
    float liga = logica::arredondarMeioGrau(
        ventCfg["ligaAbaixo"] | ventoinhaLigaAbaixoF);
    float desliga = logica::arredondarMeioGrau(
        ventCfg["desligaAcima"] | ventoinhaDesligaAcimaF);
    bool recuperacao = ventCfg["recuperacao"] | recuperacaoAtiva;
    if (ts > ventoinhaConfigTimestamp &&
        logica::histereseValida(liga, desliga)) {
      ventoinhaLigaAbaixoF = liga;
      ventoinhaDesligaAcimaF = desliga;
      recuperacaoAtiva = recuperacao;
      ventoinhaConfigTimestamp = ts;
      configSuja = true;
      configRevisao++;
      aplicadas.add("ventoinhaConfig");
      registrar(F("Ventoinha: liga/desliga ou recuperacao mudados pelo app"));
    } else {
      ignoradas.add("ventoinhaConfig");
    }
  }
}

// O que o app precisa para mostrar e restaurar a configuracao da ventoinha. O
// padrao vai junto porque muda de versao para versao do firmware, e o botao
// "Padrao" do app nao tem como saber sozinho.
void escreverConfigVentoinha(JsonObject config) {
  JsonObject atual = config["ventoinhaConfig"].to<JsonObject>();
  atual["ligaAbaixo"] = ventoinhaLigaAbaixoF;
  atual["desligaAcima"] = ventoinhaDesligaAcimaF;
  atual["recuperacao"] = recuperacaoAtiva;
  config["ventoinhaConfigTimestamp"] = ventoinhaConfigTimestamp;
  JsonObject padrao = config["ventoinhaConfigPadrao"].to<JsonObject>();
  padrao["ligaAbaixo"] = VENTOINHA_LIGA_ABAIXO_PADRAO_F;
  padrao["desligaAcima"] = VENTOINHA_DESLIGA_ACIMA_PADRAO_F;
  padrao["recuperacao"] = true;
}

void handleSincronizar() {
  if (!tokenValido()) {
    server.send(401, "application/json",
                "{\"sucesso\":false,\"erro\":\"Nao autorizado\"}");
    return;
  }

  if (!server.hasArg("plain")) {
    server.send(400, "application/json",
                "{\"sucesso\":false,\"erro\":\"Payload invalido\"}");
    return;
  }

  JsonDocument entrada;
  DeserializationError erro = deserializeJson(entrada, server.arg("plain"));
  if (erro) {
    server.send(400, "application/json",
                "{\"sucesso\":false,\"erro\":\"JSON invalido\"}");
    return;
  }

  JsonDocument resp;
  JsonArray aplicadas = resp["alteracoesAplicadas"].to<JsonArray>();
  JsonArray ignoradas = resp["alteracoesIgnoradas"].to<JsonArray>();

  travarEstado();
  aplicarAjustes(entrada.as<JsonObjectConst>(), aplicadas, ignoradas);
  soltarEstado();

  resp["sucesso"] = true;
  JsonObject cfg = resp["configAtualizada"].to<JsonObject>();
  cfg["idHardware"] = idHardware;
  cfg["temperaturaMeta"] = temperaturaAlvoF;
  cfg["tempTimestamp"] = tempTimestamp;
  cfg["umidadeMeta"] = umidadeAlvo;
  cfg["umidTimestamp"] = umidTimestamp;
  cfg["modoSilencioso"] = estaSilenciado();
  cfg["modoSilenciosoTimestamp"] = modoSilenciosoTimestamp;
  cfg["buzzerAtivo"] = buzzerTemperaturaAtivo;
  cfg["buzzerTimestamp"] = buzzerTimestamp;
  cfg["ventoinhaBloqueada"] = ventoinhaBloqueada;
  cfg["ventoinhaBloqueadaTimestamp"] = ventoinhaBloqueadaTimestamp;
  cfg["ventoinhaAtiva"] = ventoinhaAtiva;
  cfg["ventoinhaAtivaTimestamp"] = ventoinhaAtivaTimestamp;
  escreverConfigVentoinha(cfg);

  String saida;
  serializeJson(resp, saida);
  server.send(200, "application/json", saida);
}
