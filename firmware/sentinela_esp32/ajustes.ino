// Troca o alvo por um caminho so, abrindo a janela de acomodacao proporcional
// ao tamanho da mudanca. Todo lugar que mexe no ajuste passa por aqui.
void definirTemperaturaAlvo(int novoAlvo) {
  // O teto vale aqui porque aqui passa tudo: os botoes do aparelho, o comando
  // vindo da nuvem e o que a sincronizacao traz de volta. Barrar so no botao
  // deixaria a porta da nuvem aberta.
  if (novoAlvo > ALVO_MAXIMO_F) novoAlvo = ALVO_MAXIMO_F;
  if (novoAlvo < ALVO_MINIMO_F) novoAlvo = ALVO_MINIMO_F;

  int delta = novoAlvo - temperaturaAlvoF;
  if (delta == 0) return;

  // A folga cobre so a distancia que a mudanca CRIOU. Aproximar o alvo da
  // temperatura atual nao gera folga nenhuma: a estufa nao precisa percorrer
  // nada, entao um desvio que ja existia continua sendo alarme.
  int desvioAntes = abs(temperaturaF - temperaturaAlvoF);
  int desvioDepois = abs(temperaturaF - novoAlvo);
  int folga = leituraOk ? (desvioDepois - desvioAntes) : 0;
  if (folga < 0) folga = 0;
  if (folga > FOLGA_ACOMODACAO_MAX) folga = FOLGA_ACOMODACAO_MAX;
  // Ajustes seguidos: vale a maior folga enquanto a janela estiver aberta.
  bool janelaAberta = acomodacaoAteMillis != 0 &&
                      (long)(millis() - acomodacaoAteMillis) < 0;
  folgaAcomodacao = (janelaAberta && folgaAcomodacao > folga) ? folgaAcomodacao : folga;
  acomodacaoAteMillis = millis() + TEMPO_ACOMODACAO_MS;
  if (acomodacaoAteMillis == 0) acomodacaoAteMillis = 1;

  temperaturaAlvoF = novoAlvo;
  configSuja = true;
  configRevisao++;
  atualizarEstadoTemperatura();
}

// Umidade nao tem janela de acomodacao porque nao tem alarme para acomodar:
// ela e registrada, nunca atuada. O limite de 0 a 100 existe porque o numero e
// percentual - fora disso nao seria ajuste, seria erro guardado e sincronizado.
void definirUmidadeAlvo(int novoAlvo) {
  if (novoAlvo < 0) novoAlvo = 0;
  if (novoAlvo > 100) novoAlvo = 100;
  if (novoAlvo == umidadeAlvo) return;

  umidadeAlvo = novoAlvo;
  configSuja = true;
  configRevisao++;
}

// Ajusta o alvo DO QUE O VISOR ESTA MOSTRANDO. Antes, entrar em ajuste forcava
// o visor de volta para a temperatura: quem estava olhando a umidade e apertava
// para ajustar era jogado para outro numero sem explicacao, e concluia que
// tinha errado o botao. Mexer no que esta na frente dispensa dizer qual dos
// dois o botao muda.
void ajustarAlvo(int passo) {
  travarEstado();
  const bool ajustandoUmidade = mostrandoUmidade;
  int alvoAtualizado;
  if (ajustandoUmidade) {
    definirUmidadeAlvo(umidadeAlvo + passo);
    umidTimestamp = nowMs();  // ajuste fisico participa do LWW
    configSuja = true;
    configRevisao++;
    alvoAtualizado = umidadeAlvo;
  } else {
    definirTemperaturaAlvo(temperaturaAlvoF + passo);
    tempTimestamp = nowMs();
    configSuja = true;
    configRevisao++;
    alvoAtualizado = temperaturaAlvoF;
  }
  soltarEstado();
  Serial.print(ajustandoUmidade ? "Umidade desejada: "
                                : "Temperatura desejada: ");
  Serial.println(alvoAtualizado);
  ultimoTempoAjuste = millis();
  displayAjusteLigado = true;
  ultimoPiscaAjuste = millis();
}

