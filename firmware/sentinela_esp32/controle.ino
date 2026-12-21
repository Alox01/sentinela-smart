// ============================================================
//  CONTROLE LOCAL (preservado do firmware original)
// ============================================================
bool botaoFoiPressionado(int pino, bool &ultimoEstado, bool &estadoEstavel,
                         unsigned long &ultimoDebounce) {
  bool leituraAtual = digitalRead(pino);
  bool pressionado = false;

  if (leituraAtual != ultimoEstado) {
    ultimoDebounce = millis();
  }

  if ((millis() - ultimoDebounce) > debounceDelay) {
    if (leituraAtual != estadoEstavel) {
      estadoEstavel = leituraAtual;
      if (estadoEstavel == LOW) {
        pressionado = true;
      }
    }
  }

  ultimoEstado = leituraAtual;
  return pressionado;
}

// Verdadeiro a cada INTERVALO_REPETICAO_MS enquanto o botao segue apertado. O
// primeiro passo nao sai daqui - ele ja saiu do toque, em botaoFoiPressionado -
// entao a primeira repeticao vem 200 ms depois, e nao instantanea.
bool botaoRepetindo(int pino, unsigned long &ultimaRepeticao) {
  if (digitalRead(pino) != LOW) {
    ultimaRepeticao = 0;
    return false;
  }
  if (ultimaRepeticao == 0) {
    ultimaRepeticao = millis();
    return false;
  }
  if (millis() - ultimaRepeticao < INTERVALO_REPETICAO_MS) return false;

  ultimaRepeticao = millis();
  return true;
}

// Segurar SO o botao do buzzer por 3 s liga/desliga a sirene de temperatura
// deste aparelho. Exige os outros dois soltos: verde e vermelho juntos sao a
// combinacao do modo de configuracao.
//
// O aperto CURTO ja disparou no instante em que o botao desceu (silencia por 10
// min, e so quando ha alarme tocando). Nao ha conflito: os dois apontam para o
// mesmo lado - calar. Segurar leva mais longe, tornando o silencio permanente.
void verificarSegurarBuzzer() {
  bool soBuzzerPressionado = digitalRead(BOTAO_BUZZER) == LOW &&
                             digitalRead(BOTAO_VERDE) == HIGH &&
                             digitalRead(BOTAO_VERMELHO) == HIGH;

  if (!soBuzzerPressionado) {
    buzzerSeguradoDesdeMs = 0;
    buzzerAlternadoNesteAperto = false;
    return;
  }

  // Uma alternancia por aperto: sem isto, continuar segurando ficaria ligando e
  // desligando a cada passagem do loop.
  if (buzzerAlternadoNesteAperto) return;

  if (buzzerSeguradoDesdeMs == 0) {
    buzzerSeguradoDesdeMs = millis();
    return;
  }
  if (millis() - buzzerSeguradoDesdeMs < TEMPO_SEGURAR_BUZZER_MS) return;

  buzzerAlternadoNesteAperto = true;
  travarEstado();
  buzzerTemperaturaAtivo = !buzzerTemperaturaAtivo;
  // Participa do LWW como qualquer ajuste: um toque fisico e mais recente que
  // um comando remoto antigo, e o app reflete a mudanca na proxima leitura.
  buzzerTimestamp = nowMs();
  configSuja = true;
  configRevisao++;
  const bool buzzerLigado = buzzerTemperaturaAtivo;
  soltarEstado();

  // Religar deve religar de verdade: se havia um silencio de 10 min correndo,
  // ele perderia o sentido logo apos o produtor pedir a sirene de volta.
  if (buzzerLigado) reativarAlarme();

  confirmarAlternanciaBuzzer(buzzerLigado);
  Serial.print("Sirene de temperatura ");
  Serial.println(buzzerLigado ? "LIGADA (botao)" : "DESLIGADA (botao)");
}

