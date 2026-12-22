# Histórico do firmware

Este registro morava no topo de `sentinela_esp32.ino`, com uma entrada por
versão. Eram 94 linhas antes da primeira linha de código, lidas por quem abria o
arquivo para achar uma função — e o `git log` já conta o *quando*. Saiu de lá e
veio para cá.

O que ele guarda e o código não guarda é o **motivo medido em campo**: por que a
janela de acomodação é de 5 minutos e não 20, por que o limite de incêndio segue
o ajuste, por que a chave nunca é trocada sozinha. Cada uma dessas foi uma
estufa real se comportando diferente do esperado. Apagar isso obrigaria a
redescobrir na próxima estufada.

## A numeração reiniciou

Em **04/08/2026** o firmware voltou para **1.0**, por decisão do produtor. Tudo
o que está listado abaixo é numeração de bancada — 25 versões contando cada
experimento, que ninguém além de nós viu rodar. A numeração de agora é a do
produto e começa quando o aparelho está pronto para ser usado de verdade.

Uma consequência prática: **o número não sobe sozinho a cada mudança de
comportamento.** Ele passou a significar *o que está na mão de alguém*, e não *o
que mudou no código* — que o `git log` já conta. Quem mexer no firmware **não
incrementa** `VERSAO_FIRMWARE`; o produtor avisa quando muda.

Por isso este arquivo para aqui. O que vier depois de 1.0 é histórico de
produto, e as entradas abaixo continuam valendo pelo **motivo**, não pelo
número: cada uma foi uma estufa real se comportando diferente do esperado.

## Depois do 1.0, por motivo

### 22/12/2026 — Hub marcava 60% com a bateria cheia (hub-0.3.4)

O medidor da bateria estava configurado para 3000 mAh (padrão de fábrica) e a
bateria tem 1300: 1792 de 3000 dava 60%. A biblioteca da placa só tenta ajustar
uma vez. O Hub passou a conferir a capacidade a cada boot; na placa foi a 100%.

### 22/12/2026 — Hub: desligar o rádio para carregar (hub-0.3.3)

Pedido: desligar o ESP-NOW para carregar mais rápido. Medido antes de fazer, só
o ESP-NOW economizava 1 mA de 243; quem gasta é o receptor do Wi-Fi e a tela. A
opção desliga o Wi-Fi inteiro, baixa o brilho e a CPU: 84 mA. Religar reinicia o
Hub, e a escolha não é gravada, para ele não ficar surdo por esquecimento.
Tabela e limites em `firmware/sentinela_hub_tembed/README.md`.

### 21/12/2026 — o modo de configuração parou de criar a rede

Achado em campo: segurar verde + vermelho entrava no modo de configuração (visor
e apito normais), mas a rede `Sentinela-Config` não aparecia no celular. Sem ela
não há como trocar o Wi-Fi nem gravar firmware sem cabo.

A causa era o longo alcance de 20/12. `esp_wifi_set_protocol(WIFI_IF_STA, … LR)`
fica guardado na memória do Wi-Fi do núcleo Arduino e volta em todo boot — e
passa a valer também para o ponto de acesso. O AP sobe em LR, `softAP()` devolve
`true`, e nenhum celular ou PC enxerga a rede. Medido no próprio aparelho, com
um firmware de teste que entrava no modo pelo cabo: protocolo do AP `0xf` (com
LR) e rede invisível; fixando 11b/g/n antes do `softAP()`, `0x7` e a rede
aparece em todas as buscas. Reiniciar direto no modo de configuração, sem
ESP-NOW, **não** resolvia — a escolha volta da memória.

Correção: o modo de configuração fixa o AP em 11b/g/n antes de abri-lo. O Hub
(hub-0.3.2) ganhou a mesma linha antes da rede `Sentinela-Hub`. De quebra, o
ESP-NOW passou a ser desligado antes de desmontar o Wi-Fi (`pararEspNow`): sem
isso, o `esp_wifi_deinit()` o desfazia por baixo e cada envio seguinte falhava
com `esp now not init`. Falha do `softAP()` agora fica no registro.

O primeiro teste, num LilyGO de bancada, não reproduziu: o programa de teste
usava `WiFi.persistent(false)`, que não guarda nada na memória — justamente o que
causava a falha. Lição: diagnóstico de rádio se faz no aparelho que falhou, com
o firmware dele.

### 21/12/2026 — liga e desliga da ventoinha escolhidos pelo produtor

Pedido do produtor: cada um cura de um jeito, e a histerese fixa não servia a
todos. O aparelho passou a guardar `ventoinhaConfig` na memória (NVS):
`ligaAbaixo` (0,5 a 5 °F abaixo do ajuste), `desligaAcima` (0 a 5 °F acima) e
`recuperacao` (liga ou desliga o ciclo de recuperação). Passos de 0,5 °F porque
o DS18B20 lê de 0,45 em 0,45 °F; ligar exige pelo menos 0,5 abaixo, então a
folga nunca fica abaixo de 0,5 °F — menos que isso é o relé batendo. Valor fora
da regra recusa o pacote inteiro.

O termostato passou a comparar a **leitura com decimal**, sem arredondar. O
padrão de fábrica (0,5 abaixo e 0,5 acima) liga e desliga nos mesmos pontos que
a conta antiga em inteiro dava com o arredondamento, então nada muda até o
produtor mexer. A versão pessoal tem padrão próprio: desliga no ajuste (0,0
acima). O aparelho relata o padrão em `ventoinhaConfigPadrao`, e o botão Padrão
do app usa esse valor — cada aparelho volta ao da sua versão. Custou 1,9 KB de
flash (de 89% para 90%). Pelo Hub não vai: o pacote de rádio não tem o campo.

