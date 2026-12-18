# Sentinela Hub — LilyGO T-Embed CC1101 Plus

Protótipo separado do firmware de produção. Recebe até oito aparelhos por
ESP-NOW, publica a API local usada pelo app, cria a rede de emergência
`Sentinela-Hub` e registra leituras no microSD.

Na versão de diagnóstico `0.1.1`, a montagem do microSD está temporariamente
desativada para isolar a tela preta observada ao iniciar pelo Launcher no
modelo Plus. A tela e a rede são inicializadas antes de qualquer periférico
compartilhado.

## Estado

O código foi preparado para o T-Embed CC1101 Plus, mas **ainda não foi validado
no aparelho físico**. Não grave por cima do Bruce. Exporte `firmware.bin` e
instale como aplicativo separado pelo Launcher.

## Compilar

```powershell
pio run
```

O binário fica em `.pio/build/t_embed_cc1101_plus/firmware.bin`.

Há dois alvos porque o fabricante possui revisões com pinos diferentes:

```powershell
pio run -e t_embed_cc1101_plus
pio run -e t_embed_cc1101_plus_v2
```

O segundo gera
`.pio/build/t_embed_cc1101_plus_v2/firmware.bin` e deve ser usado somente no
T-Embed Plus V2.

## Primeira configuração

Enquanto a tela completa de configuração não está pronta, as credenciais são
lidas do namespace NVS `sent-hub`. Mesmo sem Wi-Fi da casa, o hub cria:

- rede: `Sentinela-Hub`
- senha provisória: `sentinela123`
- endereço: `http://192.168.4.1`

Trocar a senha provisória é obrigatório antes de uso fora da bancada.

## Launcher/Bruce

Use somente o binário de aplicativo gerado pelo PlatformIO. Imagem `factory`,
`merged` ou comando de apagar a flash pode remover Launcher, Bruce e dados.