// Confirmacao fisica, sem depender do visor: dois apitos curtos quando liga, um
// longo quando desliga. Como a confirmacao do modo de configuracao, ignora o
// interruptor de proposito - inclusive ao DESLIGAR, porque o apito e o aviso de
// que o pedido foi entendido. Sem ele, desligar seria indistinguivel de o
// aparelho nao ter percebido o toque.
void confirmarAlternanciaBuzzer(bool ligou) {
  if (ligou) {
    for (int i = 0; i < 2; i++) {
      digitalWrite(LED_ALERTA, HIGH);
      digitalWrite(BUZZER, HIGH);
      delay(120);
      digitalWrite(BUZZER, LOW);
      digitalWrite(LED_ALERTA, LOW);
      delay(120);
    }
  } else {
    digitalWrite(LED_ALERTA, HIGH);
    digitalWrite(BUZZER, HIGH);
    delay(500);
    digitalWrite(BUZZER, LOW);
    digitalWrite(LED_ALERTA, LOW);
  }
}

// Le os tres botoes a cada volta do loop: ajuste de alvo, silencio e as
// combinacoes. Toda interacao fisica do produtor passa por aqui.
void verificarBotoes() {
  // Enquanto a combinacao esta sendo contada (ou ja no modo de configuracao),
  // nenhum botao age sozinho: senao verde e vermelho ficariam mexendo no alvo
  // no caminho para a configuracao.
  if (modoConfig || comboConfigDesdeMs != 0) return;

  verificarSegurarBuzzer();

  if (botaoFoiPressionado(BOTAO_BUZZER, ultimoBuzzer, estavelBuzzer, debounceBuzzer)) {
    // Vale para qualquer alarme, inclusive fogo: quem aperta ja esta ciente.
    if (alertaTemperatura || alertaLuz || alertaSensorMudo) {
      // Mesmo comportamento do botao do app: silencia por 10 min. Apertar de
      // novo reinicia o prazo em vez de religar a sirene na hora.
      travarEstado();
      silenciarPorPrazo();
      // Registra o momento para o LWW: um silenciamento fisico e mais recente
      // que ajustes remotos antigos.
      modoSilenciosoTimestamp = nowMs();
      soltarEstado();
      Serial.println("Buzzer silenciado por 10 min");
    }

    if (!alertaLuz && segundosAteLiberarAposChama() > 0) {
      // Na espera depois da chama, o toque a encerra em vez de alternar a
      // trava: o produtor esta pedindo a ventoinha de volta. Solta a trava
      // junto, se estiver posta - senao o toque nao devolveria nada.
      chamaLiberadaEmMs = 0;
      gravarEsperaChama(false);
      travarEstado();
      ventoinhaBloqueada = false;
      ventoinhaBloqueadaDesdeMs = 0;
      ventoinhaBloqueadaTimestamp = nowMs();
      soltarEstado();
      registrar(F("Espera apos a chama encerrada no botao: o ajuste manda"));
    } else {
      // O mesmo toque trava e destrava a ventoinha. Travada, ela fica parada
      // aconteca o que acontecer com a temperatura; destravada, o ajuste volta
      // a mandar - e pode religa-la na hora, se a estufa estiver fria.
      travarEstado();
      ventoinhaBloqueada = !ventoinhaBloqueada;
      // Travando, comeca a contar o prazo; destravando na mao, ele some.
      // Travar de novo reinicia os 5 min, em vez de somar ao que ja passou.
      ventoinhaBloqueadaDesdeMs = ventoinhaBloqueada ? millis() : 0;
      ventoinhaBloqueadaTimestamp = nowMs();
      soltarEstado();
      registrar(ventoinhaBloqueada ? F("Ventoinha travada desligada no botao")
                                   : F("Ventoinha destravada: o ajuste manda"));
    }
    forcarReescritaVisor();
  }

  if (botaoFoiPressionado(BOTAO_VERMELHO, ultimoVermelho, estavelVermelho, debounceVermelho)) {
    if (!modoAjuste) {
      entrarModoAjuste();
    } else {
      ajustarAlvo(+1);
    }
  }

  if (botaoFoiPressionado(BOTAO_VERDE, ultimoVerde, estavelVerde, debounceVerde)) {
    if (modoAjuste) {
      ajustarAlvo(-1);
    } else {
      mostrandoUmidade = !mostrandoUmidade;
      if (mostrandoUmidade) {
        tempoInicioUmidade = millis();
        Serial.println("Mostrando umidade");
      } else {
        Serial.println("Mostrando temperatura");
      }
    }
  }

  // Segurar anda sozinho. So dentro do ajuste: fora dele o verde alterna o
  // visor e o vermelho abre o ajuste, e repetir isso seria piscar sem sentido.
  if (modoAjuste) {
    if (botaoRepetindo(BOTAO_VERMELHO, ultimaRepeticaoVermelho)) ajustarAlvo(+1);
    if (botaoRepetindo(BOTAO_VERDE, ultimaRepeticaoVerde)) ajustarAlvo(-1);
  } else {
    ultimaRepeticaoVermelho = 0;
    ultimaRepeticaoVerde = 0;
  }
}

