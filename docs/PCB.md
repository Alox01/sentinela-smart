# Da placa ilhada para a PCB

## O motivo é medido, não estético

O que falha nesta montagem não é "solda ruim" em geral. É um tipo só: **junta de
superfície** — fio soldado por cima de uma junta que já existia, sem furo
segurando. Ela é fraca por dois motivos somados: o fio fica grudado na
superfície, sem âncora mecânica, e reaquecer estanho velho sem fluxo novo dá uma
liga fosca e quebradiça.

Três ocorrências registradas, em datas diferentes:

| Quando | O que soltou | Como apareceu |
|---|---|---|
| 09/09/2026 | 3V3 → barramento | visor apagado, umidade em 0 e temperatura inválida **juntos** |
| 09/09/2026 | ESP32 → display | só o visor apagado |
| 28/10–03/11/2026 | `D18`, `D19` e o terra do sensor de chama | visor apagando sozinho e sensor de chama oscilando |

**Numa PCB essas juntas deixam de existir**: a trilha de cobre *é* o pulo. O que
sobra para soldar são bornes e barra de pinos, em **furo metalizado**, que prende
mecanicamente além de eletricamente. A solda não some — some a solda frágil.

## Medir antes de abrir o programa

Duas medidas decidem se a placa chega útil ou vira lixo:

1. **Quantos pinos tem o ESP32** — 30 ou 36. Conte, não estime.
2. **A distância entre as duas fileiras**, de centro a centro. As placas de
   desenvolvimento vêm em larguras diferentes (22,86 mm, 25,4 mm e 27,94 mm são
   as comuns), e **o footprint errado é uma placa que não encaixa**. Medir com
   régua sobre os furos da barra fêmea atual resolve.

O passo da barra é 2,54 mm e o dos bornes KRE é 5,08 mm — esses dois já são
conhecidos e não precisam de medição.

## A netlist — as 15 redes

Fonte: `firmware/sentinela_esp32/sentinela_esp32.ino` e o mapa de bornes do
`MONTAGEM_DEFINITIVA.md`. A coluna da direita é só para conferência contra o
aparelho de hoje.

| Rede | Pino | Vai para | Borne hoje |
|---|---|---|---|
| `+5V` | `VIN` | entrada de alimentação, `VCC` do módulo de relé | cima `A` |
| `GND` | `GND` | terra de tudo | cima `C`, `H`, `R`, `B₂` / baixo `C`, `K`, `Z` |
| `+3V3` | `3V3` | display, DHT22, sensor de chama, DS18B20 | baixo `A`, `M`, `R`, `W` |
| `DISP_CLK` | `D18` | `CLK` do display | baixo `F` |
| `DISP_DIO` | `D19` | `DIO` do display | baixo `H` |
| `DHT_DADO` | `D32` | dado do DHT22, com 4,7 kΩ para `+3V3` | baixo `P` |
| `TEMP_DADO` | `D23` | dado do DS18B20, com 4,7 kΩ para `+3V3` | baixo `B₂` |
| `CHAMA_DO` | `D35` | `DO` do sensor de chama, **com 4,7 kΩ para `+3V3`** | baixo `U` |
| `BUZINA` | `D25` | positivo da buzina | cima `F` |
| `LED_ALERTA` | `D26` | LED de alerta, via 220 Ω | cima `M` |
| `LED_UMIDADE` | `D27` | LED de umidade, via 220 Ω | cima `P` |
| `BT_PRETO` | `D13` | botão do buzzer, outro lado em `GND` | cima `U` |
| `BT_VERMELHO` | `D33` | botão vermelho, outro lado em `GND` | cima `W` |
| `BT_VERDE` | `D4` | botão verde, outro lado em `GND` | cima `Z` |
| `RELE_IN` | `D16` | entrada do módulo de relé | *soldado direto hoje* |

Os três botões usam o pull-up **interno** do ESP32 (`INPUT_PULLUP`): não levam
resistor na placa, e o lado livre vai a terra.

**O `D14` não entra.** Ele era o LED de controle de temperatura, que saiu em
09/09/2026; e ele emite pulso PWM durante o boot, o que o desqualifica para
acionar qualquer coisa. O relé está no `D16` justamente porque nasce baixo no
reset.

## O que a PCB ganha que a placa de hoje não tem