### 20/12/2026 — longo alcance do ESP-NOW com o Hub

Medido em campo: a um metro o Hub ouvia a estufa a −50 a −60 dBm; dentro de
casa, a −90, e perdia a maior parte das leituras. As antenas estavam boas, as
paredes comiam a margem. O modo de longo alcance da Espressif (LR, 250 kbps)
aguenta uns 6 a 8 dB a mais. Os dois lados recebem LR junto com 11b/g/n, o que
o roteador nem percebe, e só **enviam** em LR para quem anunciou que recebe:
a estufa liga `FlagsLeitura::longoAlcance` nas leituras, o Hub responde com o
código `CODIGO_HUB_LONGO_ALCANCE`. Aparelho antigo continua a 1 Mbps, e o
anúncio do Hub em broadcast fica a 1 Mbps para todo mundo achar.

Armadilha: ligar o LR com o Hub já na rede de casa derrubava o Hub do roteador
de vez. O protocolo tem de ser definido **antes** de entrar na rede; a estufa
faz isso no `iniciarEspNow` e fica uns 2 s fora do Wi-Fi no boot. Com os dois
em LR, 7 de 7 leituras em 70 s chegaram a −88 a −91 dBm, onde antes passavam
dois minutos sem nenhuma.

### 20/12/2026 — leitura nova logo depois de um comando do Hub

A estufa aplicava o comando do Hub na hora, mas só relatava no ritmo de 10 s, e
no app o ajuste parecia voltar atrás até a leitura seguinte. Agora ela manda
uma leitura assim que aplica. Do lado do app, uma leitura velha servida pelo
Hub (cinza) passou a contar como estufa sem resposta — antes ela congelava a
tela e calava o "sem comunicação".

### 19/12/2026 — o rádio do Hub em todas as versões

O ESP-NOW morava numa cópia inteira do sketch, e toda mudança era feita duas
vezes. Foi para `espnow.ino`, dentro do sketch principal. Custa uns 12 KB e só
escuta quando há Hub por perto, então passou a vir ligado em todas as versões;
`-DSENTINELA_SEM_ESPNOW` compila sem ele.

### 19/12/2026 — o visor apaga um instante ao entrar no ajuste

O modo de ajuste começava com o ajuste aceso por 400 ms, e como ele costuma
estar a um ou dois graus da leitura, por meio segundo nada parecia mudar e o
toque parecia perdido. Começa agora com 120 ms apagado.

### 17/12/2026 — recuperação após resfriamento forte

Quando a estufa cai 20 °F abaixo do ajuste, a ventoinha entra num ciclo de 5
min ligada e 2 min parada, e o modo fica memorizado até a temperatura voltar a
1 °F do ajuste — sem a memória ele sairia ao recuperar um grau. Trava manual,
chama, sensor mudo e o teto continuam mandando. Desde 21/12 o produtor pode
desligá-la pelo app. No mesmo dia a histerese normal caiu de 2 °F para 1 °F
abaixo do ajuste para religar.

### 16/12/2026 — alarme e ventoinha desligados de vez, pelo app

Segurar o botão por 3 s, no aparelho ou no app, desliga o alarme de
temperatura (`buzzerAtivo`) ou a ventoinha (`ventoinhaAtiva`) até alguém
religar, e o estado sobrevive ao reinício. O toque curto continua temporário
(10 min de silêncio, 5 min de trava). O fogo nunca é calado.

### 07/12/2026 — versão de fogo alto, ajuste até 200 °F

Pedido do produtor: há quem trabalhe com o ajuste até 200 °F. Para vender a
esse produtor existe uma segunda versão, compilada com
`-DSENTINELA_TETO_AJUSTE_F=200`, em que os botões e a nuvem aceitam até 200. O
corte da ventoinha, que era 165 fixo, passou a acompanhar o teto, porque com
o corte em 165 o ajuste alto nunca seria alcançado. Na versão padrão nada
muda: teto e corte continuam em 165. O aparelho passou a informar o teto em
`tetoAjusteF`. O app correspondente pede confirmação ao passar de 165.

### 07/12/2026 — 185 °F do nada não é fogo

Achado na revisão do firmware inteiro, não em campo. O DS18B20 que perde a
alimentação por um instante volta com **85 °C (185 °F)** no registro — o valor
de fábrica dele — e a primeira leitura depois disso devolve esse número como
medida. 185 passa do limite de incêndio: um pico do contator viraria sirene
contínua, push de "Risco de incêndio" e evento de fogo no relatório, por uma
leitura só.

Agora **185 exato vindo do nada** (sem leitura anterior, ou com a anterior a
mais de 10 °F) é descartado, e o aparelho reaplica a resolução de 10 bits, que o
sensor perde ao reiniciar. A leitura descartada não conta como boa nem como
falha. **Na segunda seguida, aceita**: estufa que chegou mesmo a 185 passa,
com 2,5 s de atraso. Vindo de perto (estufa já quente, subindo), aceita na
hora. A regra está em `logica_controle.h`, com teste.

Na mesma revisão: o card da estufa na **tela inicial do app** passou a mostrar
alerta com o **sensor de temperatura mudo**, mesmo com a sirene silenciada ou
desligada — antes a estufa aparecia normal na lista, com a temperatura antiga.

### 07/12/2026 — sensor mudo toca depois de 5 min, não de 30 s

