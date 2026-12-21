// Testes das regras de firmware/sentinela_esp32/logica_controle.h, no PC.
//
// Sem biblioteca de teste: um arquivo, um main, g++ e pronto. Roda no CI
// (job "Firmware (regras)") e em qualquer maquina com g++:
//
//   g++ -std=c++17 -Wall -Wextra -Werror -I firmware/sentinela_esp32
//       firmware/testes/teste_logica_controle.cpp -o teste && ./teste
//
// (e uma linha so; quebrei sem barra porque barra no fim de comentario vira
// aviso, e aqui aviso e erro)
//
// Os numeros vem das regras do dominio (docs/CONVENCOES.md), nao do codigo:
// se um teste daqui quebrar, a pergunta e se a regra mudou de proposito.

#include <cstdio>
#include <cstring>

#include "logica_controle.h"

using namespace logica;

static int falhas = 0;
static int checagens = 0;

#define CONFERE(cond)                                              \
  do {                                                             \
    checagens++;                                                   \
    if (!(cond)) {                                                 \
      falhas++;                                                    \
      std::printf("FALHOU %s:%d  %s\n", __FILE__, __LINE__, #cond); \
    }                                                              \
  } while (0)

#define CONFERE_IGUAL(obtido, esperado)                                 \
  do {                                                                  \
    checagens++;                                                        \
    long long o_ = (long long)(obtido), e_ = (long long)(esperado);     \
    if (o_ != e_) {                                                     \
      falhas++;                                                         \
      std::printf("FALHOU %s:%d  %s = %lld, esperado %lld\n", __FILE__, \
                  __LINE__, #obtido, o_, e_);                           \
    }                                                                   \
  } while (0)

// Margens de fabrica do sketch: 8 F acima, 5 F abaixo.
static const int ACIMA = 8;
static const int ABAIXO = 5;

static void alarmeDeTemperatura() {
  // Acima: so MAIS de 8 dispara.
  CONFERE(!temperaturaForaDaFaixa(108, 100, ACIMA, ABAIXO));
  CONFERE(temperaturaForaDaFaixa(109, 100, ACIMA, ABAIXO));
  // Abaixo: 5 exatos ja dispara ("Sim, ja com 5").
  CONFERE(!temperaturaForaDaFaixa(96, 100, ACIMA, ABAIXO));
  CONFERE(temperaturaForaDaFaixa(95, 100, ACIMA, ABAIXO));
  CONFERE(temperaturaForaDaFaixa(80, 100, ACIMA, ABAIXO));
  // No ajuste, quieto.
  CONFERE(!temperaturaForaDaFaixa(100, 100, ACIMA, ABAIXO));
}

static void folgaDaAcomodacao() {
  // Sem folga, a margem de baixo e a de fabrica.
  CONFERE_IGUAL(margemAbaixoVigente(ABAIXO, ACIMA, ACIMA), 5);
  // Folga de 4 na de cima vale tambem na de baixo.
  CONFERE_IGUAL(margemAbaixoVigente(ABAIXO, ACIMA + 4, ACIMA), 9);
  // Com essa folga, 95 ja nao alarma; 91 sim.
  int abaixo = margemAbaixoVigente(ABAIXO, ACIMA + 4, ACIMA);
  CONFERE(!temperaturaForaDaFaixa(95, 100, ACIMA + 4, abaixo));
  CONFERE(temperaturaForaDaFaixa(91, 100, ACIMA + 4, abaixo));
}

static void limiteDeIncendio() {
  // Ate 170 de ajuste, fogo e acima de 175 fixo.
  CONFERE_IGUAL(limiteFogoF(76), 175);
  CONFERE_IGUAL(limiteFogoF(165), 175);
  CONFERE_IGUAL(limiteFogoF(170), 175);
  // Acima disso acompanha o ajuste, 5 F de folga (igual a logica.js).
  CONFERE_IGUAL(limiteFogoF(171), 176);
  CONFERE_IGUAL(limiteFogoF(172), 177);
}

// Versao pessoal: liga 0,5 abaixo, desliga no ajuste, sem arredondar.
static void termostatoDecimalPessoal() {
  const float LIGA = 0.5f, DESLIGA = 0.0f;
  // Desligado: 109,6 ainda nao liga; 109,5 liga.
  CONFERE(!termostatoDecimal(false, 109.6f, 110, LIGA, DESLIGA));
  CONFERE(termostatoDecimal(false, 109.5f, 110, LIGA, DESLIGA));
  // Ligado: segue ate 109,9 e para em 110,0.
  CONFERE(termostatoDecimal(true, 109.9f, 110, LIGA, DESLIGA));
  CONFERE(!termostatoDecimal(true, 110.0f, 110, LIGA, DESLIGA));
  // Na folga, mantem o que estava.
  CONFERE(termostatoDecimal(true, 109.7f, 110, LIGA, DESLIGA));
  CONFERE(!termostatoDecimal(false, 109.7f, 110, LIGA, DESLIGA));
}

static void histereseDoTermostato() {
  const int LIGA = 1, DESLIGA = 1;
  // Desligado: liga ao perder 1 F.
  CONFERE(termostato(false, 99, 100, LIGA, DESLIGA));
  CONFERE(!termostato(false, 100, 100, LIGA, DESLIGA));
  // Ligado: segue ligado ate passar 1 F do ajuste.
  CONFERE(termostato(true, 99, 100, LIGA, DESLIGA));
  CONFERE(termostato(true, 100, 100, LIGA, DESLIGA));
  CONFERE(!termostato(true, 101, 100, LIGA, DESLIGA));
  // Na faixa morta, mantem o que estava - nos dois sentidos.
  CONFERE(!termostato(false, 100, 100, LIGA, DESLIGA));
  CONFERE(termostato(true, 99, 100, LIGA, DESLIGA));
}

static void histereseEmDecimal() {
  // Padrao de fabrica: ajuste 110, liga em 109,5 e desliga em 110,5.
  CONFERE(termostatoDecimal(false, 109.5f, 110, 0.5f, 0.5f));
  CONFERE(!termostatoDecimal(false, 109.9f, 110, 0.5f, 0.5f));
  CONFERE(termostatoDecimal(true, 110.4f, 110, 0.5f, 0.5f));
  CONFERE(!termostatoDecimal(true, 110.5f, 110, 0.5f, 0.5f));
  // Escolha do produtor: liga 2 abaixo, desliga no ajuste.
  CONFERE(!termostatoDecimal(false, 108.5f, 110, 2.0f, 0.0f));
  CONFERE(termostatoDecimal(false, 108.0f, 110, 2.0f, 0.0f));
  CONFERE(termostatoDecimal(true, 109.9f, 110, 2.0f, 0.0f));
  CONFERE(!termostatoDecimal(true, 110.0f, 110, 2.0f, 0.0f));
}

static void limitesDaHistereseDoApp() {
  // Passos de 0,5: o que vier no meio e levado ao mais proximo.
  CONFERE(arredondarMeioGrau(0.5f) == 0.5f);
  CONFERE(arredondarMeioGrau(1.2f) == 1.0f);
  CONFERE(arredondarMeioGrau(1.3f) == 1.5f);
  CONFERE(arredondarMeioGrau(0.0f) == 0.0f);
  CONFERE(arredondarMeioGrau(-0.5f) < 0);
  // Ligar precisa de pelo menos 0,5 abaixo; desligar pode ser no ajuste.
  CONFERE(histereseValida(0.5f, 0.0f));
  CONFERE(histereseValida(5.0f, 5.0f));
  CONFERE(!histereseValida(0.0f, 1.0f));
  CONFERE(!histereseValida(5.5f, 0.5f));
  CONFERE(!histereseValida(1.0f, 5.5f));
  CONFERE(!histereseValida(1.0f, -1.0f));
}

static void recuperacaoTermicaMemorizada() {
  const int ENTRA = 20, SAI = 1;
  CONFERE(!modoRecuperacao(false, 81, 100, ENTRA, SAI));
  CONFERE(modoRecuperacao(false, 80, 100, ENTRA, SAI));
  // Nao sai ao recuperar so um grau; permanece ate alvo - 1.
  CONFERE(modoRecuperacao(true, 81, 100, ENTRA, SAI));
  CONFERE(modoRecuperacao(true, 98, 100, ENTRA, SAI));
  CONFERE(!modoRecuperacao(true, 99, 100, ENTRA, SAI));
}

static void decisaoDaVentoinha() {
  // Termostato pede e nada segura: gira.
  CONFERE(ventoinhaDesejada(true, false, false, false, false));
  // Termostato nao pede: nada faz girar.
  CONFERE(!ventoinhaDesejada(false, false, false, false, false));
  // Cada uma das retencoes, sozinha, segura.
  CONFERE(!ventoinhaDesejada(true, true, false, false, false));   // trava
  CONFERE(!ventoinhaDesejada(true, false, true, false, false));   // fogo
  CONFERE(!ventoinhaDesejada(true, false, false, true, false));   // 165 F
  CONFERE(!ventoinhaDesejada(true, false, false, false, true));   // pos-chama
}

static void prazosEVoltaDoRelogio() {
  const uint32_t CINCO_MIN = 5UL * 60UL * 1000UL;
  // Prazo comum.
  CONFERE(!prazoVencido(1000 + CINCO_MIN - 1, 1000, CINCO_MIN));
  CONFERE(prazoVencido(1000 + CINCO_MIN, 1000, CINCO_MIN));
  CONFERE_IGUAL(segundosRestantes(1000, 1000, CINCO_MIN), 300);
  CONFERE_IGUAL(segundosRestantes(1000 + 1500, 1000, CINCO_MIN), 298);
  CONFERE_IGUAL(segundosRestantes(1000 + CINCO_MIN, 1000, CINCO_MIN), 0);

  // Trava posta 1 min antes do millis() dar a volta (~49 dias ligado).
  uint32_t inicio = 0xFFFFFFFFu - 60000u;
  uint32_t doisMinDepois = inicio + 120000u;  // ja deu a volta
  CONFERE(doisMinDepois < inicio);
  CONFERE(!prazoVencido(doisMinDepois, inicio, CINCO_MIN));
  CONFERE_IGUAL(segundosRestantes(doisMinDepois, inicio, CINCO_MIN), 180);
  CONFERE(prazoVencido(inicio + CINCO_MIN, inicio, CINCO_MIN));

  // "Ate quando": silencio que vence logo depois da volta.
  uint32_t limite = 0xFFFFFFFFu - 1000u + 5000u;  // ja e pequeno
  CONFERE(!instanteChegou(0xFFFFFFFFu - 1000u, limite));
  CONFERE(instanteChegou(limite, limite));
  CONFERE(instanteChegou(limite + 1, limite));
}

static void pedidoDeTravaAtrasado() {
  const long long CINCO_MIN = 5LL * 60 * 1000;
  const long long AGORA = 1765000000000LL;  // dezembro de 2025, relogio valido
  // Chegou na hora: vale.
  CONFERE(!pedidoDeTravaVelho(AGORA, AGORA - 1000, CINCO_MIN));
  CONFERE(!pedidoDeTravaVelho(AGORA, AGORA - CINCO_MIN, CINCO_MIN));
  // Ficou preso mais que a trava duraria: ignora.
  CONFERE(pedidoDeTravaVelho(AGORA, AGORA - CINCO_MIN - 1, CINCO_MIN));
  // Sem relogio (agora = tempo desde o boot): nunca da para dizer que e velho.
  CONFERE(!pedidoDeTravaVelho(90000, AGORA - 3600000, CINCO_MIN));
}

static void reinicioDoSensorDeTemperatura() {
  // 185 F do nada: estufa a 120, sensor reiniciou. Descarta.
  CONFERE(descartarComoReinicioDoSensor(185.0f, true, 120, false));
  // Logo depois de ligar, sem leitura anterior: tambem desconfia.
  CONFERE(descartarComoReinicioDoSensor(185.0f, false, 0, false));
  // Segunda seguida: aceita - pode ser a estufa mesmo.
  CONFERE(!descartarComoReinicioDoSensor(185.0f, true, 120, true));
  // Vindo de perto (estufa subindo, 178 -> 185): aceita na hora.
  CONFERE(!descartarComoReinicioDoSensor(185.0f, true, 178, false));
  CONFERE(!descartarComoReinicioDoSensor(185.0f, true, 175, false));
  CONFERE(descartarComoReinicioDoSensor(185.0f, true, 174, false));
  // Qualquer outro numero passa direto, inclusive 184,9 e 185,2.
  CONFERE(!descartarComoReinicioDoSensor(120.0f, true, 120, false));
  CONFERE(!descartarComoReinicioDoSensor(184.9f, true, 120, false));
  CONFERE(!descartarComoReinicioDoSensor(185.2f, true, 120, false));
  // O valor sai da conta da biblioteca (raw * 0,0140625 + 32); 85 C da 185 exato.
  CONFERE(descartarComoReinicioDoSensor(10880 * 0.0140625f + 32.0f, true, 120,
                                        false));
}

static void fasesDaCura() {
  CONFERE(std::strcmp(fasePorAlvo(100), "1. Amarelacao") == 0);
  CONFERE(std::strcmp(fasePorAlvo(101), "2. Murchamento") == 0);
  CONFERE(std::strcmp(fasePorAlvo(120), "3. Fixacao da Cor") == 0);
  CONFERE(std::strcmp(fasePorAlvo(135), "4. Secagem da Folha") == 0);
  CONFERE(std::strcmp(fasePorAlvo(150), "5. Secagem do Talo") == 0);
  CONFERE(std::strcmp(fasePorAlvo(165),
                      "6. ALERTA: ajuste acima do recomendado") == 0);
  CONFERE(std::strcmp(fasePorAlvo(166), "CRITICO: ajuste muito elevado") == 0);
}

int main() {
  alarmeDeTemperatura();
  folgaDaAcomodacao();
  limiteDeIncendio();
  histereseDoTermostato();
  termostatoDecimalPessoal();
  histereseEmDecimal();
  limitesDaHistereseDoApp();
  recuperacaoTermicaMemorizada();
  decisaoDaVentoinha();
  prazosEVoltaDoRelogio();
  pedidoDeTravaAtrasado();
  reinicioDoSensorDeTemperatura();
  fasesDaCura();

  if (falhas) {
    std::printf("%d de %d checagens falharam\n", falhas, checagens);
    return 1;
  }
  std::printf("ok: %d checagens\n", checagens);
  return 0;
}
