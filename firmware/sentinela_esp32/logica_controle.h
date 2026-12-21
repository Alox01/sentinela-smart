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

// O mesmo termostato com a leitura em decimal, sem arredondar. Liga com
// `temperatura <= alvo - ligaAbaixo`, desliga com `temperatura >= alvo +
// desligaAcima`. E o que o aparelho usa: os dois numeros vem do app.
inline bool termostatoDecimal(bool ligadoAntes, float temperatura, int alvo,
                              float ligaAbaixo, float desligaAcima) {
  bool ligado = ligadoAntes;
  if (temperatura <= alvo - ligaAbaixo) ligado = true;
  if (temperatura >= alvo + desligaAcima) ligado = false;
  return ligado;
}

// Histerese escolhida pelo produtor no app, em passos de 0,5 F. O sensor le de
// 0,45 em 0,45 F (10 bits), entao passo menor seria precisao de enfeite.
// Ligar exige pelo menos 0,5 abaixo do ajuste: com isso a folga entre ligar e
// desligar nunca fica menor que 0,5 F - menos que isso e o rele batendo.
const float HISTERESE_LIGA_MIN_F = 0.5f;
const float HISTERESE_MAX_F = 5.0f;

// Leva ao meio grau mais proximo. Negativo volta negativo e e recusado depois.
inline float arredondarMeioGrau(float valor) {
  if (valor < 0) return -1.0f;
  return (float)(long)(valor * 2.0f + 0.5f) / 2.0f;
}

inline bool histereseValida(float ligaAbaixo, float desligaAcima) {
  return ligaAbaixo >= HISTERESE_LIGA_MIN_F && ligaAbaixo <= HISTERESE_MAX_F &&
         desligaAcima >= 0.0f && desligaAcima <= HISTERESE_MAX_F;
}

// A recuperacao entra com uma queda grande e fica memorizada ate quase o alvo.
// Os limites separados evitam sair depois de recuperar apenas um grau.
inline bool modoRecuperacao(bool ativoAntes, int temperatura, int alvo,
                            int entraAbaixo, int saiAbaixo) {
  if (!ativoAntes && temperatura <= alvo - entraAbaixo) return true;
  if (ativoAntes && temperatura >= alvo - saiAbaixo) return false;
  return ativoAntes;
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

// O DS18B20 que perde a alimentacao por um instante volta com 85 C (185 F) no
// registro, o valor de fabrica dele, e a primeira leitura depois disso devolve
// esse numero como se fosse medida. 185 passa do limite de incendio: sem este
// filtro, um pico do contator viraria sirene de fogo, push e evento no
// relatorio, por uma leitura so.
//
// Desconfia de 185 exato quando ele aparece DO NADA (sem leitura anterior, ou
// vindo de longe). Na segunda seguida, aceita: estufa que chegou mesmo a 185
// tambem passa por aqui, com um atraso de uma leitura (2,5 s). Vindo de perto
// (estufa ja quente, subindo), aceita na hora.
const float VALOR_DE_REINICIO_DS18B20_F = 185.0f;
const int DISTANCIA_SUSPEITA_F = 10;

inline bool descartarComoReinicioDoSensor(float leituraF,
                                          bool haLeituraAnterior,
                                          int anteriorF,
                                          bool anteriorFoiDescartada) {
  float diferenca = leituraF - VALOR_DE_REINICIO_DS18B20_F;
  if (diferenca < -0.01f || diferenca > 0.01f) return false;
  if (anteriorFoiDescartada) return false;
  if (!haLeituraAnterior) return true;
  int distancia = anteriorF - (int)VALOR_DE_REINICIO_DS18B20_F;
  if (distancia < 0) distancia = -distancia;
  return distancia > DISTANCIA_SUSPEITA_F;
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