// Abre a janela em que os botoes mexem no ajuste em vez de comandarem o
// alarme. Fecha sozinha por inatividade, em verificarTempos().
void entrarModoAjuste() {
  modoAjuste = true;
  ultimoTempoAjuste = millis();
  // Comeca APAGADO e acende logo depois. Comecar aceso deixava o primeiro
  // lampejo inteiro (400 ms) igual ao que ja estava no visor - o ajuste costuma
  // estar a um ou dois graus da leitura - e o toque parecia nao ter pegado. O
  // apagao curto responde na hora; dai em diante o ritmo e o de sempre.
  displayAjusteLigado = false;
  ultimoPiscaAjuste = millis() - (intervaloPiscaAjuste - APAGADO_AO_ENTRAR_AJUSTE_MS);
  Serial.println("Modo ajuste ativado");
}

// Fecha a janela de ajuste e devolve os botoes ao uso normal.
void sairModoAjuste() {
  modoAjuste = false;
  mostrandoUmidade = false;
  // Pelo cache do visor, nunca display.clear() direto: limpar por fora deixava
  // o cache achando que o numero antigo seguia na tela.
  limparVisor();
  Serial.println("Modo ajuste encerrado");
}

// Vence os prazos que correm sozinhos: a janela de ajuste e a de acomodacao
// depois de mudar o alvo.
void verificarTempos() {
  if (!modoAjuste && mostrandoUmidade) {
    if (millis() - tempoInicioUmidade >= tempoMostrarUmidade) {
      mostrandoUmidade = false;
      Serial.println("Voltando para temperatura");
    }
  }
  if (modoAjuste) {
    if (millis() - ultimoTempoAjuste >= tempoSairAjuste) {
      sairModoAjuste();
    }
  }
}

// Le o sensor de chama. E a deteccao de incendio mais rapida que o aparelho
// tem - antes de a temperatura sequer subir.
void verificarSensorLuz() {
  int leituraLuz = digitalRead(SENSOR_LUZ);
  bool detectou = SENSOR_LUZ_ATIVO_LOW ? (leituraLuz == LOW) : (leituraLuz == HIGH);

  // Anuncia a TRANSICAO, nao o estado. O alarme de chama toca continuo e e o
  // som mais grave que o aparelho faz, mas ele nao deixava rastro nenhum no
  // Serial - entao um disparo intermitente ficava sem como ser investigado.
  // Uma linha por mudanca basta: a duvida em campo e sempre "ele disparou
  // sozinho?", e isso responde com hora.
  if (detectou != alertaLuz) {
    Serial.print("Sensor de chama: ");
    Serial.println(detectou ? "DETECTADA" : "liberado");
    if (detectou) {
      // A espera so comeca quando o sensor liberar de novo.
      chamaLiberadaEmMs = 0;
      gravarEsperaChama(true);
    } else {
      chamaLiberadaEmMs = millis();
      if (chamaLiberadaEmMs == 0) chamaLiberadaEmMs = 1;  // 0 e "sem espera"
      registrar(F("Chama liberada: ventoinha espera 5 min para religar"));
    }
  }

  alertaLuz = detectou;
}

