// ============================================================
//  MODO DE CONFIGURACAO
// ============================================================

// Vigia a combinacao de botoes e o tempo ocioso do modo aberto.
void verificarModoConfig() {
  if (modoConfig) {
    // Volta do laco lenta no modo de configuracao vai para o /log (abre em
    // 192.168.4.1/log). O visor, os botoes e a pagina dependem dela; se o PIN
    // ou a saida pelo botao demorarem de novo, e aqui que aparece o porque.
    static unsigned long voltaAnteriorMs = 0;
    const unsigned long agoraMs = millis();
    if (voltaAnteriorMs != 0 && agoraMs - voltaAnteriorMs > 500) {
      registrar(String("Modo de configuracao: laco parado ") +
                (agoraMs - voltaAnteriorMs) + " ms");
    }
    voltaAnteriorMs = agoraMs;
    // PIN queimado: o modo nao serve mais para NADA - as duas rotas que fazem
    // alguma coisa exigem o PIN, e ele morreu. Ficar aberto ate o prazo vencer e
    // so um ponto de acesso sem senha no ar sem utilidade nenhuma. Sai na hora.
    if (pinConfig < 0) {
      Serial.println("PIN bloqueado: saindo do modo de configuracao.");
      delay(200);
      ESP.restart();
    }
    if (millis() - ultimaAtividadeConfig >= TEMPO_CONFIG_OCIOSO_MS) {
      Serial.println("Modo de configuracao ocioso: reiniciando.");
      delay(200);
      ESP.restart();
    }
    // Sair na mao, sem esperar os 5 minutos. Quem desistiu, ou errou o PIN, nao
    // tem por que deixar o aparelho fora do ar - em configuracao ele nao le
    // sensor para a nuvem nem reporta nada.
    //
    // Segurar, e nao tocar: um toque acidental aqui custaria refazer tudo.
    bool algum = digitalRead(BOTAO_BUZZER) == LOW ||
                 digitalRead(BOTAO_VERDE) == LOW ||
                 digitalRead(BOTAO_VERMELHO) == LOW;
    if (!algum) {
      botoesSoltosDesdeQueEntrou = true;
      algumBotaoDesdeMs = 0;
      return;
    }
    if (!botoesSoltosDesdeQueEntrou) return;
    if (algumBotaoDesdeMs == 0) {
      algumBotaoDesdeMs = millis();
      return;
    }
    if (millis() - algumBotaoDesdeMs >= TEMPO_SAIR_CONFIG_MS) {
      // Dois apitos curtos: o mesmo par que confirma qualquer decisao tomada no
      // aparelho. Sem som, soltar o botao e ver o visor apagar seria
      // indistinguivel de o aparelho ter travado.
      for (int i = 0; i < 2; i++) {
        digitalWrite(BUZZER, HIGH);
        delay(80);
        digitalWrite(BUZZER, LOW);
        delay(80);
      }
      Serial.println("Saindo do modo de configuracao pelo botao.");
      delay(200);
      ESP.restart();
    }
    return;
  }

  // Verde e vermelho juntos. Eram os TRES, e o botao do buzzer responde de
  // forma intermitente - a combinacao dependia justamente do botao menos
  // confiavel do aparelho, e quem segurava os 3 s nao tinha como saber se
  // errou o gesto ou se o botao nao desceu.
  //
  // Segurar os tres continua abrindo o modo, porque verde e vermelho estao
  // entre eles: quem aprendeu o gesto antigo nao fica de fora.
  //
  // O preco e que os dois que sobraram sao justamente os de ajuste de alvo. O
  // primeiro a fechar contato mexe no alvo antes de a combinacao ser
  // reconhecida - entrarModoConfig() descarta isso recarregando o que esta
  // gravado.
  bool comboPressionado = digitalRead(BOTAO_VERDE) == LOW &&
                          digitalRead(BOTAO_VERMELHO) == LOW;
  if (!comboPressionado) {
    // Uma leitura solta nao cancela nada: contato de botao chacoalha, e a mao
    // que segura dois botoes de uma vez inevitavelmente escorrega. So desiste
    // depois de TOLERANCIA_SOLTURA_MS realmente sem os dois.
    if (comboConfigDesdeMs != 0
        && millis() - ultimoComboPressionadoMs < TOLERANCIA_SOLTURA_MS) {
      if (!comboSoltoNaVoltaAnterior) falhasContatoCombo++;
      comboSoltoNaVoltaAnterior = true;
      return;
    }
    if (comboConfigDesdeMs != 0) {
      // No /log: quem diz "nao entrou" ou "demorou" mostra aqui se soltou cedo
      // ou se o contato falhou no meio.
      registrar(String("Combinacao verde+vermelho solta com ") +
                (ultimoComboPressionadoMs - comboConfigDesdeMs) + " ms de " +
                TEMPO_SEGURAR_CONFIG_MS + " (" + falhasContatoCombo +
                " falhas de contato)");
      // Desistiu no meio dos 3 s. Quem descarta o ajuste acidental e
      // entrarModoConfig(), e aqui ele nunca vai ser chamado - sem este
      // descarte o alvo ficaria com o toque que abriu a combinacao.
      comboConfigDesdeMs = 0;
      descartarAjusteAcidental();
      return;
    }
    comboConfigDesdeMs = 0;
    return;
  }
  ultimoComboPressionadoMs = millis();
  comboSoltoNaVoltaAnterior = false;

  if (comboConfigDesdeMs == 0) {
    comboConfigDesdeMs = millis();
    falhasContatoCombo = 0;
    return;
  }
  if (millis() - comboConfigDesdeMs >= TEMPO_SEGURAR_CONFIG_MS) {
    registrar(String("Modo de configuracao pela combinacao (") +
              falhasContatoCombo + " falhas de contato no caminho)");
    entrarModoConfig();
  }
}