Decisão do produtor. A sirene e o push de *"Sensor de temperatura sem
resposta"* só saem depois de **5 minutos** de falha seguida do DS18B20. O resto
não espera: na primeira falha a ventoinha para e o visor mostra **E1**, como
antes. Quando o sensor volta, o alarme cai na primeira leitura boa.

### 06/12/2026 — regras testadas no PC, e o arquivo em abas

**As regras de decisão saíram para `logica_controle.h`**, sem nada de Arduino:
a faixa do alarme (8 acima, 5 abaixo, com a folga da acomodação), o limite de
incêndio, a histerese do termostato, quem pode segurar a ventoinha, os prazos à
prova da volta do `millis()` e o pedido de trava que chega velho. O sketch
chama essas funções no lugar da conta que fazia; o comportamento é o mesmo.
**`firmware/testes/teste_logica_controle.cpp`** confere cada regra com os
números do domínio e roda no CI (job "Firmware (regras)"), em g++, sem placa.
A volta do relógio aos ~49 dias, que na bancada levaria 49 dias para ver, é
testada em segundos — por isso os tempos lá são `uint32_t`, como na placa.

**O `.ino` de 3.500 linhas virou nove abas por assunto** (a lista está no
cabeçalho do principal). As mesmas linhas, na mesma ordem, só em arquivos
diferentes; globais e protótipos ficaram no principal, porque o Arduino junta
as abas depois dele. Compilado: 1.162.754 bytes, contra 1.162.758 antes da
divisão.

### 06/12/2026 — "E1" e "E2" no visor, e o GPIO 14 livre

**Sensor com defeito mostra código, não zero.** Com o DS18B20 sem resposta o
visor mostrava `0`, que parece leitura. Agora mostra **`E1`**; com o DHT22 sem
resposta, na tela da umidade, **`E2`**. Nos segundos depois de ligar, antes da
primeira leitura, o visor fica apagado — falta de número não é defeito. O
`----` não serviria: já quer dizer modo de configuração.

**O firmware parou de escrever no GPIO 14.** Era o LED de controle, que saiu da
montagem em 09/09/2026 quando o relé assumiu a função dele. O pino seguia sendo
acionado sem nada ligado. Continua desaconselhado para outro uso: solta um pulso
no boot e é ADC2.

### 06/12/2026 — cão de guarda no laço de controle

Se o laço de controle (núcleo 1) ficar **8 s parado**, o chip reinicia sozinho.
Até aqui nada vigiava o laço: o cão de guarda do ESP32 vem ligado, mas olha só
uma tarefa interna do núcleo 0. Em 25/10 o transitório do contator travou o
aparelho, e ele só voltou tirando da tomada — sem ler sensor, sem sirene, com o
relé parado no último estado.

- **Não contradiz a regra de nunca reiniciar por causa do rádio.** Lá o laço
  segue cuidando da estufa, e reiniciar pioraria. Aqui o laço já parou: não há
  termostato nem alarme a perder, e o boot começa abrindo o relé.
- **A tarefa da nuvem fica de fora**, de propósito: uma chamada HTTPS legítima
  chega a ~10 s, e ela travada não deixa a estufa desprotegida.
- **A gravação sem cabo alimenta o cão de guarda a cada pedaço.** O arquivo
  inteiro chega dentro de uma única volta do laço; sem isso, um envio lento
  reiniciaria no meio (o firmware antigo continuaria, mas a atualização não
  sairia).
- O reinício aparece como **"TRAVOU: cão de guarda"** em `motivoReinicio`, no
  `/dados` e no Serial.
- **Limite honesto:** cobre travamento de software. Se o chip inteiro congelar
  por interferência, quem age é o cão de guarda de interrupção do próprio ESP32,
  e nada garante que o caso de 25/10 era do tipo que um deles pega.
- Reiniciar apaga o que não é gravado: silêncio da sirene, trava da ventoinha e
  a espera depois da chama.

### 06/12/2026 — o alarme de temperatura baixa dispara com 5 °F

Decisão do produtor. A margem do alarme de temperatura deixou de ser 8 dos dois
lados: **acima continua mais de 8 °F; abaixo passou a 5 °F ou mais**
(`MARGEM_ABAIXO_F`). As fronteiras ficaram diferentes de propósito — acima, 8
exato ainda é normal; abaixo, **5 exato já toca**, como o produtor pediu. Com
ajuste de 90 °F, a sirene toca a partir de 99 ou de 85.

- A folga da acomodação depois de mudar o ajuste soma dos dois lados, como antes.
- A umidade não mudou: 8 % dos dois lados, e continua sem alarmar.
- O `/dados` ganhou `margemAbaixoF` ao lado de `margemF`.
- Mudou junto em todo o sistema: o push vem do veredito do aparelho; a nuvem
  (`logica.js`, que serve o simulador, e a gravação antecipada no banco) e o app
  (eventos do relatório, cor e bolinhas do gráfico) desenham a mesma fronteira.

### 06/12/2026 — a trava da ventoinha também pelo app

A trava do botão preto ganhou um comando remoto, `ventoinhaBloqueada` com
carimbo `ventoinhaBloqueadaTimestamp`, pelo mesmo caminho dos outros ajustes:
direto na rede local, ou pela nuvem, que o aparelho busca a cada 20 s. Vence o
pedido mais recente, venha do app ou do botão: um comando que chega pela nuvem
depois de um toque mais novo no botão não o desfaz.