// Margem valendo agora: a normal mais a folga da acomodacao, se a janela
// ainda estiver aberta.
// A margem de baixo leva a mesma folga da acomodacao: depois de subir o
// ajuste, a estufa fica abaixo dele pelo caminho, e e ali que a folga serve.
int margemVigenteAbaixo() {
  return logica::margemAbaixoVigente(MARGEM_ABAIXO_F, margemVigente(), margemF);
}

int margemVigente() {
  if (acomodacaoAteMillis == 0) return margemF;
  if (logica::instanteChegou(millis(), acomodacaoAteMillis)) {
    acomodacaoAteMillis = 0;  // venceu
    folgaAcomodacao = 0;
    return margemF;
  }
  return margemF + folgaAcomodacao;
}

// Le da NVS tudo o que precisa sobreviver a uma queda de energia: ajustes,
// rede, chave. Onde nao ha nada gravado, vale o valor de fabrica do topo.
void carregarConfigPersistida() {
  prefs.begin("sentinela", true);  // somente leitura
  temperaturaAlvoF = prefs.getInt("tempAlvo", temperaturaAlvoF);
  umidadeAlvo = prefs.getInt("umidAlvo", umidadeAlvo);
  // Os timestamps voltam junto para o Last-Write-Wins continuar valendo depois
  // de um reinicio: sem eles um comando antigo poderia vencer o ajuste atual.
  tempTimestamp = prefs.getLong64("tempTs", 0);
  umidTimestamp = prefs.getLong64("umidTs", 0);
  buzzerTemperaturaAtivo = prefs.getBool("buzzerAtivo", true);
  ventoinhaAtiva = prefs.getBool("ventAtiva", true);
  ventoinhaAtivaTimestamp = prefs.getLong64("ventAtivaTs", 0);
  ventoinhaLigaAbaixoF = prefs.getFloat("ventLiga", ventoinhaLigaAbaixoF);
  ventoinhaDesligaAcimaF = prefs.getFloat("ventDesliga", ventoinhaDesligaAcimaF);
  recuperacaoAtiva = prefs.getBool("recupAtiva", true);
  ventoinhaConfigTimestamp = prefs.getLong64("ventCfgTs", 0);
  // Gravado por uma versao com outra regra, ou corrompido: volta ao padrao.
  if (!logica::histereseValida(ventoinhaLigaAbaixoF, ventoinhaDesligaAcimaF)) {
    ventoinhaLigaAbaixoF = VENTOINHA_LIGA_ABAIXO_PADRAO_F;
    ventoinhaDesligaAcimaF = VENTOINHA_DESLIGA_ACIMA_PADRAO_F;
  }
  esperaChamaGravada = prefs.getBool("esperaChama", false);
  buzzerTimestamp = prefs.getLong64("buzzerTs", 0);
  // Quantas vezes o radio ja precisou ser remontado. Volta do NVS porque a
  // pergunta que ele responde e "isto vem acontecendo?", nao "aconteceu desde
  // que liguei agora".
  remontagensDoRadio = prefs.getUInt("radioOff", 0);
  // As constantes do topo sao so o valor de fabrica: o que o produtor gravou
  // pelo modo de configuracao tem precedencia.
  wifiSsid = prefs.getString("wifiSsid", WIFI_SSID);
  wifiPass = prefs.getString("wifiPass", WIFI_PASS);
  tokenAparelho = prefs.getString("token", DEVICE_TOKEN);
  chaveAnterior = prefs.getString("chaveAnt", "");
  chaveRegistradaNaNuvem = prefs.getBool("chaveReg", false);
  // Gera chave propria SO quando nao existe nenhuma - aparelho novo, ou com a
  // constante do topo ainda no valor de fabrica. Aparelho que ja tem chave NUNCA
  // e trocado sozinho: a troca automatica deixaria app e nuvem sem a chave nova
  // se o registro falhasse, e o produtor perderia o acesso ao que funcionava.
  // Trocar e sempre ato deliberado, no modo de configuracao.
  const bool precisaGerarChave =
      tokenAparelho.length() == 0
      || tokenAparelho == "COLE_AQUI_O_MESMO_TOKEN_DO_APP";
  if (precisaGerarChave) {
    tokenAparelho = gerarChaveAleatoria();
    chaveRegistradaNaNuvem = false;
  }
  ipFixo = prefs.getString("ipFixo", "");
  gatewayFixo = prefs.getString("gateway", "");
  mascaraFixa = prefs.getString("mascara", "");
  gatewayAprendido = prefs.getString("gwDhcp", "");
  mascaraAprendida = prefs.getString("mascDhcp", "");
  prefs.end();

  // A namespace acima estava aberta como somente leitura. Gravar nela falha e
  // fazia um aparelho novo gerar outra chave a cada reinicio. Reabre em escrita
  // somente quando ha de fato uma chave nova para persistir.
  if (precisaGerarChave) {
    prefs.begin("sentinela", false);
    prefs.putString("token", tokenAparelho);
    prefs.putBool("chaveReg", false);
    prefs.end();
    Serial.println("Chave de acesso gerada e gravada (primeira vez).");
  }

  Serial.print("Wi-Fi configurado: ");
  Serial.println(wifiSsid.length() > 0 ? wifiSsid : String("(nenhum)"));

  Serial.print("Ajustes recuperados: ");
  Serial.print(temperaturaAlvoF);
  Serial.print(" F / ");
  Serial.print(umidadeAlvo);
  Serial.println(" %");
}