// Desfaz o ajuste de alvo que o primeiro botao da combinacao fez sem querer.
//
// Apertar dois botoes quase nunca e simultaneo, e desde que a combinacao e
// verde + vermelho os dois SAO os botoes de ajuste: o que desce primeiro abre a
// janela de ajuste ou mexe no alvo antes de existir combinacao nenhuma. Isso
// deixou de ser acidente de borda - como era com os tres botoes - e passou a
// acontecer em toda tentativa.
//
// Reler a NVS devolve o ultimo valor que o produtor realmente confirmou, e nada
// legitimo se perde porque salvarConfigSeNecessario() nao grava enquanto a
// combinacao esta contando.
void descartarAjusteAcidental() {
  prefs.begin("sentinela", true);
  const int tempGravada = prefs.getInt("tempAlvo", temperaturaAlvoF);
  const int umidGravada = prefs.getInt("umidAlvo", umidadeAlvo);
  const long long tempTsGravado = prefs.getLong64("tempTs", tempTimestamp);
  const long long umidTsGravado = prefs.getLong64("umidTs", umidTimestamp);
  prefs.end();

  travarEstado();
  temperaturaAlvoF = tempGravada;
  umidadeAlvo = umidGravada;
  // Os carimbos voltam junto com os valores. Sem isso o alvo antigo ficaria com
  // a hora do toque acidental e venceria, no LWW, um comando remoto legitimo
  // mais velho que o toque - mas mais novo que o alvo que esta voltando.
  tempTimestamp = tempTsGravado;
  umidTimestamp = umidTsGravado;
  soltarEstado();

  if (modoAjuste) sairModoAjuste();
}

