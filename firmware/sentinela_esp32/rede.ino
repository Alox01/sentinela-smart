// ============================================================
//  REDE
// ============================================================
// A conversa com a nuvem roda no NUCLEO 0, sozinha. O laco do controle fica no
// nucleo 1 e nao pode parar: e ele que le botao, decide alarme e mexe no rele.
// Cada chamada HTTPS segura quem a executa por 1 a 3 s - o handshake e caro e
// bloqueante -, e enquanto isso o aparelho ficava cego e surdo. Visto no visor:
// os dois pontos paravam de piscar e nenhum botao respondia.
//
// O que a tarefa toca do lado de fora: alvos e carimbos de tempo, sempre sob
// `trancaEstado` - os carimbos sao `long long`, duas escritas de 32 bits, e sem
// a tranca um deles podia ficar pela metade -, e as marcas de chave, que ela
// NAO grava na memoria permanente - pede, e o laco grava. Isso existe porque o objeto Preferences e
// um so: dois nucleos abrindo-o ao mesmo tempo e corrupcao garantida.
void tarefaNuvem(void* _) {
  for (;;) {
    // No modo de configuracao o aparelho e um ponto de acesso, sem saida para a
    // internet: tentar falar com a nuvem so gastaria tempo em conexoes fadadas
    // a falhar.
    //
    // Com a combinacao na mao, a nuvem espera. Sao 20 s ate a proxima busca e
    // 60 ate o proximo envio - nada que se perca. Hoje um handshake preso no
    // outro nucleo nao atrasa mais a contagem dos 3 s, mas a regra fica: o que
    // se quer ali e entrar na configuracao, nao conversar com o servidor.
    //
    // E quem esta ajustando o alvo tambem espera: um alvo que ainda esta sendo
    // movido nao e ajuste, e cada valor intermediario seria ruido na nuvem.
    if (!modoConfig && comboConfigDesdeMs == 0) {
      // Durante o ajuste, alerta nenhum sai daqui - nem fogo - ate o produtor
      // terminar, com teto de 30 s. A regra e o motivo estao em
      // estadoDeAlertaMudou().
      if (estadoDeAlertaMudou()) {
        ultimoPushNuvem = millis();
        empurrarLeituraNuvem();
      } else if (!modoAjuste && millis() - ultimoPushNuvem >= PUSH_INTERVAL_MS) {
        ultimoPushNuvem = millis();
        empurrarLeituraNuvem();
      }

      if (!modoAjuste && millis() - ultimaBuscaComandos >= COMANDOS_INTERVAL_MS) {
        ultimaBuscaComandos = millis();
        buscarComandosNuvem();
        // Pega carona no mesmo intervalo: nao ha pressa, e a funcao sai na hora
        // quando nao ha nada a registrar.
        sincronizarChaveNuvem();
      }
    }
    // Dorme de verdade: entrega o nucleo em vez de rodar em vazio.
    vTaskDelay(pdMS_TO_TICKS(200));
  }
}

// Grava o que a tarefa de rede descobriu sobre a chave. Roda no laco, que e o
// unico lugar que mexe na memoria permanente.
void gravarPendenciasDeChave() {
  if (!pedidoGravarChave) return;
  pedidoGravarChave = false;
  // Copia sob tranca e grava solto: o Preferences e lento e nao pode segurar a
  // tarefa de rede do outro nucleo.
  travarEstado();
  const bool registrada = chaveRegistradaNaNuvem;
  const bool semAnterior = chaveAnterior.length() == 0;
  soltarEstado();
  prefs.begin("sentinela", false);
  prefs.putBool("chaveReg", registrada);
  if (registrada && semAnterior) {
    prefs.remove("chaveAnt");
  }
  prefs.end();
}