// Grava no maximo a cada INTERVALO_SALVAR_CONFIG_MS. Segurar o botao gera um
// ajuste por toque, e a NVS tem numero limitado de escritas - juntar as
// mudancas numa so evita gastar a flash a toa.
void salvarConfigSeNecessario() {
  travarEstado();
  const bool precisaSalvar = configSuja;
  soltarEstado();
  if (!precisaSalvar) return;
  // Combinacao em contagem: o alvo pode ter andado no primeiro botao a fechar
  // contato, e o descarte dele e reler a NVS. Gravar agora tornaria o acidente
  // permanente, e o descarte leria de volta exatamente o que quer jogar fora.
  if (comboConfigDesdeMs != 0) return;
  // Espera o produtor parar de mexer, nao terminar de ajustar. Durante o ajuste
  // ultimoTempoAjuste anda a cada toque e a cada repeticao, entao isto libera
  // 1,5 s depois da ULTIMA mudanca - com o visor ainda piscando.
  if (modoAjuste && millis() - ultimoTempoAjuste < ESPERA_APOS_ALTERACAO_MS) return;
  if (millis() - ultimoSalvamentoConfig < INTERVALO_SALVAR_CONFIG_MS) return;

  // Fotografa o estado sob a tranca e solta antes da NVS, que e I/O lento.
  // A revisao impede apagar uma alteracao que chegue enquanto a foto e gravada.
  travarEstado();
  const int tempParaSalvar = temperaturaAlvoF;
  const int umidParaSalvar = umidadeAlvo;
  const long long tempTsParaSalvar = tempTimestamp;
  const long long umidTsParaSalvar = umidTimestamp;
  const bool buzzerParaSalvar = buzzerTemperaturaAtivo;
  const long long buzzerTsParaSalvar = buzzerTimestamp;
  const bool ventoinhaAtivaParaSalvar = ventoinhaAtiva;
  const long long ventoinhaAtivaTsParaSalvar = ventoinhaAtivaTimestamp;
  const float ventLigaParaSalvar = ventoinhaLigaAbaixoF;
  const float ventDesligaParaSalvar = ventoinhaDesligaAcimaF;
  const bool recuperacaoParaSalvar = recuperacaoAtiva;
  const long long ventCfgTsParaSalvar = ventoinhaConfigTimestamp;
  const uint32_t revisaoSalva = configRevisao;
  soltarEstado();

  prefs.begin("sentinela", false);
  prefs.putInt("tempAlvo", tempParaSalvar);
  prefs.putInt("umidAlvo", umidParaSalvar);
  prefs.putLong64("tempTs", tempTsParaSalvar);
  prefs.putLong64("umidTs", umidTsParaSalvar);
  prefs.putBool("buzzerAtivo", buzzerParaSalvar);
  prefs.putLong64("buzzerTs", buzzerTsParaSalvar);
  prefs.putBool("ventAtiva", ventoinhaAtivaParaSalvar);
  prefs.putLong64("ventAtivaTs", ventoinhaAtivaTsParaSalvar);
  prefs.putFloat("ventLiga", ventLigaParaSalvar);
  prefs.putFloat("ventDesliga", ventDesligaParaSalvar);
  prefs.putBool("recupAtiva", recuperacaoParaSalvar);
  prefs.putLong64("ventCfgTs", ventCfgTsParaSalvar);
  prefs.end();

  travarEstado();
  if (configRevisao == revisaoSalva) configSuja = false;
  soltarEstado();
  ultimoSalvamentoConfig = millis();
  Serial.println("Ajustes salvos na memoria");
}