// Abre o ponto de acesso "Sentinela-Config" e sorteia o PIN do visor. Enquanto
// estiver aberto, o aparelho aceita ser reconfigurado - por isso ele sai
// sozinho por inatividade.
void entrarModoConfig() {
  modoConfig = true;
  comboConfigDesdeMs = 0;
  botoesSoltosDesdeQueEntrou = false;
  algumBotaoDesdeMs = 0;
  ultimaAtividadeConfig = millis();

  // Confirmacao fisica de que entrou no modo: um apito curto e um pisca dos
  // dois LEDs juntos. O visor de 7 segmentos nao mostra texto legivel, entao o
  // sinal do produtor e este - inconfundivel e sem depender de olhar o display.
  //
  // Toca DE PROPOSITO mesmo com a sirene de temperatura desligada, e isso nao e
  // descuido: o interruptor e sobre o ALARME, nao sobre todo som do aparelho.
  // Isto e resposta a uma acao que o produtor acabou de fazer, com ele na frente
  // segurando os botoes. Calar aqui deixaria segurar os dois sem retorno
  // nenhum, e a instrucao da tela ("segure ate apitar") viraria mentira.
  // PIN novo a cada entrada: um PIN fixo viraria segredo permanente de 4
  // digitos, que e fraco. Sorteado por entrada, ele so vale para esta sessao.
  pinConfig = (int)(esp_random() % 10000);
  tentativasPin = 0;
  const unsigned long entrouEmMs = millis();

  digitalWrite(LED_ALERTA, HIGH);
  digitalWrite(LED_UMIDADE, HIGH);
  digitalWrite(BUZZER, HIGH);
  delay(250);
  digitalWrite(BUZZER, LOW);
  digitalWrite(LED_ALERTA, LOW);
  digitalWrite(LED_UMIDADE, LOW);

  configSuja = false;
  descartarAjusteAcidental();

  // Depois do descarte, que fecha o modo de ajuste e limpa o visor.
  // O PIN vai para o visor JA, junto com o apito, e nao na proxima volta do
  // laco. Antes ele so aparecia depois de desmontar o Wi-Fi da casa e subir o
  // AP, e em campo (21/12/2026) o produtor ouviu o apito, viu a rede
  // Sentinela-Config e o visor seguia mostrando a temperatura - sem PIN nao da
  // para salvar nada. Daqui em diante so atualizarDisplay() escreve, e no modo
  // de configuracao ela so escreve o PIN.
  forcarReescritaVisor();
  escreverNumero(pinConfig, 0, true);

  if (mdnsAtivo) {
    MDNS.end();
    mdnsAtivo = false;
  }

#ifdef SENTINELA_ESPNOW
  pararEspNow();  // antes de desmontar o Wi-Fi; ver espnow.ino
#endif
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP);
  // O ponto de acesso SEMPRE em 11b/g/n. O ESP-NOW liga o longo alcance (LR)
  // no radio para falar com o Hub, e o nucleo Arduino guarda essa escolha na
  // memoria do Wi-Fi - ela volta em todo boot e vale tambem para o AP. Com LR,
  // o AP diz que subiu (softAP devolve true), mas celular e PC nao enxergam a
  // rede. Achado em 21/12/2026: o modo de configuracao parou de aparecer
  // depois do longo alcance de 20/12. Medido no aparelho: protocolo do AP
  // 0xf (com LR) sem esta linha, 0x7 com ela, e so com ela a rede aparece.
  esp_wifi_set_protocol(WIFI_IF_AP, WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G |
                                        WIFI_PROTOCOL_11N);
  if (!WiFi.softAP(NOME_AP_CONFIG)) {
    registrar(F("Modo de configuracao: a rede Sentinela-Config nao subiu"));
  }

  // Anuncia o proprio aparelho como servidor DNS na entrega do endereco. Sem
  // isto alguns Android consultam o DNS que ja tinham e nunca percebem o
  // portal - o celular conecta, mas nada abre sozinho.
  esp_netif_t* rede = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
  if (rede != nullptr) {
    esp_netif_dns_info_t dns;
    dns.ip.type = ESP_IPADDR_TYPE_V4;
    dns.ip.u_addr.ip4.addr = (uint32_t)WiFi.softAPIP();
    uint8_t oferecerDns = 1;
    esp_netif_dhcps_stop(rede);
    esp_netif_set_dns_info(rede, ESP_NETIF_DNS_MAIN, &dns);
    esp_netif_dhcps_option(rede, ESP_NETIF_OP_SET,
                           ESP_NETIF_DOMAIN_NAME_SERVER, &oferecerDns,
                           sizeof(oferecerDns));
    esp_netif_dhcps_start(rede);
  }

  dnsServer.start(PORTA_DNS, "*", WiFi.softAPIP());

  registrar(String("Modo de configuracao: rede no ar em ") +
            (millis() - entrouEmMs) + " ms");
  Serial.print("Modo de configuracao. Rede: ");
  Serial.print(NOME_AP_CONFIG);
  Serial.print(" -> http://");
  Serial.println(WiFi.softAPIP());
}

// Evita que um SSID com aspas quebre o HTML do formulario.
String escaparHtml(const String& texto) {
  String saida;
  saida.reserve(texto.length() + 8);
  for (unsigned int i = 0; i < texto.length(); i++) {
    char c = texto.charAt(i);
    if (c == '&') saida += "&amp;";
    else if (c == '<') saida += "&lt;";
    else if (c == '>') saida += "&gt;";
    else if (c == '"') saida += "&quot;";
    else saida += c;
  }
  return saida;
}

