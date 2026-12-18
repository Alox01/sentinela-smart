# Variante Hub ESP-NOW com LilyGO T-Embed CC1101 Plus

Esta é uma variante experimental e separada. Ela não substitui o firmware
normal, a versão Beta do aplicativo nem o Bruce/Launcher do LilyGO.

## Como a comunicação foi dividida

1. O ESP32 da estufa mantém todo o controle de segurança local, sensores,
   alarme e ventoinha. Nada disso depende do Hub.
2. A variante `sentinela_esp32_espnow` também transmite leituras e recebe
   comandos pelo ESP-NOW.
3. O LilyGO recebe até oito estufas, guarda leituras no microSD e oferece uma
   API HTTP local compatível com o aplicativo.
4. O celular pode entrar na rede da casa ou diretamente no ponto de acesso
   `Sentinela-Hub`. Não é necessário entrar nas configurações do roteador nem
   abrir portas fornecidas pela operadora.

## O que já está implementado

- protocolo compacto versionado, com sequência e CRC32;
- descoberta por broadcast e procura de canal quando a estufa perde o Hub;
- leitura de até oito aparelhos;
- rotas locais `/estufas`, `/status` e `/sincronizar`;
- armazenamento de leituras em JSONL no microSD;
- ponto de acesso de emergência do Hub;
- tela básica no LilyGO com estado da rede, SD e quantidade de estufas;
- fluxo “Adicionar pelo Sentinela Hub” no aplicativo;
- várias estufas podem usar o mesmo endereço do Hub, diferenciadas pelo
  `idHardware`.

## Limitações desta primeira versão

- ainda não houve teste nos aparelhos físicos;
- o pareamento seguro e a chave LMK do ESP-NOW ainda precisam ser concluídos;
- a senha provisória do ponto de acesso deve ser alterada antes de uso real;
- a ponte do Hub para a API em nuvem ainda não está ativa. Nesta etapa, o Hub
  fornece acesso local; a variante da estufa preserva o Wi-Fi/nuvem próprios
  da Beta quando estiverem configurados;
- não instalar esta variante em uma estufa de produção antes do teste de
  bancada, especialmente comandos de alarme e ventoinha.

## Bruce e Launcher

Para alternar com o Bruce, instalar somente `sentinela-hub-t-embed.bin` como
aplicativo pelo Launcher. Não usar a imagem `factory`, não apagar a flash e não
gravar a partir do endereço zero, pois essas operações podem remover o
Launcher, Bruce e dados existentes.

## Pastas

- `firmware/sentinela_esp32_espnow`: firmware experimental da estufa;
- `firmware/sentinela_hub_tembed`: projeto PlatformIO do LilyGO;
- `firmware/sentinela_radio_protocol.h`: protocolo compartilhado;
- `estufa_app/lib/features/hub`: descoberta/adicionamento pelo Hub.