// Houve mudanca no que a nuvem precisa saber com urgencia? Detecta a BORDA:
// so devolve true na transicao, para uma emergencia em curso nao virar um
// envio a cada volta do loop.
bool estadoDeAlertaMudou() {
  bool fogo = alertaLuz || riscoIncendioAgora();
  // A CONDICAO, nao a sirene. Com `alarmeAtivoAgora()` aqui, desligar o buzzer
  // de temperatura fazia a transicao passar despercebida: o envio imediato para
  // a nuvem nao acontecia e o aviso esperava o ciclo de PUSH_INTERVAL_MS. E o
  // mesmo erro ja corrigido no servidor - deixar a sirene do galpao decidir o
  // que o celular fica sabendo. Silenciar o barulho aqui e um pedido sobre o
  // barulho aqui.
  // O sensor mudo entra junto: e uma condicao que o celular precisa saber na
  // hora, e nao no proximo envio de minuto.
  bool alarme = alertaTemperatura || alertaSensorMudo;

  bool mudou = (fogo != ultimoFogoEnviado) || (alarme != ultimoAlarmeEnviado);
  if (!mudou) {
    alertaRetidoDesdeMs = 0;
    return false;
  }

  // Tudo espera quem esta ajustando - desvio, os 175 F e a chama. Decisao do
  // produtor: enviar e bloqueante, e enviar no meio do gesto travava o
  // segurar-para-subir. Com o dedo no botao ele ja esta ali, e a SIRENE LOCAL
  // continua tocando na hora, porque ela nao trava nada; o que espera e so o
  // aviso para quem nao esta na estufa.
  //
  // Esperar e NAO consumir. Os ultimos-enviados so andam quando o alerta sai,
  // entao ele fica pendente e vai no primeiro laco depois do ajuste, com o alvo
  // ja no valor final. Passar do ponto e voltar dentro do mesmo ajuste nao
  // manda nada ao celular: a nuvem ve o resultado, nao o caminho.
  if (modoAjuste) {
    if (alertaRetidoDesdeMs == 0) alertaRetidoDesdeMs = millis();
    if (millis() - alertaRetidoDesdeMs < ESPERA_MAX_ALERTA_NO_AJUSTE_MS) return false;
    Serial.println("Ajuste aberto ha tempo demais: enviando o alerta retido");
  }

  alertaRetidoDesdeMs = 0;
  ultimoFogoEnviado = fogo;
  ultimoAlarmeEnviado = alarme;
  return true;
}