- **Mesmo efeito do botão**, inclusive soltar sozinha em 5 min e destravar
  devolvendo ao termostato (não liga na mão).
- **O app não encerra a espera depois da chama.** Ela existe para alguém olhar
  a fornalha antes de o ar voltar, e quem está no celular pode estar longe dela.
  O app só informa quanto falta e que o botão preto libera.
- **Pedido de travar velho demais é ignorado.** Se ficou preso na nuvem mais de
  5 min (aparelho sem internet), a trava já teria soltado sozinha, e parar a
  ventoinha agora pegaria todo mundo de surpresa. Só vale com o relógio do
  aparelho acertado.
- O aparelho passou a mandar, no `/status` e no envio para a nuvem,
  `ventoinhaBloqueada`, `segundosAteDestravar` e `segundosAteLiberarAposChama`,
  e a trava com o carimbo na `config`.

**No app**, a coluna **VENTOINHA** fica no card de leitura, entre o alarme e a
temperatura: a ventoinha acende verde ligada, fica apagada desligada, e ganha
um **risco** laranja quando está segurada (travada ou na espera da chama), com
os minutos que faltam. **Destravar pede confirmação**, avisando que a trava
solta sozinha e que a ventoinha pode ligar na hora. Travar não pede: só para.

### 06/12/2026 — ventoinha espera 5 min depois que a chama libera

Pedido do produtor. A ventoinha já parava na hora em que o sensor de chama
disparava; agora, quando ele **volta ao normal**, ela fica **5 min sem poder
ligar** (`ESPERA_APOS_CHAMA_MS`), mesmo com a estufa fria.

O motivo: chama no sensor quer dizer que o fogo saiu da fornalha, empurrado pelo
ar da própria ventoinha. O sensor parar de ver não garante que a brasa espalhada
apagou, e religar na hora devolveria o sopro para o que acabou de escapar.

- Vale **qualquer que seja o motivo** do disparo — fogo de verdade ou falha do
  sensor. O aparelho não distingue os dois, e errar para o lado parado é barato.
- Conta a partir da **última** liberação: chama que pisca reinicia a espera.
- É só o sensor de chama. A temperatura de incêndio já religa devagar, pela
  histerese do termostato.
- Não sobrevive a reinício, como a trava do botão.
- O `/dados` mostra quanto falta em `segundosAteLiberarAposChama`; o app ainda
  não lê esse campo.
- **O botão preto encerra a espera** (mesmo dia, pedido do produtor): quem está
  na estufa e viu o fogo sob controle não precisa ficar 5 min parado. O toque
  devolve a decisão ao termostato — não liga na mão — e solta a trava junto, se
  estiver posta. Com a chama ainda acusando, o toque faz o de sempre.
- Durante a espera, **os dois pontos do visor piscam**, como na trava do botão.
  O piscar passou a querer dizer "a ventoinha está segurada, e o preto solta".
- **Sobrevive a reinício** (mesmo dia). Chama perto do contator é justamente
  quando uma queda de tensão, ou o cão de guarda, reinicia o aparelho — e antes a
  espera sumia no boot. Fica gravado na memória permanente que há chama
  pendente, **desde a detecção** (se ela apagar durante o boot, o sensor sobe
  limpo e nada avisaria). Ao ligar com a marca, a espera recomeça **cheia**,
  5 min a partir do boot, porque o aparelho não sabe quanto tempo ficou
  desligado. A marca apaga quando a espera acaba, sozinha ou no botão preto.
  Chama que pisca não gasta a memória: só grava quando a marca muda.

### 06/12/2026 — sensor de temperatura mudo passa a tocar a sirene

Quando o DS18B20 parava de responder, o aparelho fazia a coisa certa com a
ventoinha — parava — e zerava o alarme de temperatura. Só que não avisava
ninguém na estufa: o visor mostrava `0`, o aviso "Sem leitura de temperatura"
ia só para o app, e a sirene ficava quieta. A fornalha ficava sem ventilação,
a estufa esfriava em silêncio, e o alarme de fogo por temperatura ficava cego
junto — restava só o sensor de chama.

Agora, **30 s de falha seguida** viram alarme (`alertaSensorMudo`):

- sirene **intermitente**, como o alarme comum — é "vá ver", não "corra";
- LED de alerta aceso;
- obedece às mesmas regras do alarme de temperatura: **silêncio de 10 min** no
  botão preto e o **interruptor da sirene de temperatura**. É falha do controle
  de temperatura, não fogo;
- a nuvem recebe na hora, sem esperar o envio de minuto, e o envio leva o campo
  novo `sensorTemperaturaMudo`;
- vale também para o sensor que **nunca respondeu** desde que o aparelho ligou;
- quando o sensor volta, o alarme cai sozinho na primeira leitura boa.

**Por que 30 s e não na primeira falha:** o fio do sensor passa perto do
contator que chaveia 220 V, e uma conversão perdida por ruído não é sensor
morto. Doze leituras seguidas falhando, sim.

**Nuvem e app acompanham** (mesmo dia): a nuvem manda o push *"Sensor de
temperatura sem resposta"* pelo canal de temperatura fora da faixa, e a tela da
estufa no app mostra um banner vermelho dizendo que a temperatura na tela é a
última lida.

**O que ainda não acompanha:** o envio continua mandando em `temperaturaAtual` a
**última leitura boa** — mudar para nulo arriscaria o servidor recusar a leitura
inteira, como no defeito do piso de 21/10. O histórico gravado e o cartão da
tela inicial continuam mostrando esse número sem marca.