// Serve o formulario de configuracao pelo navegador. E o caminho de quem esta
// sem o app, e continua sendo a recuperacao quando algo no app nao serve.
void handleConfigPagina() {
  ultimaAtividadeConfig = millis();

  // A senha nao volta preenchida: quem abre a pagina nao precisa ve-la, e
  // deixa-la no HTML seria entregar a senha do Wi-Fi a quem estiver na rede.
  String html = F(
      "<!doctype html><html lang=\"pt-br\"><head><meta charset=\"utf-8\">"
      "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
      "<title>Sentinela Smart</title><style>"
      "body{font-family:sans-serif;background:#0e1012;color:#fff;margin:0;"
      "padding:24px}h1{font-size:20px}label{display:block;margin:14px 0 4px;"
      "font-size:14px;color:#bbb}input{width:100%;padding:10px;border-radius:8px;"
      "border:1px solid #333;background:#1c1c1e;color:#fff;font-size:16px;"
      "box-sizing:border-box}button{margin-top:20px;width:100%;padding:12px;"
      "border:0;border-radius:8px;background:#2e7d32;color:#fff;font-size:16px}"
      "p.aviso{color:#888;font-size:12px;margin-top:18px}"
      ".nome{background:#1c1c1e;border:1px solid #2e7d32;border-radius:8px;"
      "padding:12px;margin-bottom:8px}.nome b{font-size:17px;color:#7bd88f;"
      "word-break:break-all}.nome span{font-size:12px;color:#888}"
      "details{margin-top:14px}summary{color:#bbb;font-size:14px;cursor:pointer}"
      "p.falha{background:#2a1c1c;border:1px solid #b23b3b;border-radius:8px;"
      "padding:10px;font-size:13px;color:#f0b4b4}"
      "</style></head><body><h1>Configurar aparelho</h1>"
      // O nome vem primeiro e destacado: e o dado que o produtor precisa levar
      // para o app, e ate agora so aparecia no Monitor Serial - ou seja, so
      // para quem tivesse um computador com a IDE do Arduino.
      "<div class=\"nome\"><span>Cadastre este endere&ccedil;o no app:</span>"
      "<br><b>");
  html += escaparHtml(nomeLocal + ".local");
  html += F("</b></div>");
  // Por que a rede anterior nao funcionou, se nao funcionou. E aqui que o
  // produtor chega depois de "nao conectou", e ate agora a pagina nao dizia nada.
  if (motivoFalhaWifi != 0) {
    html += F("<p class=\"falha\">&Uacute;ltima tentativa na rede <b>");
    html += escaparHtml(wifiSsid);
    html += F("</b>: ");
    html += textoMotivoFalhaWifi(motivoFalhaWifi);
    html += F(" (c&oacute;digo ");
    html += String(motivoFalhaWifi);
    html += F(").<br>Wi-Fi com p&aacute;gina de login ou com usu&aacute;rio "
              "e senha (comum em faculdade) n&atilde;o serve para o aparelho: use "
              "o roteador da propriedade ou o do celular.</p>");
  }
  html += F(
      "<form method=\"POST\" action=\"/salvar\">"
      // O mesmo numero que o app pede. Vem primeiro porque sem ele nada do
      // resto e gravado, e descobrir isso depois de preencher tudo seria pior.
      "<label>PIN do visor (4 n&uacute;meros)</label>"
      "<input name=\"pin\" inputmode=\"numeric\" maxlength=\"4\" required>"
      "<label>Rede Wi-Fi</label><input name=\"ssid\" value=\"");
  html += escaparHtml(wifiSsid);
  html += F(
      "\" required><label>Senha do Wi-Fi</label>"
      "<input name=\"senha\" type=\"password\" placeholder=\"(deixe vazio para "
      "manter a atual)\">"
      // Vazio aqui quer dizer "mantenha a que voce tem", que nao serve para
      // mudar para uma rede SEM senha: a antiga ficaria gravada e o aparelho
      // nao conectaria. Esta caixa e a unica forma de pedir senha nenhuma.
      "<label style=\"font-weight:normal\"><input type=\"checkbox\" "
      "name=\"semsenha\" value=\"1\"> Rede sem senha</label>"
      // A chave sai da frente. Ela ficava lado a lado com a rede, com um campo
      // vazio esperando texto - convite a digitar algo. Digitar aqui grava por
      // cima da chave que o aparelho gerou e que o app ja conhece, e o aparelho
      // some da nuvem. Quem precisa disso e raro; quem abre esta pagina para
      // trocar de Wi-Fi e a regra.
      "<details><summary>Chave de acesso (avan&ccedil;ado)</summary>"
      "<p class=\"aviso\">O aparelho tem chave propria e o app a le sozinho. "
      "N&atilde;o preencha nada aqui no uso normal: o que for digitado grava por "
      "cima da chave atual e o aparelho some do app e da nuvem.</p>"
      "<label>Chave de acesso</label>"
      "<input name=\"token\" placeholder=\"(vazio mant&eacute;m a chave do "
      "aparelho)\">"
      "<label style=\"font-weight:normal\"><input type=\"checkbox\" "
      "name=\"novachave\" value=\"1\"> Gerar uma chave nova</label>"
      "<p class=\"aviso\">Marque so ao trocar de dono ou se a chave vazou. A "
      "chave nova aparece na tela seguinte. Depois disso entre de novo no modo "
      "de configura&ccedil;&atilde;o e refa&ccedil;a \"Conectar o aparelho ao "
      "Wi-Fi\" pelo app: e assim que ele pega a chave nova. Ate la os comandos "
      "param de funcionar.</p>"
      "</details>"
      "<details><summary>Endere&ccedil;o fixo (opcional)</summary>"
      "<p class=\"aviso\">Use quando n&atilde;o der para reservar o IP no "
      "roteador. Deixe vazio para o roteador escolher.</p>"
      "<label>IP fixo</label><input name=\"ip\" placeholder=\"192.168.1.220\" "
      "value=\"");
  html += escaparHtml(ipFixo);
  html += F(
      "\"><label>Gateway</label><input name=\"gateway\" "
      "placeholder=\"192.168.1.1\" value=\"");
  html += escaparHtml(gatewayFixo);
  html += F(
      "\"><label>M&aacute;scara</label><input name=\"mascara\" "
      "placeholder=\"255.255.255.0\" value=\"");
  html += escaparHtml(mascaraFixa);
  html += F(
      "\"></details>"
      "<button type=\"submit\">Salvar e reiniciar</button></form>"
      // Gravar firmware sem cabo. Fica aqui, dentro do modo de configuracao,
      // porque entrar nele exige a combinacao de botoes: so troca o firmware
      // quem esta na frente do aparelho. O PIN do visor fecha o resto.
      "<details><summary>Atualizar o firmware (avan&ccedil;ado)</summary>"
      "<p class=\"aviso\">Envie o arquivo <b>.bin</b> gerado no Arduino por "
      "\"Sketch &rarr; Exportar bin&aacute;rio compilado\". N&atilde;o desligue "
      "o aparelho durante o envio; ele reinicia sozinho no fim.</p>"
      "<form method=\"POST\" action=\"/atualizar\" "
      "enctype=\"multipart/form-data\">"
      "<label>PIN do visor</label>"
      "<input name=\"pin\" inputmode=\"numeric\" maxlength=\"4\" required>"
      "<label>Arquivo .bin</label>"
      // Sem filtro de tipo de proposito. O seletor do Android traduz o
      // accept para um tipo MIME, nao acha nenhum dono para .bin e mostra a
      // pasta vazia - o arquivo esta la e nao da para escolher. Quem erra o
      // arquivo nao quebra nada: o cabecalho e conferido na gravacao.
      "<input type=\"file\" name=\"firmware\" required>"
      "<button type=\"submit\">Enviar firmware</button></form></details>"
      "<p class=\"aviso\">O aparelho reinicia e volta ao normal. "
      "O alarme continua funcionando durante a configura&ccedil;&atilde;o.</p>"
      "</body></html>");

  server.send(200, "text/html; charset=utf-8", html);
}