// Primeira tentativa de entrar na rede da casa, com prazo. Falhar nao e fatal:
// o aparelho segue no controle local e manterWifi() continua tentando.
void conectarWifi() {
  if (wifiSsid.length() == 0) return;
  WiFi.mode(WIFI_STA);
  // Sem economia de energia no radio. O padrao do ESP32 em STA e dormir entre
  // os beacons do roteador e acordar de tempos em tempos: a resposta que leva
  // 50 ms passa a levar segundos de vez em quando, ou se perde. No app isso
  // aparece como o selo indo de LOCAL para OFFLINE e voltando sozinho a cada
  // dez ou quinze segundos, com a rede inteira funcionando - e o pior e que
  // some quando alguem vai olhar, porque mexer no celular mantem o trafego
  // acordado.
  //
  // O preco sao uns 25 mA a mais, continuos. O aparelho vive na tomada, e a
  // caixa fica fora da zona quente da estufa: nao ha onde esses 80 mW
  // incomodem. Prazo de sonda do lado do app ja tinha sido alongado por causa
  // deste sintoma (4 s para nome mDNS) - tratava o efeito, nao a causa.
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  // Entra SEMPRE por DHCP, mesmo havendo IP fixo configurado. O fixo so e
  // aplicado depois, e so se pertencer a faixa que o roteador entregou.
  //
  // Antes ele era aplicado aqui, antes de begin(), sem conferir nada - e um IP
  // de outra rede deixava o aparelho mudo sem dar erro nenhum: ele ASSOCIA no
  // Wi-Fi normalmente (isso e camada 2), mas fica com endereco de outra faixa,
  // sem gateway e sem DNS validos. Nao alcanca a nuvem e ninguem o alcanca. Foi
  // o que aconteceu ao levar o aparelho para outra rede levando junto o IP fixo
  // da rede de origem. Entrar por DHCP primeiro custa uns segundos e garante que
  // um numero errado nunca mais tire o aparelho do ar.
  WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());

  Serial.print("Conectando ao Wi-Fi");
  unsigned long inicio = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - inicio < 15000) {
    delay(300);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    prepararRedeConectada();
  } else {
    Serial.print("Sem Wi-Fi - operando em modo local standalone. Motivo: ");
    Serial.println(textoMotivoFalhaWifi(motivoFalhaWifi));
  }
}

// Passos de quem acabou de entrar na rede. Uma vez por boot: o relogio segue
// sincronizando sozinho depois de configurado, e o IP fixo aplicado vale para
// as reconexoes seguintes.
void prepararRedeConectada() {
  if (redePreparada) return;
  redePreparada = true;
  motivoFalhaWifi = 0;
  Serial.print("Conectado. IP: ");
  Serial.println(WiFi.localIP());
  guardarRedeAprendida();
  aplicarIpFixoSeCouberNaRede();
  // NTP para timestamp real (fuso nao importa, usamos epoch em ms).
  configTime(0, 0, "pool.ntp.org", "time.google.com");
}

// Guarda o motivo que o radio deu para cair ou nao entrar.
void aoPerderWifi(arduino_event_id_t, arduino_event_info_t info) {
  const uint8_t motivo = info.wifi_sta_disconnected.reason;
  // Saida pedida pelo proprio aparelho (entrar no modo de configuracao, um
  // begin() novo): nao e causa de nada, e apagaria o motivo verdadeiro antes de
  // a pagina de configuracao mostra-lo.
  if (motivo == WIFI_REASON_ASSOC_LEAVE) return;
  motivoFalhaWifi = motivo;
}

// O codigo do radio em portugues, do jeito que o produtor consegue agir.
const char* textoMotivoFalhaWifi(uint8_t motivo) {
  switch (motivo) {
    case 0:
      return "nenhuma falha registrada";
    case WIFI_REASON_NO_AP_FOUND:
    case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
    case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:
    case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:
      // O ESP32 so enxerga 2,4 GHz: rede so em 5 GHz some para ele.
      return "rede nao encontrada (nome errado, longe demais, ou rede so de 5 GHz)";
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_AUTH_EXPIRE:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_MIC_FAILURE:
      // Rede com usuario E senha (as de faculdade, tipo eduroam) cai aqui.
      return "senha recusada (ou rede que pede usuario e senha)";
    case WIFI_REASON_ASSOC_FAIL:
    case WIFI_REASON_ASSOC_TOOMANY:
    case WIFI_REASON_CONNECTION_FAIL:
      return "o roteador recusou a entrada (cheio ou bloqueando aparelhos)";
    case WIFI_REASON_BEACON_TIMEOUT:
      return "sinal perdido (longe do roteador)";
    default:
      return "outro motivo (codigo do radio)";
  }
}