### 28/10/2026 — o modo de configuração sai do botão preto

Pedido do produtor: *"o botão do buzzer não responde direito"*. A combinação dos
**três** botões era a porta de entrada do modo de configuração, e dependia
justamente do botão de pior contato — o mesmo que o D23 acabara de mostrar ser o
que chaveia o relé. Passou a ser **verde + vermelho por 3 s**.

**Os três continuam abrindo.** Verde e vermelho estão entre eles, então quem
aprendeu o gesto antigo não precisou desaprender nada. Não havia motivo para
proibir o que já funcionava.

**O preço: os dois que sobraram são os botões de ajuste.** Apertar dois botões
nunca é simultâneo. O primeiro a fechar contato abre a janela de ajuste — ou
mexe no alvo, se a janela já estava aberta — antes de existir combinação
nenhuma. Com os três botões isso era acidente de borda; agora acontece em toda
tentativa, e foi onde o conserto deu trabalho de verdade:

- a gravação na NVS fica **suspensa enquanto a combinação conta**. Ela grava
  1,5 s depois da última mudança, ou seja, no meio dos 3 s do gesto — e o
  descarte, que é reler a NVS, releria o próprio acidente;
- **soltar antes dos 3 s** passa a descartar também. Quem desiste não passa por
  `entrarModoConfig()`, e o alvo ficava com o toque que abriu o gesto;
- o descarte voltou a ler os **carimbos de tempo** junto com os valores. Sem
  isso o alvo antigo voltava com a hora do toque acidental e venceria, no
  *Last-Writer-Wins*, um comando remoto legítimo mais velho que o toque — mas
  mais novo que o alvo que estava voltando.

**O que não mudou:** sair do modo continua sendo qualquer botão por 1,5 s, e
segurar só o preto por 3 s continua alternando a sirene de temperatura. O preto
não saiu do aparelho; saiu da porta de entrada.

### 25/10/2026 — o prazo entre partidas volta, com 5 s e só para ligar

Quatro dias depois de sair, o prazo voltou — e voltou pelo motivo que ficou
escrito aqui quando ele saiu: *"se o contator começar a bater seguido, é aqui
que se volta, e um prazo curto de uns 5 s cortaria a batida sem o atraso"*.

O que ninguém previu foi **quem** produziria a batida. O caso imaginado era a
temperatura parada na fronteira da histerese. O que aconteceu em campo foi mais
direto: o botão preto inverte a trava da ventoinha a cada toque, então dois
toques em poucos segundos abrem e fecham o contator na mão do produtor. Duas
partidas de um motor de 1 a 3 CV a centímetros da placa, e o ESP32 travava — os
dois pontos do visor paravam e só a tomada trazia de volta (D23 na auditoria).

**Cinco segundos, e não trinta.** O que incomodava no prazo antigo era atrasar
o que o produtor acabara de mandar pelo botão. Cinco segundos não se percebem no
uso e não deixam a batida nascer.

**Só para ligar.** Desligar continua instantâneo, sempre. A assimetria é
deliberada: parar é o lado da segurança — fogo, temperatura acima do teto,
sensor mudo — e nenhum desses pode esperar na fila. E não entrou estado novo: a
volta seguinte do laço tenta de novo, e a ventoinha parte sozinha quando o prazo
vence.

**O que o prazo não resolve:** o transitório. Uma partida isolada continua
produzindo o mesmo pico, e é por isso que `forcarReescritaVisor()` é chamada
logo depois do `digitalWrite` do relé. A causa elétrica segue aberta — fiação de
220 V perto da placa e alimentação do ESP32 são os suspeitos. O supressor de
15/10 está na bobina do contator; a partida do motor é outro evento.

### 21/10/2026 — piso de 50 °F, e o prazo de 30 s entre partidas saiu

**O piso.** `definirTemperaturaAlvo()` limitava só o teto, e os botões levaram o
ajuste a 55 °F — abaixo do que o servidor aceitava. Custou 14 horas de
telemetria (D22 na auditoria). Entrou `ALVO_MINIMO_F`, no mesmo ponto do teto,
*"porque aqui passa tudo"*.

O número ficou em **50 °F**, decisão do produtor, e foi movido nos **três**
lugares de uma vez: aqui, em `ajusteTemperaturaMinimoF` no aplicativo e em
`LIMITE_TEMPERATURA_MIN` no servidor (`sync.js` e `agendamentos.js`). Mover em
dois e esquecer o terceiro é exatamente o defeito que o piso existe para
impedir — foi assim que o D22 nasceu.

**O prazo de 30 s entre partidas saiu**, a pedido do produtor. A justificativa
dele: a histerese já faz a ventoinha demorar para ligar, porque a temperatura
leva minutos para atravessar a faixa de 3 °F entre entrar e sair. O prazo não
somava proteção — só atrasava o que ele acabara de mandar pelo botão, e era
isso que incomodava.

O que ele protegia era o caso de a temperatura ficar **parada na fronteira**.
Fica registrado para quem vier: se o contator começar a bater seguido, é aqui
que se volta, e um prazo curto de uns 5 s cortaria a batida sem o atraso.

### 20/10/2026 — o rádio para de dormir