| Entra | Por quê |
|---|---|
| **4,7 kΩ em `D35`** | o `GPIO 35` não tem pull-up interno. Cabo do sensor de chama rompido deixa o pino flutuando e o aparelho grita incêndio sem incêndio. Com o resistor, a falha fica silenciosa em vez de falsa |
| **100 nF em cada conector de sensor** | cinco metros de cabo fazem a alimentação balançar na ponta a cada transmissão de Wi-Fi ou toque de buzina |
| **100 µF na entrada de 5 V** | segura a trilha durante o pico de transmissão e no chaveamento do contator |
| **Borne para o módulo de relé** | hoje não sobrou via, e os três fios dele iriam soldados direto. Na PCB é um borne de 3 vias e pronto |
| **Bornes plugáveis no lugar dos KRE** | mesmo passo de 5,08 mm, mesmo furo. A base fica na placa e o plugue sai inteiro: trocar um sensor no meio de uma estufada passa a ser fiar o plugue na bancada, em vez de chave de fenda dentro da caixa |
| **Furos M3 nos quatro cantos** | para os espaçadores de nylon, que é o que mantém a face de cobre longe de tudo |
| **Serigrafia com o nome de cada borne** | `U — botão preto`, `F — CLK`. É a tabela de montagem impressa na própria placa; daqui a dois anos, com a caixa aberta na estufa, ninguém vai procurar documento |

## Regras de desenho com folga larga

Nada aqui chega perto do mínimo de qualquer fábrica — é de propósito, porque
trilha no limite é defeito que só aparece depois de fabricada.

| Parâmetro | Valor |
|---|---|
| Camadas | 2 |
| Espessura | 1,6 mm |
| Acabamento | HASL |
| Trilha de sinal | 0,3 mm |
| Trilha de alimentação | 0,8 mm |
| Isolamento | 0,25 mm |
| Via | 0,6 mm externo / 0,3 mm furo |
| Terra | polígono preenchido nas duas faces |

## O que não vai nesta placa

**Rede de 220 V, nada.** O contator, o fusível e a fiação de força continuam no
setor separado da caixa, atrás da divisória. Desta placa saem **três fios de
baixa tensão** até o módulo de relé, e é só. Misturar os dois numa PCB de
2 camadas exigiria ilha de isolamento fresada e recuo de 6 a 8 mm — trabalho que
não compensa quando o módulo de relé pronto já faz essa separação por dentro.

## O projeto já existe

Está em **`pcb/sentinela/`**, feito no KiCad. Abra `sentinela.kicad_pro`; para
só olhar o desenho elétrico, `esquematico.pdf`.

O esquemático está pronto e conferido — as 17 ligações foram listadas pino a
pino depois de geradas, e o verificador do KiCad não aponta nada. O símbolo e a
pegada do ESP32 foram feitos com as medidas tiradas deste documento: colunas `G`
a `U` dão 15 pinos por fileira, linhas 12 e 22 dão 25,4 mm entre elas.

Falta o posicionamento e o roteamento, que são trabalho de tela. O
`pcb/sentinela/README.md` explica os três passos sem jargão.

## Próximos aparelhos — placa própria com ESP32-S3 e LoRa (dez/2026)

Decisão do produtor (20/12/2026): os **próximos** aparelhos — estufa e Hub —
saem do zero, numa placa própria. A placa acima continua sendo a do aparelho
de hoje (ESP32 DevKit V1 de 30 pinos encaixado). Nada disto está desenhado
ainda; é a direção combinada, para não ser redescoberta.

### Por que mudar o rádio

Medido em 20/12/2026: dentro de casa o Hub ouve a estufa a −88 a −94 dBm pelo
ESP-NOW. Só funciona com o modo de longo alcance, e com pouca margem — e a
umidade da cura come 2,4 GHz. LoRa em 915 MHz tem dezenas de dB a mais de
orçamento. O projeto de rádio (frequência, quadro de 16 bytes, segurança,
etapas) já está em `HUB_LORA.md` e continua valendo.

### O que vai na placa

- **ESP32-S3-WROOM-1U-N16R8** soldado, não DevKit: "1U" tem conector de antena
  externa (u.FL → SMA na caixa); 16 MB de flash e 8 MB de PSRAM dão folga por
  anos (o firmware de hoje já ocupa 90% de 1,3 MB); USB-C direto no S3 para
  gravar e ver o registro, sem conversor.
- **Módulo LoRa SX1262 de 915 MHz** avulso (ex.: Ebyte E22-900M22S), também com
  SMA. **Separado** do ESP32, e não um módulo único ESP32+LoRa: os módulos
  únicos usam quase sempre ESP32-C3, com ~10 a 13 pinos livres — não cabem
  visor, três botões, relés, sensores, buzzer, LEDs e os 6 pinos do LoRa. Peças
  separadas são padrão de mercado, com vários fornecedores, e trocam sozinhas.