// Anota o que o roteador entregou, para um IP fixo configurado depois nao
// precisar que o produtor saiba o gateway e a mascara da rede dele. So grava
// quando muda: a NVS tem ciclos de escrita contados, e isto roda a cada conexao.
void guardarRedeAprendida() {
  if (WiFi.status() != WL_CONNECTED) return;
  const String gateway = WiFi.gatewayIP().toString();
  const String mascara = WiFi.subnetMask().toString();
  if (gateway == "0.0.0.0" || mascara == "0.0.0.0") return;
  if (gateway == gatewayAprendido && mascara == mascaraAprendida) return;

  gatewayAprendido = gateway;
  mascaraAprendida = mascara;
  prefs.begin("sentinela", false);
  prefs.putString("gwDhcp", gateway);
  prefs.putString("mascDhcp", mascara);
  prefs.end();
  Serial.print("Rede aprendida - gateway ");
  Serial.print(gateway);
  Serial.print(", mascara ");
  Serial.println(mascara);
}

// Fixa o endereco antes de conectar, quando o produtor configurou um. Se algo
// estiver malformado, cai no DHCP: um IP invalido deixaria o aparelho invisivel
// na rede, que e pior do que um endereco que muda.
// Dois enderecos estao na mesma faixa sob esta mascara?
static bool mesmaFaixa(IPAddress a, IPAddress b, IPAddress mascara) {
  for (int i = 0; i < 4; i++) {
    if ((a[i] & mascara[i]) != (b[i] & mascara[i])) return false;
  }
  return true;
}

// Troca o endereco entregue pelo DHCP pelo IP fixo - mas SO se ele pertencer a
// rede em que o aparelho acabou de entrar.
//
// Chamada depois da conexao de proposito: e o unico momento em que se sabe qual
// e a faixa de verdade. Gateway e mascara vem medidos do proprio roteador, e nao
// adivinhados: ha redes com gateway em .254, e chutar .1 nelas deixaria o
// aparelho sem DNS - local funcionando, nuvem muda, nada na tela explicando.
void aplicarIpFixoSeCouberNaRede() {
  if (ipFixo.length() == 0) return;

  IPAddress ip;
  if (!ip.fromString(ipFixo)) {
    Serial.println("IP fixo invalido: seguindo no DHCP.");
    return;
  }

  const IPAddress atribuido = WiFi.localIP();
  IPAddress mascara = WiFi.subnetMask();
  IPAddress gateway = WiFi.gatewayIP();
  // Valores informados a mao (pela pagina do proprio aparelho) ainda valem,
  // desde que facam sentido nesta rede.
  IPAddress informado;
  if (informado.fromString(mascaraFixa)) mascara = informado;
  if (informado.fromString(gatewayFixo)
      && mesmaFaixa(informado, atribuido, mascara)) {
    gateway = informado;
  }

  if (!mesmaFaixa(ip, atribuido, mascara)) {
    // O caso que ja tirou o aparelho do ar: IP fixo trazido de outra rede.
    // Ignorar e ficar no DHCP mantem tudo funcionando; aplicar deixaria o
    // aparelho associado e inalcancavel.
    Serial.print("IP fixo ");
    Serial.print(ipFixo);
    Serial.print(" nao pertence a esta rede (");
    Serial.print(atribuido);
    Serial.println("): ignorado, seguindo no DHCP.");
    return;
  }

  // O gateway tambem responde como DNS na esmagadora maioria das redes.
  if (!WiFi.config(ip, gateway, mascara, gateway)) {
    Serial.println("Falha ao aplicar IP fixo: seguindo no DHCP.");
    return;
  }
  Serial.print("IP fixo: ");
  Serial.println(ipFixo);
}