// ---- Gravacao do firmware sem cabo ----
//
// Recebe o .bin pela pagina do modo de configuracao e grava na particao OTA. A
// seguranca e a mesma do resto dessa pagina, e por isso ela vive aqui: entrar no
// modo exige segurar dois botoes do aparelho, e o PIN do visor confirma.
//
// O PIN so pode ser conferido DEPOIS do upload - os campos do formulario chegam
// junto com o arquivo, e recusar no meio deixaria a particao pela metade. Por
// isso grava-se primeiro e so se finaliza (`Update.end`) com o PIN certo; com o
// PIN errado, `Update.abort()` descarta tudo e o aparelho continua no firmware
// antigo.
void handleAtualizarUpload() {
  if (!modoConfig) return;

  HTTPUpload& envio = server.upload();
  if (envio.status == UPLOAD_FILE_START) {
    ultimaAtividadeConfig = millis();
    Serial.print("Atualizacao: recebendo ");
    Serial.println(envio.filename);
    // UPDATE_SIZE_UNKNOWN: o tamanho so se conhece ao fim do envio.
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) Update.printError(Serial);
  } else if (envio.status == UPLOAD_FILE_WRITE) {
    // Mantem o modo de configuracao vivo: um envio lento passaria dos 5 min de
    // inatividade e o aparelho reiniciaria no meio da gravacao.
    ultimaAtividadeConfig = millis();
    // O arquivo inteiro chega dentro de UMA volta do laco: sem alimentar aqui,
    // um envio de mais de 8 s faria o cao de guarda reiniciar no meio da
    // gravacao (o firmware antigo continua, mas a atualizacao nao sai).
    esp_task_wdt_reset();
    if (Update.write(envio.buf, envio.currentSize) != envio.currentSize) {
      Update.printError(Serial);
    }
  }
}

