#pragma once

#include <stddef.h>

#include <stdint.h>

namespace sentinela_radio {

constexpr uint32_t MAGIC = 0x53454E54;  // "SENT"
constexpr uint8_t VERSAO = 1;

enum class Tipo : uint8_t { leitura = 1, comando = 2, confirmacao = 3 };

enum FlagsLeitura : uint16_t {
  leituraOk = 1 << 0,
  umidadeOk = 1 << 1,
  alertaTemperatura = 1 << 2,
  alertaIncendio = 1 << 3,
  sensorTemperaturaMudo = 1 << 4,
  ventoinhaLigada = 1 << 5,
  ventoinhaBloqueada = 1 << 6,
  ventoinhaAtiva = 1 << 7,
  buzzerAtivo = 1 << 8,
  buzzerSilenciado = 1 << 9,
  // A estufa recebe o modo de longo alcance (LR) da Espressif e aceita que o
  // hub mande nele. Firmware antigo nao marca e continua a 1 Mbps.
  longoAlcance = 1 << 10,
};

// No campo `codigo` da confirmacao do hub (anuncio e resposta a leitura):
// "este hub recebe longo alcance". Hub antigo manda 0.
constexpr uint8_t CODIGO_HUB_LONGO_ALCANCE = 0x4C;

enum MascaraComando : uint16_t {
  alterarTemperatura = 1 << 0,
  alterarUmidade = 1 << 1,
  alterarSilencio = 1 << 2,
  alterarBuzzer = 1 << 3,
  alterarTravaVentoinha = 1 << 4,
  alterarVentoinhaAtiva = 1 << 5,
};

#pragma pack(push, 1)
struct Cabecalho {
  uint32_t magic = MAGIC;
  uint8_t versao = VERSAO;
  Tipo tipo = Tipo::leitura;
  uint16_t tamanho = 0;
  uint32_t sequencia = 0;
  uint64_t chipId = 0;
};

struct Leitura {
  Cabecalho cabecalho;
  int16_t temperaturaF = 0;
  int16_t umidade = 0;
  int16_t temperaturaAlvoF = 0;
  int16_t umidadeAlvo = 0;
  uint16_t flags = 0;
  uint32_t ligadoHaSegundos = 0;
  uint32_t segundosTrava = 0;
  uint32_t configRevisao = 0;
  uint32_t crc = 0;
};

struct Comando {
  Cabecalho cabecalho;
  uint32_t idComando = 0;
  uint16_t mascara = 0;
  int16_t temperaturaAlvoF = 0;
  int16_t umidadeAlvo = 0;
  uint8_t silenciar = 0;
  uint8_t buzzerAtivo = 1;
  uint8_t ventoinhaBloqueada = 0;
  uint8_t ventoinhaAtiva = 1;
  int64_t timestampMs = 0;
  uint32_t crc = 0;
};

struct Confirmacao {
  Cabecalho cabecalho;
  uint32_t idComando = 0;
  uint8_t aplicado = 0;
  uint8_t codigo = 0;
  uint32_t crc = 0;
};
#pragma pack(pop)

inline uint32_t crc32(const uint8_t* dados, size_t tamanho) {
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < tamanho; ++i) {
    crc ^= dados[i];
    for (uint8_t bit = 0; bit < 8; ++bit) {
      crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
  }
  return ~crc;
}

template <typename T>
inline void assinar(T& pacote) {
  pacote.cabecalho.tamanho = sizeof(T);
  pacote.crc = 0;
  pacote.crc = crc32(reinterpret_cast<const uint8_t*>(&pacote), sizeof(T));
}

template <typename T>
inline bool valido(const T& pacote, Tipo tipo) {
  if (pacote.cabecalho.magic != MAGIC || pacote.cabecalho.versao != VERSAO ||
      pacote.cabecalho.tipo != tipo || pacote.cabecalho.tamanho != sizeof(T)) {
    return false;
  }
  T copia = pacote;
  const uint32_t recebido = copia.crc;
  copia.crc = 0;
  return recebido == crc32(reinterpret_cast<const uint8_t*>(&copia), sizeof(T));
}

}  // namespace sentinela_radio