> **Correção de 21/10/2026, antes de qualquer outra coisa: esta mudança NÃO
> era a causa do defeito que a motivou.** O selo piscando entre LOCAL, NUVEM e
> OFFLINE era o **D21**, no aplicativo: o endereço aprendido do aparelho era
> normalizado com a porta 3000 — a do servidor Node de desenvolvimento —
> enquanto o `WebServer` do ESP32 escuta na **80**. A rota de fuga do mDNS
> apontava para uma porta onde ninguém atende, então quando o nome `.local`
> oscilava não sobrava candidato local nenhum.
>
> Eu persegui o lado errado. O sintoma era de rede, o aparelho é quem fala na
> rede, e eu fui para o rádio sem ter medido nada dele. O que achou a causa foi
> olhar o código do app que normaliza endereço.
>
> **A mudança abaixo continua valendo**, por mérito próprio: rádio dormindo
> atrasa resposta de forma intermitente e é problema esperando acontecer. Só
> não era *este* problema. Fica aqui como está para quem vier depois saber que
> um conserto correto pode ter justificativa errada — e que a justificativa é
> o que se herda.

Relato do produtor: a estufa fica **LOCAL**, e de dez em dez, quinze em quinze
segundos vai para **OFFLINE** — às vezes para **NUVEM** — e volta sozinha. Com
a internet normal e o aparelho na mesma rede.

Motivo da mudança: `WiFi.setSleep(false)` nunca era chamado. O padrão do ESP32 em modo
estação é **dormir entre os beacons** do roteador e acordar de tempos em
tempos. A resposta que normalmente leva 50 ms passa a levar segundos de vez em
quando, ou se perde — e o app, que sonda o endereço local a cada resolução,
conclui que o aparelho sumiu.

É um defeito traiçoeiro por dois motivos. Ele **some quando alguém vai olhar**,
porque mexer no celular mantém o tráfego acordado. E o sintoma aponta para o
lado errado: parece rede do app, ou roteador, ou nome mDNS.

Tanto que já tinha sido tratado **pelo efeito**: o prazo da sonda do nome mDNS
foi alongado para 4 s justamente por causa dele, com o comentário certo —
*"de forma intermitente, que é o pior jeito de falhar"*. Aliviou e não curou.

Entrou nos dois caminhos que ligam o rádio: a conexão inicial e a remontagem
do `manterWifi()`, porque rádio remontado volta dormindo.

**O preço** são uns 25 mA contínuos a mais, ou 80 mW. O aparelho vive na
tomada e a caixa fica fora da zona quente: não há onde isso incomode.

### 20/10/2026 — tranca de estado entre os dois núcleos, e memória visível

Saiu de uma revisão do arquivo inteiro. Nenhuma das três muda comportamento:
duas fecham corridas que ninguém tinha visto acontecer, e a terceira só publica
números que já existiam dentro do chip.

**A corrida que importava.** `aplicarAjustes()` tem dois chamadores em núcleos
diferentes: `buscarComandosNuvem()` no núcleo 0 e `handleSincronizar()` no
núcleo 1. Ela faz lê-compara-escreve nos carimbos de tempo, que são `long long`
— **dois armazenamentos de 32 bits** nesta máquina. Dois comandos no mesmo
instante podiam deixar metade de um carimbo atualizada.

Perder um ajuste seria o dano pequeno. O grande é o carimbo ficar com a metade
alta absurda: a partir dali **todo comando é ignorado para sempre**, em
silêncio, até alguém reiniciar o aparelho — e nada no visor nem no diário diria
por quê. Probabilidade baixa, diagnóstico quase impossível em campo.

Entrou `trancaEstado`, um mutex só, com duas regras escritas no código: quem o
segura pode pedir a tranca do diário, nunca o contrário; e **nada de I/O com
ele na mão**. Por isso as funções de rede passaram a *fotografar* as chaves e
soltar antes do HTTPS, em vez de ler as `String` compartilhadas no meio de uma
chamada que leva segundos.

**A segunda corrida** era a mesma coisa nas `String` `tokenAparelho` e
`chaveAnterior`, lidas no núcleo 0 e escritas no núcleo 1 por
`handleConfigSalvar()`. Estava protegida só pela circunstância de aquela rota
exigir o PIN do visor — proteção por sorte, não por desenho.

**E o que não dava para medir.** O arquivo usa `String` em tudo, e isso
fragmenta o heap ao longo de semanas. Não havia uma única medida de memória no
aparelho: um reinício no décimo dia de estufada não tinha como ser atribuído a
nada. O `/dados` passou a publicar `heapLivre`, `heapMinimo` e
`pilhaNuvemLivre`. O que vale olhar é o **mínimo**, que guarda o fundo do poço
mesmo quando a medida do momento está folgada.

Um detalhe que quase virou erro: no port Xtensa o `uxTaskGetStackHighWaterMark()`
devolve **bytes**, porque o `StackType_t` ali é `uint8_t`. No FreeRTOS de manual
a conta sai em palavras e se multiplica por 4 — fazer isso aqui reportaria
quatro vezes mais folga do que existe. Conferido no cabeçalho do core instalado.

### 20/10/2026 — a trava do botão se solta sozinha em 5 minutos

Pedido do produtor. A trava do botão do buzzer existe para parar **só a
ventoinha** enquanto se põe lenha ou se mexe na fornalha, sem desligar o
aparelho. O que faltava era o caminho de volta: travada e esquecida, ela ficava
travada até alguém reparar — e o único aviso são os dois pontos piscando no
visor, que ninguém vê de longe nem de noite.

O custo do esquecimento é alto e silencioso: a ventoinha não gira, a estufa
esfria, a fase atrasa e a estufada se perde. O custo de soltar sozinha é
pequeno, porque **soltar não liga nada** — devolve o comando ao ajuste, que
decide pela temperatura. Com a estufa quente, ela segue parada.