void handleAtualizarFim() {
  if (!modoConfig) {
    Update.abort();
    server.send(403, "application/json",
                "{\"erro\":\"fora do modo de configuracao\"}");
    return;
  }
  if (!pinDoVisorConfere()) {  // ja respondeu ao cliente
    Update.abort();
    Serial.println("Atualizacao recusada: PIN invalido");
    return;
  }
  if (!Update.end(true)) {
    Update.printError(Serial);
    server.send(500, "text/html; charset=utf-8",
                "<meta charset=\"utf-8\"><h2>Falhou</h2>"
                "<p>O arquivo n&atilde;o serviu. O aparelho continua com o "
                "firmware antigo. Tente de novo com o .bin certo.</p>");
    return;
  }
  Serial.println("Atualizacao gravada. Reiniciando.");
  server.send(200, "text/html; charset=utf-8",
              "<meta charset=\"utf-8\"><h2>Atualizado</h2>"
              "<p>O aparelho est&aacute; reiniciando com o firmware novo.</p>");
  delay(300);
  ESP.restart();
}

/// Confere o PIN do visor. Devolve false JA TENDO RESPONDIDO ao cliente.
///
/// Compartilhado entre a rota que ENTREGA a chave e a que a GRAVA. Por um tempo
/// so a primeira pedia o PIN, o que deixava a segunda — a que pode trocar a
/// rede, o endereco e a propria chave — aberta a quem estivesse ao alcance do
/// wifi durante os 5 minutos do modo de configuracao. O ponto de acesso e
/// ABERTO: estar nele nao prova nada.
bool pinDoVisorConfere() {
  if (pinConfig < 0) {
    server.send(403, "application/json",
                "{\"erro\":\"pin bloqueado\",\"detalhe\":\"Saia e entre de novo no modo de configuracao.\"}");
    return false;
  }
  const int pinRecebido = server.hasArg("pin") ? server.arg("pin").toInt() : -1;
  if (pinRecebido != pinConfig) {
    tentativasPin++;
    // Poucos erros e o PIN morre: 4 digitos so sao seguros com limite de
    // tentativas, senao da para varrer os 10 mil em minutos.
    if (tentativasPin >= MAX_TENTATIVAS_PIN) pinConfig = -1;
    server.send(403, "application/json",
                String("{\"erro\":\"pin invalido\",\"restantes\":")
                    + (pinConfig < 0 ? 0 : (MAX_TENTATIVAS_PIN - tentativasPin))
                    + "}");
    return false;
  }
  tentativasPin = 0;
  return true;
}