// Le os dois sensores, cada um com o seu proprio destino de falha. Leitura
// invalida e descartada em vez de virar zero: um zero falso apagaria um alarme
// verdadeiro.
void lerSensores() {
  // So PEDE a conversao do DS18B20 e segue. Ela leva ~190 ms a 10 bits, e
  // esperar aqui era tempo em que o laco nao lia botao, nao mexia no rele e nao
  // atualizava o visor - a cada 2,5 s. Quem recolhe o valor e
  // colherTemperaturaSePronta(), chamada a cada volta do laco.
  sensorTemp.requestTemperatures();
  conversaoPedidaEmMs = millis();
  conversaoPendente = true;

  float leituraUmidade = dht.readHumidity();

  if (isnan(leituraUmidade)) {
    umidadeOk = false;
    umidadeFalhou = true;
    Serial.println("Erro ao ler umidade do DHT22");
  } else {
    umidadeOk = true;
    umidadeFalhou = false;
    umidade = (int)round(leituraUmidade);
    Serial.print("Umidade: ");
    Serial.print(umidade);
    Serial.println(" %");
  }
}

// Recolhe a temperatura quando a conversao pedida em lerSensores() ja terminou.
// Separada de proposito: e chamada a cada volta do laco e sai na hora enquanto
// nao ha nada pronto, entao o custo de olhar e quase nada.
void colherTemperaturaSePronta() {
  if (!conversaoPendente) return;
  if (millis() - conversaoPedidaEmMs < ESPERA_CONVERSAO_MS) return;
  conversaoPendente = false;

  float leituraTemperaturaF = sensorTemp.getTempFByIndex(0);

  // Faixa, nao igualdade. A biblioteca devolve DEVICE_DISCONNECTED_F (-196,6)
  // quando nao ha sensor, mas comparar float com == falha por precisao - e o
  // erro escapou por ali uma vez, virando "-197 F" no app e disparando alarme
  // de temperatura baixa. O DS18B20 nao mede abaixo de -67 F, entao qualquer
  // coisa abaixo de -100 e defeito, nunca leitura.
  if (leituraTemperaturaF < -100.0) {
    leituraOk = false;
    alertaTemperatura = false;
    // Sem temperatura nao ha o que controlar. Deixar ligado aqui manteria o
    // rele fechado com o aparelho cego - o contrario do que se decidiu para a
    // ventoinha, que fica parada quando algo falha.
    ledControleLigado = false;
    registrar(F("Erro ao ler DS18B20"));
    if (falhaTempDesdeMs == 0) {
      falhaTempDesdeMs = millis();
      if (falhaTempDesdeMs == 0) falhaTempDesdeMs = 1;  // 0 e "sem falha"
    }
    if (!alertaSensorMudo &&
        millis() - falhaTempDesdeMs >= TEMPO_SENSOR_MUDO_PARA_ALARME_MS) {
      alertaSensorMudo = true;
      registrar(F("Sensor de temperatura mudo ha 5 min: alarme"));
    }
    return;
  }

  // 185 F do nada e o sensor que acabou de reiniciar, nao a estufa. A leitura
  // e ignorada - nem boa nem falha - e a proxima decide.
  if (logica::descartarComoReinicioDoSensor(leituraTemperaturaF,
                                            temperaturaJaLida, temperaturaF,
                                            ultimaLeituraDescartada)) {
    ultimaLeituraDescartada = true;
    registrar(F("DS18B20 leu 185 F do nada (reinicio do sensor): descartado"));
    // Reiniciado, ele voltou para a resolucao de fabrica (12 bits, 750 ms de
    // conversao), mais lenta que a espera de 220 ms daqui.
    sensorTemp.setResolution(10);
    return;
  }
  ultimaLeituraDescartada = false;

  falhaTempDesdeMs = 0;
  if (alertaSensorMudo) {
    alertaSensorMudo = false;
    registrar(F("Sensor de temperatura voltou a responder"));
  }
  leituraOk = true;
  temperaturaJaLida = true;
  temperaturaF = (int)round(leituraTemperaturaF);
  temperaturaFDecimal = leituraTemperaturaF;
  atualizarEstadoTemperatura();
  Serial.print("Temperatura: ");
  Serial.print(temperaturaF);
  Serial.print(" F (");
  Serial.print(temperaturaFDecimal, 2);
  Serial.println(")");
}

