# Firmware do ESP32 — Sentinela Smart

`sentinela_esp32/sentinela_esp32.ino` — controlador local do aparelho, com a
lógica original (DHT22, botões, display, LEDs, buzzer) **mais** a camada de rede
que fala o contrato do app (`docs/CONTRATO_API.md`). O sketch é dividido em
abas por assunto (lista no cabeçalho do `.ino` principal); abra a pasta inteira
na IDE.

`sentinela_esp32/logica_controle.h` — as regras de decisão que são só conta
(alarme, termostato, ventoinha, prazos). `testes/teste_logica_controle.cpp` as
testa no PC; roda no CI:

```
g++ -std=c++17 -Wall -Wextra -Werror -I sentinela_esp32 testes/teste_logica_controle.cpp -o teste && ./teste
```

> ✅ **Validado em hardware** (v1.9.0). O modo de configuração por ponto de
> acesso é a única parte ainda não exercitada num aparelho real.

## Dependências (Arduino IDE → Library Manager)

- **DHT sensor library** (Adafruit)
- **TM1637Display** (Avishay Orpaz)
- **ArduinoJson** v7+ (Benoit Blanchon)

Placa: **ESP32** (instalar o core `esp32` da Espressif).

## Antes de gravar

Preencha no topo do `.ino`:

- `WIFI_SSID` / `WIFI_PASS` — Wi-Fi da propriedade;
- `DEVICE_TOKEN` — **o mesmo** token do app (campo "Chave de acesso") e do
  `ESTUFA_API_TOKEN`. Deixe `""` só para liberar comandos sem token em rede local
  confiável;
- `CLOUD_URL` — URL da nuvem para onde o aparelho empurra as leituras (histórico
  e acesso remoto). Deixe `""` para não empurrar.

O **id do aparelho é gerado automaticamente do chip (MAC)** — único por ESP, sem
configurar nada. Ao ligar, o Serial (115200) mostra o **id** (ex.:
`ESP32_AABBCCA1B2C3`), o **IP** e o **nome local** (ex.:
`sentinela-aabbcca1b2c3.local`). No app, prefira o nome local; se a rede ou o celular
não resolver mDNS, cadastre o IP exibido no Serial.

O nome mDNS funciona somente na mesma rede local e não substitui o acesso pela
nuvem. Ele evita recadastrar a estufa quando o DHCP muda o IP depois de uma
queda de energia. O suporte ESPmDNS já faz parte do core ESP32 da Espressif.

## O que o firmware expõe

| Rota | Função |
|---|---|
| `GET /status` | estado completo (`status` + `config`) — o app usa esta |
| `GET /` e `GET /dados` | formato simples compatível (fallback) |
| `POST /sincronizar` | ajustes com **token** e **Last-Write-Wins** por campo |

Além de servir esses endpoints, o aparelho **empurra a leitura atual para a
nuvem** (`POST CLOUD_URL/leitura`) a cada `PUSH_INTERVAL_MS` e **busca ajustes
feitos de longe** (`GET CLOUD_URL/comandos`) a cada `COMANDOS_INTERVAL_MS` — é
assim que um comando dado pelo app fora da propriedade chega ao equipamento,
já que o aparelho não é alcançável de fora. A nuvem guarda o
estado **por aparelho** (pelo id do MAC): cada estufa no app puxa o `/status` do
seu aparelho, e o simulador continua sendo um aparelho de teste à parte. Quando
o aparelho é desligado, a nuvem para de receber e o app avisa "sem comunicação"
com a última leitura, em vez de fingir que está tudo ativo.

A lógica local continua funcionando **sem Wi-Fi** (edge-first): botões, display,
LEDs e buzzer operam offline; a rede é uma camada adicional.

## Variante com o Sentinela Hub (ESP-NOW)

O mesmo sketch, compilado com a marca `SENTINELA_ESPNOW`, também conversa com o
Hub por ESP-NOW (`espnow.ino`). Sem a marca o binário é o de sempre, sem rádio:
antes era uma pasta copiada inteira (`sentinela_esp32_espnow`), e toda mudança
precisava ser feita duas vezes.

```
arduino-cli compile --fqbn esp32:esp32:esp32 --build-property "compiler.cpp.extra_flags=-DSENTINELA_ESPNOW" firmware/sentinela_esp32
```

Para juntar com o fogo alto, as duas marcas no mesmo `extra_flags`
(`-DSENTINELA_ESPNOW -DSENTINELA_TETO_AJUSTE_F=200`).

- Validado em bancada em 18/12/2026 com o Hub `hub-0.2.0`: as leituras chegam
  ao Hub, e silenciar/reativar o alarme pelo Hub é aplicado.
- Pacotes com versão, sequência e CRC. A criptografia ESP-NOW/LMK ainda deve
  ser ativada no pareamento.