// Entrega ao app a identidade do aparelho, incluindo a CHAVE. So responde no
// modo de configuracao, e essa restricao e a seguranca inteira: entrar nele
// exige segurar dois botoes juntos, ou seja, estar na frente do aparelho, e sai
// sozinho por inatividade. Em operacao normal a rota nao existe - `/status` diz
// apenas se ha chave, nunca qual.
//
// Serve para o produtor nunca precisar ver nem digitar a chave: o app le daqui e
// guarda. Uso unico foi considerado e descartado - se o app fechasse ou o
// celular caisse da rede do aparelho no meio, a chave se perderia e o produtor
// ficaria preso. Presenca fisica mais o prazo do modo de configuracao dao a
// mesma protecao sem a fragilidade.
void handleConfigIdentidade() {
  if (!modoConfig) {
    server.send(404, "application/json", "{\"erro\":\"fora do modo de configuracao\"}");
    return;
  }
  ultimaAtividadeConfig = millis();

  // Estar na rede do aparelho nao basta: o ponto de acesso e aberto. Sem o PIN
  // do visor, quem estiver ao alcance do wifi levaria a chave sem nunca chegar
  // perto do aparelho.
  if (!pinDoVisorConfere()) return;

  JsonDocument doc;
  doc["idHardware"] = idHardware;
  doc["nomeLocal"] = nomeLocal;
  doc["chave"] = tokenAparelho;
  // A rede em que o aparelho esta hoje. O app precisa dela para reenviar a MESMA
  // rede quando volta aqui so para trocar a chave: `/salvar` recusa SSID vazio,
  // e no modo de configuracao o celular esta na rede do aparelho, sem como
  // descobrir a de casa sozinho. Nao e segredo — aparece na lista de redes de
  // qualquer celular ao alcance.
  doc["wifiSsid"] = wifiSsid;
  doc["versaoFirmware"] = VERSAO_FIRMWARE;
  // Gateway aprendido do roteador. O app usa a faixa dele para ja deixar o
  // campo de IP fixo quase pronto: no modo de configuracao o celular esta na
  // rede do APARELHO (192.168.4.x) e nao tem como descobrir a faixa da casa
  // sozinho - mas o aparelho ja esteve la e anotou.
  doc["gatewayAprendido"] = gatewayAprendido;
  String corpo;
  serializeJson(doc, corpo);
  server.send(200, "application/json", corpo);
}

