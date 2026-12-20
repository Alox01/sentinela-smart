# Versões do Sentinela Smart

Cada versão tem uma branch no GitHub (`Alox01/sentinela-smart`) e, quando sai
pronta, uma Release com o firmware (`.bin`) e o app (`.apk`) anexados. No
computador, os mesmos arquivos ficam em `versoes/`, na raiz do projeto. Essa
pasta fica fora do git: o GitHub recebe os arquivos pela Release.

| Versão | Branch | O que é |
|---|---|---|
| Estável | `versao/estavel` | A testada. Hoje é o código de 07/12/2026 (commit `324a836`), ajuste até 165 °F, sem Hub. |
| Beta | `versao/beta` | Tudo o que é novo, ainda não provado numa estufa curando. Ajuste até 165 °F, com o rádio do Hub. |
| Fogo alto | (sai da Beta) | O mesmo código da Beta, compilado para aceitar ajuste até 200 °F. Não tem branch própria: muda só a compilação. |
| Pessoal | `versao/pessoal` | Ponto de partida para mudanças do dono do projeto. Começa igual à Beta. |

O rádio do Hub (ESP-NOW) vem ligado em todas as versões a partir da Beta de
19/12/2026. Não há mais pasta nem branch separada para ele.

## Como uma versão sobe

1. Toda mudança nova entra na Beta.
2. Depois de funcionar numa estufa de verdade, a Beta passa para a Estável:
   `versao/estavel` avança até o commit aprovado, e sai uma Release nova.

## Como gerar os arquivos

Firmware (de `firmware/sentinela_esp32`, ver `firmware/README.md`):

- padrão (165 °F): `arduino-cli compile --fqbn esp32:esp32:esp32 firmware/sentinela_esp32`
- fogo alto: o mesmo, mais
  `--build-property "compiler.cpp.extra_flags=-DSENTINELA_TETO_AJUSTE_F=200"`

App (de `estufa_app`):

- padrão: `flutter build apk --release --split-per-abi --dart-define=CLOUD_API_URL=https://estufa-server.onrender.com`
- fogo alto: o mesmo, mais `--dart-define=TETO_AJUSTE_F=200`

Firmware e app do fogo alto andam juntos: com o app padrão, o celular não deixa
passar de 165; com o firmware padrão, o aparelho corta o ajuste em 165.
