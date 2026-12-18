// Os dois pontos do meio do visor, piscando, dizem "a ventoinha esta segurada,
// e o botao preto solta": travada pelo botao, ou na espera depois da chama. Em
// automatico ficam apagados, mesmo com ela parada pelo ajuste - assim o piscar
// quer dizer uma coisa so.
uint8_t pontosDoVisor() {
  bool esperandoChama = !alertaLuz && segundosAteLiberarAposChama() > 0;
  if (!ventoinhaBloqueada && !esperandoChama) {
    pontosAcesos = false;
    return 0;
  }
  if (millis() - ultimoPiscaPontos >= INTERVALO_PISCA_PONTOS_MS) {
    ultimoPiscaPontos = millis();
    pontosAcesos = !pontosAcesos;
  }
  return pontosAcesos ? 0b01000000 : 0;
}

// O visor so e reescrito quando o que ele mostra muda. Antes, cada volta do laco
// mandava os quatro digitos de novo pelo protocolo do TM1637, que e bit a bit -
// trabalho repetido centenas de vezes por segundo para desenhar o mesmo numero.
//
// Com uma ressalva que custou um visor apagado em campo: o TM1637 nao tem como
// ser consultado. Se ele PERDE o quadro - e perde, no instante em que a bobina
// do contator chaveia 220 V a centimetros dos fios de dados -, o cache continua
// achando que o numero esta na tela e nunca mais reescreve. O visor ficava preto
// ate alguem mexer em algo que mudasse o numero. Por isso o quadro e reescrito
// do zero uma vez por segundo, e na hora em que o rele troca de estado.
enum ModoVisor { VISOR_NADA, VISOR_NUMERO, VISOR_LIMPO, VISOR_TRACOS, VISOR_ERRO };
ModoVisor visorModo = VISOR_NADA;
int visorValor = 0;
uint8_t visorPontos = 0;
bool visorZeros = false;
const unsigned long INTERVALO_REESCRITA_VISOR_MS = 1000;
unsigned long ultimaReescritaVisor = 0;

// Esquece o que esta na tela: a proxima escrita manda os quatro digitos de novo,
// junto com o comando de brilho - que e o que acende o display outra vez se ele
// perdeu tambem essa parte.
void forcarReescritaVisor() {
  visorModo = VISOR_NADA;
  ultimaReescritaVisor = millis();
}

void escreverNumero(int valor, uint8_t pontos, bool zerosEsquerda) {
  if (visorModo == VISOR_NUMERO && visorValor == valor &&
      visorPontos == pontos && visorZeros == zerosEsquerda) {
    return;
  }
  display.showNumberDecEx(valor, pontos, zerosEsquerda);
  visorModo = VISOR_NUMERO;
  visorValor = valor;
  visorPontos = pontos;
  visorZeros = zerosEsquerda;
}

void limparVisor() {
  if (visorModo == VISOR_LIMPO) return;
  display.clear();
  visorModo = VISOR_LIMPO;
}

void escreverTracos() {
  if (visorModo == VISOR_TRACOS) return;
  const uint8_t tracos[] = {0x40, 0x40, 0x40, 0x40};  // - - - -
  display.setSegments(tracos);
  visorModo = VISOR_TRACOS;
}

// Sensor com defeito: "E1" (temperatura, DS18B20) ou "E2" (umidade, DHT22), no
// lugar do 0 que aparecia antes. Zero parece leitura, e quem esta na estufa nao
// tinha como saber que o sensor parou. "----" nao serve: ja quer dizer modo de
// configuracao.
void escreverErro(uint8_t codigo) {
  if (visorModo == VISOR_ERRO && visorValor == codigo) return;
  const uint8_t letraE = SEG_A | SEG_D | SEG_E | SEG_F | SEG_G;
  const uint8_t segmentos[] = {0, 0, letraE, display.encodeDigit(codigo)};
  display.setSegments(segmentos);
  visorModo = VISOR_ERRO;
  visorValor = codigo;
}

// Escreve no visor de 4 digitos: temperatura no uso normal, alvo no modo de
// ajuste, PIN no modo de configuracao.
void atualizarDisplay() {
  if (millis() - ultimaReescritaVisor >= INTERVALO_REESCRITA_VISOR_MS) {
    forcarReescritaVisor();
  }

  // No modo de configuracao o visor mostra "----": um estado claramente
  // diferente de uma leitura, sem tentar escrever letras (o display de 7
  // segmentos nao mostra texto legivel). A confirmacao de entrada e o
  // apito + LEDs em entrarModoConfig(); isto so evita achar que travou.
  if (modoConfig) {
    // O PIN ocupa o visor enquanto vale. Os tracos voltam quando ele morre por
    // excesso de erros: um estado visivelmente diferente, que diz "saia e entre
    // de novo no modo de configuracao".
    if (pinConfig >= 0) {
      escreverNumero(pinConfig, 0, true);  // true = zeros a esquerda
    } else {
      escreverTracos();
    }
    return;
  }

  if (modoAjuste) {
    if (millis() - ultimoPiscaAjuste >= intervaloPiscaAjuste) {
      ultimoPiscaAjuste = millis();
      displayAjusteLigado = !displayAjusteLigado;
    }
    if (displayAjusteLigado) {
      escreverNumero(mostrandoUmidade ? umidadeAlvo : temperaturaAlvoF, 0, false);
    } else {
      limparVisor();
    }
    return;
  }

  // Cada lado do visor responde pelo seu sensor: com a umidade fora do ar, a
  // temperatura continua aparecendo, e vice-versa.
  const uint8_t pontos = pontosDoVisor();

  // Antes da primeira leitura (os segundos depois de ligar) nao ha defeito,
  // so falta de numero: o visor fica apagado em vez de acusar erro.
  if (mostrandoUmidade) {
    if (umidadeOk) escreverNumero(umidade, pontos, false);
    else if (umidadeFalhou) escreverErro(2);
    else limparVisor();
    return;
  }
  if (leituraOk) escreverNumero(temperaturaF, pontos, false);
  else if (falhaTempDesdeMs != 0) escreverErro(1);
  else limparVisor();
}