- Sem o Hub e sem Wi-Fi, percorre os canais 1–13. Conectada ao Wi-Fi, fica no
  canal do roteador, e o Hub precisa estar no mesmo canal.
- O callback do rádio só copia o comando; quem aplica é o laço, com as mesmas
  regras de timestamp (LWW) do `/sincronizar`. O controle local nunca depende
  do rádio.
- Para conferir: o `/log` mostra `ESP-NOW iniciado` no boot e
  `ESP-NOW: hub encontrado` quando o Hub responde.

## Mapeamentos e limites (v1)

- **Fahrenheit:** lido direto com `dht.readTemperature(true)`.
- **Teto do ajuste:** 165 °F na versão padrão, 200 °F na de fogo alto
  (`-DSENTINELA_TETO_AJUSTE_F=200`, ver `docs/CONVENCOES.md`). O corte da
  ventoinha acompanha o teto. `tetoAjusteF` informa qual versão está gravada.
- **Incêndio:** o sensor de luz faz o papel de chama (`alertaIncendio` /
  `perigoChama`). `riscoIncendio` também dispara se a temperatura passar de
  175 °F. Quem está diante do aparelho pode confirmar que viu o alerta e calar
  a sirene por 10 minutos; uma nova causa de fogo cancela o silêncio na hora.
- **Umidade:** o `umidadeMeta` é registrado e reportado, mas **não é atuado**
  (não há umidificador). `ventiladorLigado` fica `false` (sem relé).
- **Silenciar tem prazo:** silenciar (pelo botão ou pelo app) cala a sirene por
  **10 minutos**, o mesmo `TEMPO_SILENCIO` do servidor. Passado o prazo, se a
  temperatura ainda estiver fora, ela volta a tocar. Apertar o botão de novo
  reinicia os 10 min — não religa a sirene na hora. No incêndio, isso significa
  que a pessoa presente confirmou que já viu aquela emergência; chama que some
  e reaparece, ou outra causa nova de fogo, volta a tocar imediatamente.
- **Desligar o alarme de temperatura (permanente):** pelo app (menu da estufa →
  Notificações → "Alarme do aparelho") dá para **desligar de vez o buzzer do
  alarme de temperatura** — há produtor que não aguenta o bipe. Vem como comando
  `buzzerAtivo` (LWW, guardado na NVS). **Fogo nunca é afetado:** sensor de chama
  e temperatura de incêndio (>175°F) tocam sempre. E o **push no celular
  continua** — só a sirene física de temperatura fica muda.
- **Acomodação de 5 min:** ao mudar o alvo, o aparelho perdoa por 5 minutos
  **apenas a distância que a mudança criou** (teto de 8°F) — aproximar o alvo
  da leitura atual não perdoa nada. Serve para não alarmar enquanto a estufa
  percorre o caminho até o alvo novo. O tempo veio de medição na estufa real,
  que alcança um alvo 10–15°F acima em menos que isso; precisa ser **igual** ao
  do app e do simulador, senão o app acusa oscilação enquanto o aparelho ainda
  está perdoando. Incêndio nunca é afetado.
- **Leituras inteiras:** temperatura e umidade são arredondadas para número
  inteiro (o display tem 4 dígitos e as casas decimais não agregam).
- **A rede custa tempo do loop:** cada chamada à nuvem (push e busca de
  comandos) é um handshake HTTPS que segura o loop por 1–2 s. Por isso os
  intervalos são largos e a busca de comandos é **pulada enquanto houver
  alarme de incêndio** — em emergência o controle local fica com todo o tempo.
  Se precisar de resposta remota mais rápida, o caminho não é diminuir o
  intervalo, e sim manter a conexão aberta (WebSocket/MQTT).
- **Energia:** `temEnergia` é sempre `true` (falta o sensor de tensão — ver
  `docs/NOTIFICACOES_PUSH.md`).
- **Config persiste** entre reinícios: os ajustes de temperatura/umidade (e os
  timestamps do LWW) ficam na memória não-volátil (NVS/`Preferences`). Uma
  queda de energia não devolve mais o alvo ao padrão no meio de uma estufada.
  O **silêncio do alarme não é guardado** de propósito — depois de um reinício
  o alarme volta a valer.
- **Wi-Fi configurável sem computador:** `WIFI_SSID`/`WIFI_PASS`/`DEVICE_TOKEN`
  no `.ino` são só o valor **de fábrica**. Segurando os **três botões por 3 s** o
  aparelho vira o ponto de acesso `Sentinela-Config` (apita e pisca os LEDs ao
  entrar; visor mostra `----`); pelo
  navegador em `192.168.4.1` dá para trocar rede, senha e chave, que ficam na
  NVS. O modo se fecha sozinho após 5 min sem uso, e **o alarme continua
  funcionando** durante a configuração. Detalhes e limitações em
  `docs/CONFIGURACAO_ESP32.md`.