`TEMPO_MAXIMO_TRAVA_VENTOINHA_MS = 5 min`, contado de
`ventoinhaBloqueadaDesdeMs`, carimbado no toque do botão. A verificação é a
primeira coisa dentro de `aplicarVentoinha()`, para a decisão da ventoinha já
começar enxergando o estado novo em vez de um laço atrasada.

**O comando na mão continua inteiro.** Apertar o botão antes dos 5 minutos
destrava na hora, como sempre fez, e reinicia o prazo se travar de novo. Nada
do que existia mudou de comportamento — só foi acrescentado um fim.

O `/dados` passou a publicar `segundosAteDestravar`, para o aplicativo poder
mostrar quanto falta em vez de só dizer que está travada.

**Cinco minutos cobrem a tarefa com folga, e isso é dado de campo:** pôr lenha
no forno não chega perto desse tempo (produtor, 20/10/2026). Quando o prazo
vence, o serviço acabou há muito — então a ventoinha não parte com ninguém de
mãos na fornalha, que era o risco que se cogitou ao escrever isto.

Se um dia a tarefa mudar, ou a trava passar a servir para outra coisa, o número
está numa constante só.

### 16/10/2026 — teto de 165 °F no ajuste e trava de segurança na saída

Pedido do produtor, e são **duas** regras, de naturezas diferentes.

A primeira é um **teto no que se pode pedir**: `ALVO_MAXIMO_F = 165`. Vale em
`definirTemperaturaAlvo()`, que é por onde passa tudo — os botões do aparelho,
o comando vindo da nuvem e o que a sincronização traz de volta. Barrar só no
botão deixaria a porta da nuvem aberta.

A segunda é um **teto no que se pode suportar**:
`TEMPERATURA_LIMITE_VENTOINHA_F = 165`, verificado em `aplicarVentoinha()`,
na última linha antes do pino. Acima disso a ventoinha não liga e, se estiver
girando, para na hora — sem consultar a histerese, o prazo mínimo entre
partidas nem a trava do botão.

O motivo da segunda é o que a torna diferente de tudo o mais no arquivo: ela
**não confia no resto do código**. A decisão normal de ligar vem de
`ledControleLigado`, calculado em `atualizarEstadoTemperatura()`. Se um defeito
qualquer deixar essa variável ligada com a estufa a 170 °F, a ventoinha
continuaria soprando ar na fornalha — que é exatamente o que transforma
temperatura alta em incêndio. A trava lê a temperatura e decide sozinha.

`limiteFogoF()` **não** foi mexido, e isso foi deliberado numa segunda olhada.
Com o teto em 165 °F o ramo que soma 5 ao ajuste virou inalcançável, e chegou a
ser simplificado para o valor fixo. Foi revertido: a regra vive em três
linguagens — firmware, `logica.js` e `limiar_incendio.dart` — e já divergiu em
campo. O teto é decisão de produto e pode mudar; a regra do limite é do domínio.
Apagar em um e não nos outros dois recriaria exatamente a divergência de julho.

**Pendência conhecida:** o aplicativo ainda deixa o seletor ir até 200 °F. Um
pedido acima de 165 é aceito pela tela, cortado pelo aparelho e devolvido como
165 — funciona, mas confunde. Alinhar o app ao firmware continua a fazer.

## O que foi numerado em bancada

### 1.26.0

Entrar no modo de configuracao deixou de ser sorte. Tres coisas conspiravam: a
leitura dos tres botoes era crua, sem debounce (unico lugar do firmware assim),
entao um chacoalho de contato zerava a contagem inteira; nao havia retorno
nenhum antes dos 3 s, entao a contagem podia ter reiniciado sem ninguem saber; e
`verificarModoConfig()` rodava DEPOIS das chamadas a nuvem, que seguram o loop
por 1-2 s num handshake HTTPS - apertar bem nessa hora significava ser notado
so 2 s depois, com a contagem comecando dali. Agora ha tolerancia de 150 ms para
solturas, os tres LEDs ficam acesos enquanto conta (o apito continua sendo so a
confirmacao de que entrou), a leitura vem antes da nuvem e a nuvem espera
enquanto os tres botoes estao na mao.

### 1.25.0

`semsenha=1` no POST /salvar grava senha vazia DE PROPOSITO. Vazio sozinho sempre quis dizer "mantenha a atual", e por isso nao havia como dizer "esta rede nao tem senha": o aparelho guardava a senha antiga, tentava entrar com ela numa rede aberta e nao conectava, sem nada explicando. Ausente = comportamento de antes.

### 1.24.0

PIN de 4 digitos no visor para entregar a chave. O ponto de acesso do modo de configuracao e ABERTO: sem o PIN, quem estivesse ao alcance do wifi naquele momento pediria /config/identidade e levaria a chave sem nunca chegar perto do aparelho. Sorteado a cada entrada, morre depois de 5 erros, e o visor de 4 digitos o mostra inteiro.

### 1.23.0

Reporta o proprio `ipLocal` em cada leitura. O nome mDNS era a unica porta local do app; quando ele nao resolve, o endereco guardado vira a segunda. Tambem permite dizer de fora onde o aparelho esta, em vez de mandar procurar no roteador.

### 1.22.0

Chave vazia no formulario MANTEM a atual, em vez de apagar. Apagar fazia o boot seguinte gerar uma chave aleatoria desconhecida do app e da nuvem, e o aparelho ficava mudo sem nada explicando. O formulario ja prometia isso; era a gravacao que nao cumpria.