// Decide se a temperatura esta fora da faixa, respeitando a margem vigente.
// Separa a CONDICAO (alertaTemperatura) de a sirene estar tocando.
void atualizarEstadoTemperatura() {
  if (!leituraOk) {
    alertaTemperatura = false;
    ledControleLigado = false;
    return;
  }

  alertaTemperatura = logica::temperaturaForaDaFaixa(
      temperaturaF, temperaturaAlvoF, margemVigente(), margemVigenteAbaixo());

  // Histerese da ventoinha, em decimal: liga com ventoinhaLigaAbaixoF abaixo
  // do ajuste e desliga ao passar ventoinhaDesligaAcimaF acima dele. Os dois
  // vem do app (padrao 0,5 e 0,5). A faixa morta entre eles e quem evita o
  // liga-desliga seguido; a espera de 5 s entre partidas
  // (ESPERA_ENTRE_PARTIDAS_MS) so corta a batida de dois toques no botao.
  ledControleLigado = logica::termostatoDecimal(ledControleLigado,
                                                temperaturaFDecimal,
                                                temperaturaAlvoF,
                                                ventoinhaLigaAbaixoF,
                                                ventoinhaDesligaAcimaF);
}

// Quanto falta para a trava do botao se soltar sozinha, em segundos. Zero
// quando ela nao esta posta ou quando o prazo ja venceu.
unsigned long segundosAteDestravarVentoinha() {
  if (!ventoinhaBloqueada || ventoinhaBloqueadaDesdeMs == 0) return 0;
  return logica::segundosRestantes(millis(), ventoinhaBloqueadaDesdeMs,
                                   TEMPO_MAXIMO_TRAVA_VENTOINHA_MS);
}

// Quanto falta para acabar a espera depois da chama, em segundos. Zero quando
// nao ha espera em curso.
unsigned long segundosAteLiberarAposChama() {
  if (chamaLiberadaEmMs == 0) return 0;
  return logica::segundosRestantes(millis(), chamaLiberadaEmMs,
                                   ESPERA_APOS_CHAMA_MS);
}

unsigned long segundosAteAlternarRecuperacao() {
  if (!modoRecuperacaoVentoinha || faseRecuperacaoDesdeMs == 0) return 0;
  return logica::segundosRestantes(
      millis(), faseRecuperacaoDesdeMs,
      pausaRecuperacaoVentoinha ? RECUPERACAO_PAUSA_MS
                                : RECUPERACAO_LIGADA_MS);
}

