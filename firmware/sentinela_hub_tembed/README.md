# Sentinela Hub — LilyGO T-Embed CC1101 Plus

Protótipo separado do firmware de produção. Recebe até oito aparelhos por
ESP-NOW, publica a API local usada pelo app, cria a rede de emergência
`Sentinela-Hub` e registra leituras no microSD.

Na versão atual `0.2.0`, a tela e a rede são inicializadas antes das tarefas de
comunicação. O microSD está habilitado e sua montagem é informada na tela e no
log serial.

## Estado (18/12/2026)

Gravado pelo USB no T-Embed CC1101 Plus **original** (a foto da placa não diz
V2). O Launcher foi removido a pedido do produtor. Funcionando em bancada:
tela, microSD, bateria, rede `Sentinela-Hub`, Wi-Fi da casa, mDNS, recepção
ESP-NOW de uma estufa real e comandos de volta para ela. Detalhes e
diagnóstico em `docs/HUB_TEMBED_ESP_NOW.md`.

**A tela preta era a tabela de partições, não o Launcher.** A LilyGoLib monta
uma partição `ffat` no `instance.begin()`. O `default_16MB.csv` não tem essa
partição, e o aparelho parava logo depois de `boot 0.1.1`. O projeto usa
agora `partitions_ffat.csv`, o mesmo mapa do exemplo oficial do LilyGo. A
tabela gerada é idêntica, byte a byte, à que está gravada no aparelho.

**O “0 estufas” era a economia de energia do Wi-Fi.** Conectado ao roteador,
o rádio dormia entre os beacons e perdia todos os pacotes ESP-NOW.
`iniciarRadio()` chama `WiFi.setSleep(false)`. Não remover.

**Gravação no SD fica fora do callback do rádio.** O cartão divide o
barramento SPI com a tela; gravar na tarefa do Wi-Fi disputava com o LVGL. O
callback só marca `gravarSdPendente`, e `responderLeituras()`, no loop, grava.

**Log serial (115200):** `[hub] boot hub-0.2.0`, `ESP-NOW: iniciado`,
`microSD: montado`, `mDNS: sentinela-hub.local`, `bateria: ...` e, a cada
pacote novo, `radio: N pacotes (M invalidos), ultimo ... de MAC, RSSI`.

O namespace NVS `sent-hub` é criado automaticamente no primeiro boot.

## Telas e botões (hub-0.3.0, 20/12/2026)

Tema escuro. **Girar a roda** troca de tela (horário avança e aumenta os
números). **Apertar a roda** abre os
comandos da estufa (nas telas de Sinal e Leituras): mudar a temperatura (ajuste) ou a
umidade (gira o número, aperta para enviar), silenciar ou tirar o silêncio,
desligar ou ligar a ventoinha, voltar. Clique curto no botão de cima volta
um nível (número → menu → tela → início). O menu
fecha sozinho em 20 s sem mexer. Na tela inicial, apertar abre as opções do Hub (ver abaixo). Para cada estufa ouvida há duas telas, depois da inicial:

| Tela | O que mostra |
|---|---|
| Início | Estufas ouvidas, temperatura e umidade de cada uma, Wi-Fi, IP, SD |
| Sinal | Sinal médio da estufa em dBm, Ótimo/Bom/Fraco/Ruim, barra, quantas das últimas 10 perguntas ela respondeu |
| Leituras | Temperatura, ajuste, umidade, ventoinha, alarmes e os últimos comandos vindos do app |

Na tela de sinal o Hub manda à estufa, a cada 1,5 s, um comando vazio
(máscara 0): ela não muda nada e só responde. Assim a medida acompanha quem
anda com o Hub procurando o lugar, em vez de esperar a leitura de 10 em 10 s.
Bom é acima de −78 dBm com 9 de 10 respostas.

**Botão de cima** (GPIO6, o único além da roda): clique curto volta; segurar 2 s e soltar desliga (sono profundo, tela
e rádio desligados); apertar de novo liga. **Reset** reinicia. Bateria no
canto: só ícone e porcentagem na bateria; no USB, o símbolo do USB e a carga.

### Desligar o ESP-NOW para carregar (hub-0.3.3, 22/12/2026)

Na tela inicial: apertar a roda, girar até "Desligar ESP-NOW", apertar. O menu
abre no "Voltar" para dois apertos seguidos não desligarem o Hub sem querer.
Para religar, apertar a roda duas vezes: o Hub reinicia. A escolha não é
gravada, então qualquer reinício volta com o rádio ligado.

Desliga o Wi-Fi inteiro, baixa o brilho e põe a CPU em 80 MHz, porque só o
ESP-NOW não economiza nada. Consumo medido na placa, rodando só na bateria:

| Situação | mA |
|---|---|
| Tudo ligado | 243 |
| Sem ESP-NOW | 242 |
| Sem Wi-Fi | 162 |
| Sem Wi-Fi, brilho 3 de 16 | 96 |
| Idem, CPU a 80 MHz | 84 |

O carregador informa limite de entrada de 550 mA (o pino ILIM da placa está
ativo) e carga de 640 mA: Hub e bateria dividem a mesma entrada, e o que o Hub
deixa de gastar sobra para a carga. O ganho de tempo ainda **não foi medido**
com a bateria baixa; perto de cheia a corrente não muda.

Enquanto está desligado o Hub não ouve as estufas, não atende o aplicativo e
não envia nada.

**Porcentagem da bateria (corrigida no hub-0.3.4, 22/12/2026):** com a carga
completa o visor marcava 60%. O medidor BQ27220 estava na capacidade de fábrica,
3000 mAh, e a bateria tem 1300. A LilyGoLib ajusta uma vez, anota na NVS e não
confere de novo. `conferirMedidorBateria()` confere a cada boot e corrige; no
log, `medidor da bateria: 3000 -> 1300 mAh (ok)`. O raio agora some quando a
carga termina.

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

Mesmo sem Wi-Fi da casa, o hub cria:

- rede: `Sentinela-Hub`
- senha provisória: `sentinela123`
- endereço: `http://192.168.4.1`

Nessa rede, abra `http://192.168.4.1` no navegador, escolha o Wi-Fi da casa na
lista e digite a senha. O hub grava no NVS `sent-hub` e reinicia. Depois disso
ele atende também por `http://sentinela-hub.local` na rede da casa, e o IP
aparece no rodapé da tela. O botão “Esquecer Wi-Fi da casa” da mesma página apaga a rede.

Entrar no Wi-Fi da casa é o que coloca o hub no mesmo canal das estufas. Os
dados das estufas continuam vindo pelo ESP-NOW, não pelo roteador.

Trocar a senha provisória é obrigatório antes de uso fora da bancada.

## Gravar pelo USB

Sem Launcher, grave tudo de uma vez (bootloader, partições e app):

```powershell
pio run -e t_embed_cc1101_plus -t upload
```

Ou, sem PlatformIO, a imagem completa em `0x0`:
`.pio/build/t_embed_cc1101_plus/firmware.factory.bin`.

Gravar por cima de outro firmware que use `default_16MB.csv` volta a tela
preta. A tabela precisa ter a partição `ffat`.