void handleConfigSalvar() {
  ultimaAtividadeConfig = millis();

  // Mesma prova de presenca da rota que entrega a chave, e por um motivo mais
  // forte: aqui da para TROCAR a rede, o endereco e a propria chave. Ficou de
  // fora quando o PIN foi criado - o raciocinio ("o ponto de acesso e aberto,
  // estar nele nao prova nada") sempre valeu para as duas, e so uma foi
  // protegida.
  if (!pinDoVisorConfere()) return;

  String ssid = server.arg("ssid");
  String senha = server.arg("senha");
  String token = server.arg("token");
  ssid.trim();
  token.trim();

  if (ssid.length() == 0) {
    server.send(400, "text/html; charset=utf-8",
                "<p>Informe a rede Wi-Fi.</p><a href=\"/\">Voltar</a>");
    return;
  }

  String ip = server.arg("ip");
  String gateway = server.arg("gateway");
  String mascara = server.arg("mascara");
  ip.trim();
  gateway.trim();
  mascara.trim();

  // IP preenchido mas invalido e pior do que nao ter nenhum: o aparelho sumiria
  // da rede. Recusa antes de gravar, para o erro aparecer com o produtor ainda
  // na frente do formulario.
  IPAddress conferencia;
  if (ip.length() > 0 && !conferencia.fromString(ip)) {
    server.send(400, "text/html; charset=utf-8",
                "<p>IP fixo invalido. Use o formato 192.168.1.220.</p>"
                "<a href=\"/\">Voltar</a>");
    return;
  }

  // Chave nova pedida no formulario: guarda a anterior para poder PROVAR posse
  // na rotacao com a nuvem. Sem isso a nuvem ficaria com a antiga para sempre e
  // o aparelho sem como corrigir, porque a rotacao exige a chave que ela tem.
  const bool gerarNova = server.arg("novachave") == "1";
  String chaveSubstituida;
  if (gerarNova) {
    chaveSubstituida = tokenAparelho;
    token = gerarChaveAleatoria();
  }

  prefs.begin("sentinela", false);
  prefs.putString("wifiSsid", ssid);
  // Senha vazia mantem a atual: assim da para voltar aqui e mexer so no
  // endereco fixo, ou so na chave, sem redigitar a senha do Wi-Fi. Isso nao consegue exprimir "esta
  // rede nao tem senha" — a antiga ficaria gravada, o aparelho tentaria entrar
  // com ela numa rede aberta e nao conectaria, sem nada dizendo por que. Daí a
  // marca explicita: quem quer rede aberta pede rede aberta.
  //
  // Ausente = comportamento de antes, entao app e formulario velhos continuam
  // valendo.
  const bool redeAberta = server.arg("semsenha") == "1";
  if (redeAberta) prefs.putString("wifiPass", "");
  else if (senha.length() > 0) prefs.putString("wifiPass", senha);
  // Chave vazia MANTEM a atual, como a senha do Wi-Fi logo acima - e como o
  // proprio formulario sempre prometeu. Gravar vazio apagava a chave, e o boot
  // seguinte gerava uma aleatoria que nem o app nem a nuvem conheciam: o
  // aparelho ficava na rede, funcionando, e trancado para fora de tudo. Desde a
  // v1.20.0 o app manda vazio de proposito (ele ja leu a chave do aparelho),
  // entao salvar pelo app derrubava o aparelho.
  if (token.length() > 0) prefs.putString("token", token);
  if (gerarNova) {
    prefs.putString("chaveAnt", chaveSubstituida);
    prefs.putBool("chaveReg", false);
    travarEstado();
    chaveAnterior = chaveSubstituida;
    chaveRegistradaNaNuvem = false;
    soltarEstado();
  }
  prefs.putString("ipFixo", ip);
  prefs.putString("gateway", gateway);
  prefs.putString("mascara", mascara);
  prefs.end();

  Serial.print("Configuracao gravada. Rede: ");
  Serial.println(ssid);

  // Quem chamou pede JSON? Entao e o app, e ele precisa da CHAVE NOVA aqui.
  //
  // O aparelho reinicia logo abaixo e sai do modo de configuracao: nao ha
  // segunda chance de ler. Sem devolve-la agora, trocar a chave pelo app exigiria
  // voltar ate a estufa, refazer a combinacao de botoes e digitar um PIN novo —
  // duas idas para uma operacao so.
  //
  // So sai quando a chave ACABOU de ser gerada nesta chamada. A chave em uso nao
  // volta por aqui: para le-la existe `/config/identidade`, que cobra o PIN.
  if (server.arg("formato") == "json") {
    JsonDocument doc;
    doc["sucesso"] = true;
    doc["nomeLocal"] = nomeLocal + ".local";
    if (gerarNova) doc["chaveNova"] = token;
    if (ip.length() > 0) doc["ipFixo"] = ip;
    String corpo;
    serializeJson(doc, corpo);
    server.send(200, "application/json", corpo);
    delay(1500);  // deixa a resposta sair antes de reiniciar
    ESP.restart();
    return;
  }

  // Repete o endereco aqui tambem: o ponto de acesso vai sumir no reinicio, e
  // esta e a ultima tela em que o produtor pode anotar o nome.
  String confirmacao = F(
      "<!doctype html><meta charset=\"utf-8\">"
      "<body style=\"font-family:sans-serif;background:#0e1012;color:#fff;"
      "padding:24px\"><h1>Salvo</h1>"
      "<p>O aparelho esta reiniciando e vai conectar na rede nova.</p>"
      "<p>Cadastre este endereco no app:<br><b style=\"font-size:18px;"
      "color:#7bd88f\">");
  confirmacao += escaparHtml(nomeLocal + ".local");
  if (gerarNova) {
    // Ultima tela em que a chave nova aparece. Depois do reinicio ela volta a
    // ser segredo: em operacao normal /status so diz se existe chave, nunca qual.
    // Anotar nao e mais o caminho principal - o app le a chave sozinho no modo
    // de configuracao - mas continua sendo a rede de seguranca de quem esta com
    // o navegador na mao e sem o app.
    confirmacao += F(
        "</b></p><p>Chave nova:<br>"
        "<b style=\"font-size:18px;color:#7bd88f\">");
    confirmacao += escaparHtml(token);
  }
  confirmacao += F("</b></p>");
  if (ip.length() > 0) {
    confirmacao += F("<p>Ou o endereco fixo: <b>");
    confirmacao += escaparHtml(ip);
    confirmacao += F("</b></p>");
  }
  confirmacao += F("</body>");

  server.send(200, "text/html; charset=utf-8", confirmacao);

  delay(1500);  // deixa a resposta sair antes de reiniciar
  ESP.restart();
}