// Reconecta em segundo plano sem travar o controle local.
void manterWifi() {
  // No modo de configuracao o radio esta servindo o ponto de acesso: tentar
  // reconectar aqui derrubaria a pagina que o produtor esta usando.
  if (modoConfig) return;
  if (wifiSsid.length() == 0) return;
  if (WiFi.status() == WL_CONNECTED) {
    if (wifiCaiuEmMs != 0) {
      registrar(String("Rede de volta depois de ") +
                ((millis() - wifiCaiuEmMs) / 1000) + "s fora.");
      wifiCaiuEmMs = 0;
    }
    tentativasWifiSeguidas = 0;
    radioDesligadoParaRemontar = false;
    prepararRedeConectada();
    iniciarMdns();
    return;
  }

  if (mdnsAtivo) {
    MDNS.end();
    mdnsAtivo = false;
  }
  // Segunda metade da remontagem: o radio foi desligado numa passada anterior
  // e agora volta. Sem delay() - quem espera e o laco, andando.
  if (radioDesligadoParaRemontar) {
    if (millis() - radioDesligadoEmMs < PAUSA_REMONTAGEM_MS) return;
    radioDesligadoParaRemontar = false;
    WiFi.mode(WIFI_STA);
    // Mesma razao da conexao inicial: radio remontado volta dormindo.
    WiFi.setSleep(false);
    WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
    registrar(F("Radio religado; tentando entrar na rede de novo."));
    return;
  }

  if (millis() - ultimaTentativaWifi < intervaloReconexaoWifi) return;
  ultimaTentativaWifi = millis();

  if (wifiCaiuEmMs == 0) wifiCaiuEmMs = millis();
  tentativasWifiSeguidas++;

  // A cada N tentativas sem sucesso, desmonta o radio em vez de repetir um
  // begin() que ja se mostrou inutil.
  if (tentativasWifiSeguidas % TENTATIVAS_ATE_REMONTAR_RADIO == 0) {
    remontagensDoRadio++;
    prefs.begin("sentinela", false);
    prefs.putUInt("radioOff", remontagensDoRadio);
    prefs.end();
    registrar(String("Radio travado ha ") + ((millis() - wifiCaiuEmMs) / 1000) +
              "s: desmontando e montando de novo (" + remontagensDoRadio +
              "a vez desde a gravacao).");
#ifdef SENTINELA_ESPNOW
    pararEspNow();  // antes de desmontar o Wi-Fi; ver espnow.ino
#endif
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    radioDesligadoParaRemontar = true;
    radioDesligadoEmMs = millis();
    return;
  }
  // A rede CONFIGURADA. Ate 14/09/2026 aqui estavam WIFI_SSID e WIFI_PASS - o
  // valor de fabrica, "SUA_REDE_WIFI" -, esquecidos quando o Wi-Fi passou a ser
  // configuravel (20/07). Qualquer queda de mais de 15 s, ou uma primeira
  // tentativa que nao desse certo, deixava o aparelho procurando uma rede que
  // nao existe ate alguem desligar e ligar de novo.
  Serial.print("Wi-Fi fora do ar (");
  Serial.print(textoMotivoFalhaWifi(motivoFalhaWifi));
  Serial.println("): tentando de novo.");
  WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
}

// Publica um nome estavel na rede local sem depender do IP entregue pelo
// roteador. O sufixo vem do MAC, portanto duas estufas nao disputam o mesmo
// nome. mDNS e uma conveniencia: o IP continua sendo o caminho alternativo.
void iniciarMdns() {
  if (mdnsAtivo || WiFi.status() != WL_CONNECTED || nomeLocal.length() == 0) {
    return;
  }

  if (ultimaTentativaMdns != 0 &&
      millis() - ultimaTentativaMdns < intervaloTentativaMdns) {
    return;
  }
  ultimaTentativaMdns = millis();

  if (!MDNS.begin(nomeLocal.c_str())) {
    Serial.println("Falha ao iniciar mDNS; use o IP exibido acima.");
    return;
  }

  MDNS.addService("http", "tcp", 80);
  mdnsAtivo = true;
  Serial.print("Nome local: http://");
  Serial.print(nomeLocal);
  Serial.println(".local");
}