// Leva ao rele a mesma decisao que acende o LED de controle: quem manda e
// `ledControleLigado`, calculado em atualizarEstadoTemperatura() com a
// histerese escolhida no app (padrao 0,5 abaixo e 0,5 acima) e ja zerado quando
// o DS18B20 falha. Aqui entram as regras que vem depois do termostato: a trava
// do botao, a ventoinha desligada pelo app, a recuperacao, os cortes de
// seguranca (fogo, teto de 165 F ou 200 F na de fogo alto),
// as esperas para ligar (5 s entre partidas, 5 min depois da chama) e a pressa
// para desligar.
void aplicarVentoinha() {
  // Vence o prazo, cai a trava. Fica aqui, antes de tudo, para que a decisao
  // da ventoinha ja comece a enxergar o estado novo - e nao um laco atrasada.
  if (ventoinhaBloqueada && ventoinhaBloqueadaDesdeMs != 0 &&
      logica::prazoVencido(millis(), ventoinhaBloqueadaDesdeMs,
                           TEMPO_MAXIMO_TRAVA_VENTOINHA_MS)) {
    ventoinhaBloqueada = false;
    ventoinhaBloqueadaDesdeMs = 0;
    registrar(F("Ventoinha destravada sozinha: venceu o prazo de 5 min"));
    // Os dois pontos param de piscar neste instante; reescreve em vez de
    // esperar o refresh do segundo seguinte.
    forcarReescritaVisor();
  }

  // A ventoinha sopra ar DENTRO da fornalha para o fogo pegar mais forte. O
  // sensor de chama fica FORA do forno, na cabine: fogo dentro do forno e o
  // normal, e o sensor acusar quer dizer que o fogo saiu de onde devia estar -
  // empurrado pela propria ventoinha. Parar tira a forca que espalha a chama. O
  // limite de temperatura de incendio entra pelo mesmo motivo.
  bool fogo = (alertaLuz || riscoIncendioAgora());
  // Espera depois da chama. Vence o prazo, some a marca - mesmo idioma da trava.
  if (chamaLiberadaEmMs != 0 &&
      logica::prazoVencido(millis(), chamaLiberadaEmMs, ESPERA_APOS_CHAMA_MS)) {
    chamaLiberadaEmMs = 0;
    gravarEsperaChama(false);
    registrar(F("Fim da espera apos a chama: o ajuste volta a mandar"));
    forcarReescritaVisor();  // os dois pontos param de piscar agora
  }
  bool esperandoAposChama = chamaLiberadaEmMs != 0;
  // Quente demais para soprar ar no fogo. Checado aqui, na saida, e nao junto
  // com o resto da decisao: e a ultima palavra antes do pino, e nao depende de
  // nenhuma outra variavel estar correta.
  bool quenteDemais = leituraOk && temperaturaF > TEMPERATURA_LIMITE_VENTOINHA_F;

  // A entrada e a saida usam limites diferentes: depois de entrar muito fria,
  // a recuperacao permanece ate quase o ajuste. Sem esta memoria ela sairia ao
  // ganhar apenas 1 F (de -20 para -19), derrotando o objetivo do ciclo.
  bool recuperacaoAntes = modoRecuperacaoVentoinha;
  if (!recuperacaoAtiva) {
    // Desligada pelo app: sai na hora, mesmo no meio de um ciclo.
    modoRecuperacaoVentoinha = false;
  } else if (leituraOk) {
    modoRecuperacaoVentoinha = logica::modoRecuperacao(
        modoRecuperacaoVentoinha, temperaturaF, temperaturaAlvoF,
        RECUPERACAO_ENTRA_ABAIXO_F, RECUPERACAO_SAI_ABAIXO_F);
  }
  if (!recuperacaoAntes && modoRecuperacaoVentoinha) {
    pausaRecuperacaoVentoinha = false;
    faseRecuperacaoDesdeMs = ventoinhaLigada ? millis() : 0;
    registrar(F("Recuperacao termica iniciada: ciclo 5 min ligada / 2 min parada"));
  } else if (recuperacaoAntes && !modoRecuperacaoVentoinha) {
    pausaRecuperacaoVentoinha = false;
    faseRecuperacaoDesdeMs = 0;
    registrar(F("Recuperacao termica concluida: controle normal"));
  }

  // Quem manda e o ajuste. O botao so pode PARAR; para fazer girar, destrava e
  // deixa o termostato decidir.
  bool permitidoPelasProtecoes = logica::ventoinhaDesejada(
      ledControleLigado, ventoinhaBloqueada || !ventoinhaAtiva, fogo,
      quenteDemais, esperandoAposChama);

  if (modoRecuperacaoVentoinha) {
    if (pausaRecuperacaoVentoinha && faseRecuperacaoDesdeMs != 0 &&
        logica::prazoVencido(millis(), faseRecuperacaoDesdeMs,
                             RECUPERACAO_PAUSA_MS)) {
      pausaRecuperacaoVentoinha = false;
      faseRecuperacaoDesdeMs = 0;
      registrar(F("Recuperacao termica: fim da pausa de 2 min"));
    } else if (!pausaRecuperacaoVentoinha && ventoinhaLigada &&
               faseRecuperacaoDesdeMs != 0 &&
               logica::prazoVencido(millis(), faseRecuperacaoDesdeMs,
                                    RECUPERACAO_LIGADA_MS)) {
      pausaRecuperacaoVentoinha = true;
      faseRecuperacaoDesdeMs = millis();
      registrar(F("Recuperacao termica: pausa de 2 min"));
    }

    // Tempo segurado por chama, trava ou falha nao conta como tempo soprando.
    // Quando a protecao liberar, comeca um bloco cheio de 5 minutos.
    if (!pausaRecuperacaoVentoinha && !permitidoPelasProtecoes) {
      faseRecuperacaoDesdeMs = 0;
    }
  }

  bool desejado = permitidoPelasProtecoes &&
                  !(modoRecuperacaoVentoinha && pausaRecuperacaoVentoinha);
  if (desejado == ventoinhaLigada) return;

  // LIGAR espera o prazo entre partidas; DESLIGAR nunca espera. A assimetria e
  // deliberada: parar e o lado da seguranca - fogo, temperatura acima do teto,
  // sensor mudo - e nenhum desses pode ficar na fila. Comparacao a prova de
  // rollover do millis(), como no resto do arquivo.
  if (desejado && ultimaTrocaVentoinhaMs != 0 &&
      !logica::instanteChegou(millis(),
                              ultimaTrocaVentoinhaMs + ESPERA_ENTRE_PARTIDAS_MS)) {
    // Sem marcar nada: a proxima volta do laco tenta de novo, e a ventoinha
    // parte sozinha assim que o prazo vencer.
    return;
  }

  // A histerese de atualizarEstadoTemperatura() e quem segura o liga-desliga no
  // uso normal; o prazo acima so impede a batida rapida. O carimbo diz no
  // /dados ha quanto tempo a ventoinha esta no estado em que esta.
  ventoinhaLigada = desejado;
  ultimaTrocaVentoinhaMs = millis();
  if (ventoinhaLigada && modoRecuperacaoVentoinha &&
      !pausaRecuperacaoVentoinha && faseRecuperacaoDesdeMs == 0) {
    faseRecuperacaoDesdeMs = ultimaTrocaVentoinhaMs;
  }
  digitalWrite(RELE_VENTOINHA, ventoinhaLigada ? HIGH : LOW);
  // O chaveamento e o momento em que o visor costuma perder o quadro. Reescreve
  // em seguida em vez de esperar o segundo seguinte.
  forcarReescritaVisor();
  registrar(String("Ventoinha ") +
            (ventoinhaLigada      ? "LIGADA"
             : fogo               ? "DESLIGADA (fogo)"
             : quenteDemais       ? "DESLIGADA (acima de 165 F: trava de "
                                    "seguranca)"
             : esperandoAposChama ? "DESLIGADA (espera de 5 min apos a chama)"
             : !leituraOk         ? "DESLIGADA (sem leitura)"
             : ventoinhaBloqueada ? "DESLIGADA (travada no botao)"
                                  : "DESLIGADA"));
}