### 1.21.0

Guarda o gateway e a mascara que o ROTEADOR entrega no DHCP e usa esses valores quando um IP fixo e configurado sem eles. O produtor nao tem por que saber esses numeros, e adivinhar .1 quebrava redes com o gateway em .254 - local funcionando e nuvem muda, sem nada explicando. Os campos sairam do app; o formulario do aparelho ainda os aceita. O gateway aprendido tambem vai em /config/identidade, para o app deixar o campo de IP fixo quase pronto com a faixa certa.

### 1.20.0

O app le a identidade (id, nome local e CHAVE) de `GET /config/identidade`, que so responde no modo de configuracao - presenca fisica. O formulario HTML deixa de vir com a chave preenchida. Assim o produtor nunca precisa ver nem digitar a chave; sem exibir, a recuperacao passa a ser entrar no modo de configuracao de novo, que e o modelo do adesivo do roteador.

### 1.19.0

Reporta `alertaTemperatura` - a CONDICAO de temperatura fora da faixa - separada de `alarmeAtivo`, que diz se a sirene esta tocando. Desligar a sirene do aparelho zerava `alarmeAtivo`, e a nuvem deixava de mandar a notificacao de temperatura para o celular: a sirene da estufa estava mandando no aviso do celular, que tem preferencias proprias.

### 1.18.0

Chave de acesso POR APARELHO. Gera uma aleatoria quando nao existe nenhuma (aparelho novo), registra na nuvem por TOFU e oferece "gerar nova chave" no modo de configuracao - presenca fisica -, rotacionando na nuvem com prova de posse da anterior. Aparelho que ja tem chave nunca e trocado sozinho: se o registro falhasse, o produtor perderia o acesso ao que funcionava.

### 1.17.0

O limite de incendio por temperatura passa a acompanhar o ajuste (ajuste > 170 F -> ajuste + 5), como logica.js ja fazia no servidor. Os dois discordavam: com ajuste em 172, o aparelho alarmava aos 175 e a nuvem so aos 177.

### 1.16.0

O silencio cobre so o fogo que JA existia quando o botao foi apertado. Fogo que comeca durante os 10 min cancela o silencio e toca: apertar diz "ja sei DESTE fogo", nao "nao me avise de fogo por 10 min". As duas causas contam separado, e uma que cessa e volta conta como nova. Achado em teste de campo - silenciar e poucos minutos depois acender a chama no sensor nao produzia som nenhum.

### 1.15.0

A temperatura de incendio (>175 F) passa a tocar CONTINUO, como a chama. Ate aqui ela caia no bipe intermitente do alarme comum, apesar de ser tao grave - quem esta na estufa distingue os dois pelo som.

### 1.14.0

O silencio de 10 min passa a valer tambem para FOGO. Quem aperta o botao (ou o do app) ja esta ciente - viu o aviso ou ouviu a sirene - e foi buscar agua ou chamar socorro; a sirene ao lado so atrapalha. Nao e liga/desliga: o prazo vence sozinho e o alarme volta, entao nao da para silenciar e esquecer.

### 1.13.0

Segurar SO o botao do buzzer por 3 s liga/desliga a sirene de temperatura deste aparelho, sem celular nem internet. O interruptor do app e global (vale para todas as estufas); desligar uma so e uma decisao tomada na frente dela. Confirma com apitos e LED.

### 1.12.0

O alarme de TEMPERATURA pode ser desligado pelo app (buzzerAtivo, LWW, NVS). Fogo nunca e afetado: sensor de chama e temperatura de incendio (limiteFogoF()) tocam sempre. So a sirene fisica cala - o push segue.

### 1.11.0

Ao entrar no modo de configuracao, apita e pisca os 3 LEDs (sinal fisico inconfundivel); visor mostra "----" em vez de tentar "ConF", que um display de 7 segmentos nao escreve legivel.

### 1.10.0

A pagina de configuracao mostra o nome local do aparelho (antes so aparecia no Monitor Serial, que exige um computador com a IDE) e aceita IP fixo, para roteador do provedor onde nao da para reservar.

### 1.9.0

Modo de configuracao por ponto de acesso (segurar os 3 botoes por 3 s) - Wi-Fi e chave passam a sair da NVS, entao trocar de roteador nao exige mais regravar o firmware com um computador.

### 1.8.0

Teto da folga da acomodacao de 20 para 8 F/% - o teto antigo cabia um desvio grande demais dentro do "perdao" de um ajuste.

### 1.7.0

Janela de acomodacao de 20 para 5 min - medido na estufa real, que alcanca o alvo novo antes disso; a janela antiga atrasava o alerta.

### 1.6.0

Ajustes guardados na memoria nao-volatil - uma queda de energia nao devolve mais o alvo ao padrao no meio de uma estufada.

### 1.5.0

A folga da acomodacao cobre so a distancia que a mudanca criou - aproximar o alvo da temperatura atual nao silencia mais o alarme.

### 1.4.0

Acomodacao no proprio aparelho apos mudar o alvo - antes o ESP alarmava na hora ao subir o ajuste, ignorando a acomodacao que so existia no app.

### 1.3.0

Envio imediato quando o alarme/incendio comeca ou termina (antes a nuvem so sabia no ciclo de 1 min, e um teste rapido nem chegava).

### 1.2.0

Nome local mDNS exclusivo por aparelho, com fallback para o IP.

### 1.1.0

Silencio com prazo de 10 min, busca de comandos na nuvem, leituras inteiras, id unico por chip.