- Nunca o chip SX1262 solto: o casamento de antena pede equipamento de RF.
- **Wi-Fi do próprio S3** para nuvem e app; ESP-NOW continua de graça como
  reserva de perto.
- **O Hub novo é a mesma placa**, montada sem relés e sensores e com tela: um
  projeto só para manter.

### Cuidados que mais derrubam placa nova

1. **Área livre nas antenas**: sem cobre, trilha ou plano de terra embaixo ou
   em volta da antena dos módulos. Com 1U e antena externa fica mais fácil.
2. **Alimentação com folga**: LoRa puxa ~120 mA transmitindo e o Wi-Fi tem picos
   de 300 a 500 mA. Regulador de 3,3 V de **pelo menos 600 mA** e capacitores
   junto de cada módulo. O AMS1117 é dor de cabeça aqui.
3. **Proteção**: fusível e TVS na entrada; relé com transistor e diodo, ou
   optoacoplador.
4. **Umidade e calor da estufa**: verniz de proteção (conformal coating), borne
   plugável, caixa vedada fora da câmara quente, prensa-cabos; caixa de metal só
   com a antena para fora.
5. **Gravação e teste**: USB-C, botões de boot e reset acessíveis, pontos de
   teste.
6. **Firmware**: a lógica (`logica_controle.h`), os alarmes, a nuvem e o app
   passam sem mudar; muda o mapa de pinos. O protocolo estufa↔Hub já é próprio
   (`sentinela_radio_protocol.h`) e pode viajar por LoRa sem mudar de formato.

### Durabilidade esperada (uso de ~90 dias por ano, ~2.200 h)

Estimativas de catálogo, não medição:

| Peça | Vida estimada | Observação |
|---|---|---|
| ESP32, visor, botões, buzzer | 10 anos ou mais | Muito abaixo do limite de 85 °C. |
| Flash do ESP32 | 10 anos ou mais | Grava só quando o produtor muda algo. |
| Fonte | 5 a 10 anos | Os capacitores envelhecem com calor. |
| DS18B20 (sonda inox) | muitos anos | Aguenta 125 °C; a cura chega a ~77 °C. |
| **DHT22** | **1 a 3 safras** | Ponto fraco: limite de 80 °C, trabalha quente e úmido e descalibra. Ter reserva e ligar por borne. |
| **Relé da ventoinha** | depende dos acionamentos | 30 a 50 mil com motor. A 10 partidas por hora, ~21.600 por safra (≈2 safras); a 2 por hora, passa de 7 safras. |
| Bateria do Hub | 2 a 3 anos | Envelhece mais rápido sempre em 100% no USB. |

Para o relé durar: folga de corrente, supressor nos contatos, **relé de estado
sólido (SSR)** ou contator acionado pelo relé. Ideia em aberto: o firmware contar
os acionamentos e mostrar no app, para medir o desgaste real. A folga de
liga/desliga escolhida no app (`CONFIGURACOES_APP.md`) é o que mais pesa nessa
conta.

### Ordem combinada

1. **Agora**: comprar um **ESP32 DevKit V1 de 30 pinos** (WROOM-32; serve de
   reserva do aparelho de hoje) e jumpers fêmea-fêmea, e testar o **CC1101 de
   433 MHz** que o produtor já tem (TENSTAR, com SMA). Ligação proposta no
   DevKit, fora dos pinos em uso (4, 13, 16, 18, 19, 23, 25, 26, 27, 32, 33,
   35): SCK 14, MOSI 21, MISO 34, CSN 22, GDO0 39, VCC **só em 3V3**; evitar
   GPIO12. Antena rosqueada **antes** de ligar. É teste de bancada: em 433 MHz
   a lei limita a 10 mW, e a faixa é a mais poluída (`HUB_LORA.md` §1), então
   não é o rádio do produto.
2. **Depois**: duas placas prontas **ESP32-S3 + SX1262 de 915 MHz** (Heltec WiFi
   LoRa 32 V3 ou LilyGO T3-S3) para a caminhada de alcance
   (`HUB_LORA.md`, Etapa 2). É o mesmo chip da placa própria; depois viram Hub
   reserva ou bancada.
3. **Só então** desenhar a placa nova, já sabendo que o rádio resolve.

Ao comprar: anúncio **e** antena dizendo **915 MHz**. Muitas lojas vendem 433 e
868 com o mesmo nome.