// Traduz o estado em LEDs e buzzer. Unico lugar que decide se a sirene toca, e
// onde fogo se distingue de temperatura: continuo contra intermitente.
void atualizarSaidas() {
  bool existeAlerta = alertaLuz || alertaTemperatura || alertaSensorMudo;

  digitalWrite(LED_ALERTA, existeAlerta ? HIGH : LOW);
  aplicarVentoinha();

  // Vale tambem durante o ajuste: piscando um numero no visor, e o LED que diz
  // se o produtor esta mexendo na umidade ou na temperatura.
  if (mostrandoUmidade) {
    digitalWrite(LED_UMIDADE, HIGH);
  } else {
    digitalWrite(LED_UMIDADE, LOW);
  }

  // Os dois LEDs acesos enquanto a combinacao esta sendo contada. Ate aqui nao
  // havia retorno NENHUM antes dos 3 s: nao dava para distinguir "falta pouco"
  // de "zerou e voce esta perdendo tempo", e a coisa parecia loteria. O apito
  // continua sendo so a confirmacao de que entrou - luz enquanto conta, som
  // quando conseguiu.
  //
  // Sobrescreve os LEDs, nunca o buzzer: o resto da funcao segue e o fogo toca
  // igual com os botoes na mao.
  if (comboConfigDesdeMs != 0) {
    digitalWrite(LED_ALERTA, HIGH);
    digitalWrite(LED_UMIDADE, HIGH);
  }

  if (!existeAlerta) {
    // Nada a alarmar: o silencio perde a razao de existir.
    silencioAteMillis = 0;
    buzzerLigadoAgora = false;
    digitalWrite(BUZZER, LOW);
    return;
  }

  // Buzzer de temperatura desligado pelo produtor: cala o alarme COMUM, mas
  // fogo (chama ou temperatura de incendio) ainda toca - desligar o buzzer nunca esconde
  // incendio.
  if (!alertaLuz && !buzzerTemperaturaAtivo && !riscoIncendioAgora()) {
    buzzerLigadoAgora = false;
    digitalWrite(BUZZER, LOW);
    return;
  }

  // Silencio de 10 min vale tambem para o fogo. Quem apertou o botao ja esta
  // ciente - viu no app ou ouviu a sirene - e provavelmente foi buscar agua ou
  // chamar socorro; a sirene gritando ao lado so atrapalha. Nao e um
  // liga/desliga: o prazo vence sozinho e o alarme volta, entao nao da para
  // silenciar e esquecer.
  if (estaSilenciado()) {
    // ...mas so o fogo que ja estava aqui quando o botao foi apertado. Fogo
    // novo derruba o silencio inteiro: e informacao que o produtor ainda nao
    // tem, e e justamente para isso que a sirene existe. Se ele quiser silencio
    // de novo, aperta de novo - e ai passa a estar ciente deste tambem.
    if (fogoNovoDuranteSilencio()) {
      reativarAlarme();
    } else {
      buzzerLigadoAgora = false;
      digitalWrite(BUZZER, LOW);
      return;
    }
  }

  // Fogo toca CONTINUO - as duas causas: chama no sensor e temperatura de
  // incendio. O alarme comum de temperatura toca intermitente, e essa diferenca
  // e o que distingue "va ver a lenha" de "corra" para quem esta na estufa e nao
  // tem o celular na mao. Ate a 1.14.0 so a chama era continua: a temperatura
  // de incendio caia no mesmo bipe do alarme comum, apesar de ser tao grave.
  if (alertaLuz || riscoIncendioAgora()) {
    digitalWrite(BUZZER, HIGH);
    buzzerLigadoAgora = true;
    return;
  }

  controlarBuzzerIntermitente();
}

// O bipe do alarme comum, cadenciado por tempo decorrido. Fogo nao passa por
// aqui - ele toca continuo.
void controlarBuzzerIntermitente() {
  unsigned long agora = millis();

  if (!buzzerLigadoAgora && agora - ultimoTempoBuzzer >= intervaloBuzzer) {
    digitalWrite(BUZZER, HIGH);
    buzzerLigadoAgora = true;
    ultimoTempoBuzzer = agora;
  }

  if (buzzerLigadoAgora && agora - ultimoTempoBuzzer >= duracaoBuzzer) {
    digitalWrite(BUZZER, LOW);
    buzzerLigadoAgora = false;
  }
}
