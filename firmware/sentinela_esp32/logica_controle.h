// Regras de decisao do firmware que nao dependem de hardware.
//
// Aqui so entra conta: nada de pino, millis(), rede ou NVS. Quem chama passa o
// "agora" e os valores lidos, e recebe a decisao. E isso que deixa o mesmo
// arquivo compilar no ESP32 e no PC - os testes em firmware/testes/ incluem
// este cabecalho direto e rodam no CI, sem placa.
//
// O sketch continua dono do estado (as variaveis globais) e dos efeitos
// (pino, log, visor). Mudou uma regra aqui, mudou no aparelho: nao ha copia.
//
// Tempos em uint32_t de proposito: no ESP32 o millis() e de 32 bits e da a
// volta em ~49 dias. No PC `unsigned long` tem 64 bits e esconderia o
// problema; com uint32_t o teste da volta do relogio vale para a placa.

#pragma once

#include <stdint.h>

namespace logica {

// Desvio que dispara o alarme de temperatura. Acima: MAIS de `margemAcima`.
// Abaixo: `margemAbaixo` ou mais - o "ou mais" e pedido do produtor
// (CONVENCOES.md), e tem de bater com logica.js, storage_policy.js e
// margem_ajuste.dart.
inline bool temperaturaForaDaFaixa(int temperatura, int alvo, int margemAcima,
                                   int margemAbaixo) {
  return temperatura > alvo + margemAcima || temperatura <= alvo - margemAbaixo;
}

// A margem de baixo leva a mesma folga de acomodacao que a de cima ganhou.
// `margemAcimaVigente` ja inclui a folga; `margemAcimaNormal` e sem ela.
inline int margemAbaixoVigente(int margemAbaixoBase, int margemAcimaVigente,
                               int margemAcimaNormal) {
  return margemAbaixoBase + (margemAcimaVigente - margemAcimaNormal);
}

// Limite de incendio por temperatura. Espelha limiteFogo de logica.js e
// limiar_incendio.dart.
inline int limiteFogoF(int alvo) { return alvo > 170 ? alvo + 5 : 175; }

// Termostato com histerese: liga quando cai `ligaAbaixo` do ajuste, desliga
// quando passa `desligaAcima`. Entre os dois, fica como estava.
inline bool termostato(bool ligadoAntes, int temperatura, int alvo,
                       int ligaAbaixo, int desligaAcima) {
  bool ligado = ligadoAntes;
  if (temperatura <= alvo - ligaAbaixo) ligado = true;
  if (temperatura >= alvo + desligaAcima) ligado = false;
  return ligado;
}

// A ventoinha deveria estar girando? Quem pede e o termostato; qualquer uma
// das outras condicoes segura. Nenhuma delas faz girar.
inline bool ventoinhaDesejada(bool termostatoPede, bool travada, bool fogo,
                              bool quenteDemais, bool esperandoAposChama) {
  return termostatoPede && !travada && !fogo && !quenteDemais &&
         !esperandoAposChama;
}

// Ja passaram `duracao` ms desde `inicio`? A subtracao sem sinal acerta mesmo
// quando o relogio deu a volta entre os dois instantes.
inline bool prazoVencido(uint32_t agora, uint32_t inicio, uint32_t duracao) {
  return (uint32_t)(agora - inicio) >= duracao;
}

// Segundos inteiros que faltam para vencer `duracao` desde `inicio`. Zero se
// ja venceu.
inline uint32_t segundosRestantes(uint32_t agora, uint32_t inicio,
                                  uint32_t duracao) {
  uint32_t decorrido = agora - inicio;
  if (decorrido >= duracao) return 0;
  return (duracao - decorrido) / 1000;
}

// O instante `limite` ja chegou? Para prazos guardados como "ate quando" (o
// silencio, a acomodacao). Comparacao com sinal: negativo e futuro.
inline bool instanteChegou(uint32_t agora, uint32_t limite) {
  return (int32_t)(agora - limite) >= 0;
}

// Pedido de travar a ventoinha que ficou preso mais tempo do que a propria
// trava duraria. So vale com relogio de verdade: sem ele o `agora` e o tempo
// desde o boot e nao se compara com o carimbo do app.
const long long RELOGIO_VALIDO_DESDE_MS = 1700000000000LL;

inline bool pedidoDeTravaVelho(long long agoraEpochMs, long long carimboMs,
                               long long duracaoTravaMs) {
  bool relogioValido = agoraEpochMs > RELOGIO_VALIDO_DESDE_MS;
  return relogioValido && agoraEpochMs - carimboMs > duracaoTravaMs;
}

// Nome da fase da cura pelo ajuste.
inline const char* fasePorAlvo(int alvo) {
  if (alvo <= 100) return "1. Amarelacao";
  if (alvo <= 110) return "2. Murchamento";
  if (alvo <= 120) return "3. Fixacao da Cor";
  if (alvo <= 135) return "4. Secagem da Folha";
  if (alvo <= 150) return "5. Secagem do Talo";
  if (alvo <= 165) return "6. ALERTA: ajuste acima do recomendado";
  return "CRITICO: ajuste muito elevado";
}

}  // namespace logica
