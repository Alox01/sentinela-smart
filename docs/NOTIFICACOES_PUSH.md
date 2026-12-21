# Notificações push (alarme, incêndio e sem comunicação)

Como o app avisa o produtor **mesmo com o celular bloqueado ou o app fechado**.
Nasceu como documento de projeto e hoje descreve o que **está implementado e
confirmado em campo** — o texto guarda o raciocínio das decisões, que continua
valendo para o TCC. O estado de cada parte está em "Estado atual no app", no fim.

## O problema

Hoje o alerta visual/sonoro do app só funciona **com o app aberto**: a tela de
monitoramento faz *polling* do status e mostra banner/sirene. Se o app estiver
em segundo plano ou fechado, o Android suspende o timer e nada é avisado.

A rede de segurança física continua sendo a **sirene do próprio aparelho**
(ESP32/buzuca), que é local e independe da internet e do celular. O push é uma
camada extra de aviso remoto — conveniência, não substitui o alarme físico.

## Os eventos a notificar

| Evento | Como a nuvem detecta |
| --- | --- |
| **Alarme de temperatura** (fora da faixa do ajuste) | Regra em `logica.js` já roda no ingest de `/leitura`. |
| **Incêndio** | `perigoChama` — o sensor de chama disparou. |
| **Temperatura muito elevada** | `riscoIncendio` — passou de 175 °F. |
| **Sensor de temperatura sem resposta** | `sensorTemperaturaMudo` — o aparelho ficou 5 min sem leitura (30 s até 07/12/2026). Sai pela preferência e pelo canal de **temperatura fora da faixa** (é falha do controle de temperatura), com repetição própria a cada 30 min. Desde 06/12/2026. |
| **Sem comunicação** | Ausência de leituras por 5 min (watchdog). Cobre falta de energia **e** queda de internet. |
| **Ajuste agendado** | Não vem da nuvem: é um alarme local, na hora que o produtor marcou. |

> **Nota (25/07/2026):** o risco de fogo era **um** evento com as duas causas
> juntas. Foram separados porque são independentes — o produtor pode querer
> desligar o aviso de uma sem perder o da outra —, e porque cada causa tem a
> sua própria borda: a temperatura passar do limite avisa mesmo que o sensor de
> chama já tivesse disparado antes.

### Por que não existe um evento separado de "falta de energia"

Existiu, e foi **removido**. Um aparelho **sem energia não consegue reportar**
`temEnergia=false` — ele morre antes. Sem sensor de tensão e sem bateria,
`temEnergia` é fixo em `true` no firmware, então esse evento **nunca podia
disparar**: era uma opção na tela que não correspondia a nada.

Pior que inútil, era arriscado. O produtor podia manter "Falta de energia"
ligada e desligar "Sem comunicação" por achar redundante — e ficar **sem aviso
nenhum** exatamente no cenário que motiva o projeto. A tela prometia uma
distinção que o sistema não sabe fazer.

Silêncio é ambíguo por natureza: "sem luz" e "sem internet" chegam do mesmo
jeito (nada). Então há **um** evento, `semComunicacao`, e a mensagem assume a
dúvida: *"pode ser falta de energia ou de internet no local. Verifique."*

O evento separado volta a fazer sentido **quando existir o sensor de tensão** —
aí o aparelho consegue afirmar a causa antes de desligar, e a distinção passa a
ser real em vez de prometida.

#### Requisito de hardware (o disambiguador)

Para o produtor saber, à distância e dormindo, se deve **abrir as estufas**, o
ESP32 precisa de:

- **Bateria / nobreak pequeno** que o mantenha vivo por alguns segundos após a
  queda da rede — tempo suficiente para enviar uma única mensagem.
- **Sensor de tensão da rede** (divisor/opto na entrada AC) para detectar a
  queda enquanto ainda está na bateria.

Sem isso, "sem luz" vs "sem internet" é impossível de distinguir remotamente.

#### Como o produtor interpreta

| O que chega | Significado | Ação |
| --- | --- | --- |
| Push **"SEM ENERGIA"** (ESP32 avisou na bateria) | Caiu a **luz** | Abrir as estufas |
| **Silêncio** → watchdog dispara "sem comunicação" | Internet do local caiu **ou** a bateria também morreu | Ir verificar / ligar para alguém |
| Leituras chegando normalmente | Tudo certo | — |

**Mensagem de causa incerta:** quando é só silêncio, o sistema é honesto sobre a
dúvida. O texto do watchdog deve dizer algo como *"parei de receber dados desta
estufa — pode ser falta de internet no local **ou** falta de energia. Verifique."*
Melhor um "vá conferir" ocasional do que perder a estufada por achar que estava
tudo bem. Esse mesmo texto vale no app aberto, quando ele entra em `OFFLINE`.

## Arquitetura proposta (FCM)

```
ESP32 / simulador  --POST /leitura-->  Servidor (nuvem)
                                          |  analisarEstado(): alarme? incêndio?
                                          |  watchdog: silêncio > limite?
                                          v
                                   Firebase Cloud Messaging (FCM)
                                          |
                                          v
                            Celular do produtor (app fechado)
                              -> notificação no sistema
```

Fluxo:

1. App registra o **token FCM** do aparelho na nuvem (`POST /dispositivos`),
   associado às estufas que o usuário acompanha.
2. A cada `/leitura`, o servidor roda `analisarEstado` e o watchdog.
3. Na **transição** para um estado de alerta (borda de subida, igual ao padrão
   `_ultimoAlertaIncendio` no app), o servidor chama a API do FCM com os tokens
   daquela estufa. Guardar o último estado notificado para não repetir.
4. FCM entrega a notificação; o Android acorda e mostra no sistema.

## Preferências de notificação (por evento)

O produtor controla os alertas de forma fina. **Escopo: global** — um conjunto
de preferências vale para todas as estufas. A exceção por estufa prevista aqui
**foi implementada** em 24/07/2026; ver "Silenciar uma estufa" abaixo. Cada
evento tem **dois interruptores independentes**:

| Evento | Notificar (mensagem) | Tocar / vibrar |
| --- | --- | --- |
| Alarme de temperatura | on/off | on/off |
| Incêndio (sensor de chama) | on/off | on/off |
| Temperatura muito elevada (>175 °F) | on/off | on/off |
| Ajuste agendado (lembrete local) | on/off | on/off, **nasce off** |
| Sem comunicação (luz ou internet) | on/off | on/off |

### O que cada interruptor faz (25/07/2026)

Os dois nomes foram acertados depois de o produtor apontar que não descreviam o
comportamento:

- **Notificar** — manda ou não a mensagem. Se ela bipa, vibra ou só aparece na
  gaveta é decisão do **celular**, como em qualquer app; o Sentinela não mexe
  nisso. Desligado, o aviso **não é enviado** (o servidor tira aquele aparelho
  da lista) — não é "silenciar", é não existir.
- **Tocar** — decide **uma coisa só**: se aquele aviso chega como **alarme**
  (sirene longa, em volume de alarme). O rótulo era "Tocar / vibrar", o que
  sugeria mexer no bipe comum; agora é só "Tocar".

Desligar "Notificar" desliga "Tocar" junto — sem mensagem não há o que tocar.

Nada disso afeta a **sirene do aparelho**: ela é hardware, não depende do
celular nem de internet. Mesmo com tudo desligado no app, a estufa apita no
local.

### Quem acorda de madrugada

Quatro eventos tocam como alarme quando "Tocar" está ligado — aqueles em que o
produtor teria de sair da cama:

| Evento | Toca como alarme |
|---|---|
| Incêndio | sim |
| Temperatura muito elevada | sim |
| Temperatura fora da faixa | sim |
| Sem comunicação (o aparelho parou) | sim |
| "Voltou a se comunicar" | **não** — acordar alguém para dizer que está tudo bem é o oposto do útil |
| Ajuste agendado | **não por padrão** — alarme é para problema, e um lembrete que o próprio produtor marcou não é problema. Quem precisa ser acordado às 3h para pôr lenha liga o interruptor. |

**Um canal do Android por assunto**, e não um só: assim o produtor silencia o
que quiser nas configurações do sistema sem levar os outros junto. Isso corrigiu
um problema silencioso — o aviso de "sem comunicação" ia pelo canal do
**incêndio** (o watchdog o marca como crítico), então acordava, mas aparecia
como "Incêndio" nas configurações e não dava para separar um do outro.

### Medido no aparelho (Samsung, 25/07/2026)

Teste com o push de teste (`POST /push/teste`), variando só o modo de som:

| Modo do celular | Resultado |
|---|---|
| Normal | toca alto e longo |
| **"Não perturbe" ligado**, som normal | **toca** — a permissão de furar o DND funciona |
| **Silencioso** | **não toca** (a notificação chega, muda) |
| Vibrar | não toca, mas vibra |

**A conclusão que importa:** o modo **silencioso vence tudo**, inclusive o
alarme de incêndio — é o Android, não o app: o modo silencioso zera também o
volume de alarme no One UI.

### O "Não perturbe" saiu do app (25/07/2026)

A tela chegou a ter um card para pedir a permissão de furar o "Não perturbe".
**Foi removido.** A sequência de testes que levou a isso:

1. Com a permissão **revogada**, o aviso continuou tocando.
2. Removendo até a exceção de alarmes do DND, **ainda tocou**.

A explicação é que o Android **congela a configuração de um canal no momento em
que ele é criado**: concedida uma vez, o canal guarda o bypass e continua
furando o DND mesmo sem a permissão. Recriar o canal não desfaz (o sistema
restaura as configurações de um canal apagado com o mesmo id).

Ou seja, o card **prometia um controle que não tinha**: depois da primeira
concessão, ligar ou desligar dava no mesmo. Para um produtor não-técnico, três
telas de explicação sobre uma permissão inerte era complexidade sem retorno.

**O que ficou no lugar:** um aviso no rodapé e um card âmbar que aparece quando
o celular está de fato no silencioso ou vibrar.

**O custo, declarado:** sem o bypass, quem configurar o "Não perturbe" para
**bloquear alarmes** perde o aviso de incêndio. É uma configuração enterrada e
deliberada; no padrão, o DND deixa alarme passar.

**Onde está o controle de verdade:** desligar o "Tocar" do evento (manda pelo
canal comum) ou o "Ignorar Não perturbe" de cada canal, nas configurações do
Android.

Daí a recomendação que ficou escrita na própria tela: **à noite, usar "Não
perturbe" em vez de deixar o celular no silencioso**. É a diferença entre
acordar e não acordar, e nenhum ajuste no app contorna isso.

**O incêndio já tem sirene própria** (`sirene_incendio.mp3`, 24 s). Era o caso
mais urgente de separar: fogo é a única situação em que a resposta é **sair**, e
não ir conferir — e de olhos fechados, às 3 h da manhã, essa diferença precisa
estar no som. A vibração sozinha não carrega isso.

**Ressalva honesta:** "sem comunicação" ainda usa `alarme_estufa.wav`, igual ao
desvio de temperatura. Entre esses dois, o som não distingue nada — mas os dois
pedem a mesma coisa (**ir conferir**), então a confusão custa pouco.

### Som por aviso

Decidido em 25/07/2026, e revisto em 13/08/2026 com o áudio em mãos.

Os sons são agrupados por **ação**, não por causa: som diferente só vale quando
leva a uma reação diferente. Fogo e temperatura acima de 175 °F significam a
mesma coisa para quem está dormindo — **risco de fogo, vá agora** —, e de olhos
fechados ninguém distingue quatro sons; distingue dois. Gastar a única distinção
que existe na fronteira "correr × conferir" é gastá-la onde ela decide algo.

| Aviso | Som | O que pede |
|---|---|---|
| Incêndio | **`sirene_incendio`** ✅ | sair agora |
| Temperatura muito elevada | **`sirene_incendio`** ✅ | sair agora |
| Temperatura fora da faixa | `alarme_estufa` | ir conferir |
| Sem comunicação | `alarme_estufa` | ir conferir |
| Ajuste agendado | `alarme_estufa` (toca só se o produtor ligar o "Tocar") | — |

**O que os arquivos precisam ter**, para não descobrir isso depois de gravar:

- **Formato:** `.wav`, `.ogg` ou `.mp3`, em `estufa_app/android/app/src/main/res/raw/`.
- **Nome:** só minúsculas, números e `_` — é nome de recurso do Android. `sirene_fogo.wav` serve; `Sirene-Fogo.wav` não compila.
- **Duração:** longa o bastante para acordar. A atual tem 30 s; um bipe curto perde o propósito de madrugada.
- **Distinguíveis entre si de olhos fechados** — é o ponto do exercício.

**A pegadinha que vale por todo o resto:** o Android **congela a configuração de
um canal quando ele é criado**, e trocar o som de um canal existente **não faz
efeito** para quem já tem o app. Cada som novo exige **incrementar o sufixo do
id** (`sentinela_temperatura_v1` → `_v2`) — e o id do servidor
(`estufa_server/push.js`) tem de mudar junto, senão o aviso sai no canal errado
e perde o som **sem nenhum erro aparecer**.

**Detalhe de implementação:** com o app fechado quem escolhe som e volume é o
canal, que viaja na mensagem. Por isso o servidor lê a preferência de cada
celular e faz **dois envios** (quem quer alarme e quem quer aviso comum não
cabem no mesmo disparo), e manda um campo `acorda` no payload — "sem
comunicação" e "voltou a se comunicar" compartilham o mesmo evento, e só um dos
dois deve tocar.

**Onde aplicar cada preferência:**

- **App aberto** (não precisa de FCM): ao disparar o evento, o app respeita os
  toggles — mostra/omite banner, toca som e/ou vibra.
- **App fechado** (precisa de FCM): cada evento vira um **canal de notificação
  do Android** (som/vibração por canal; o usuário ainda pode ajustar nas
  configurações do sistema). O toggle "notificar" pode **pular o envio** no
  servidor e/ou suprimir no cliente.

**Persistência:** guardar local (Isar/SharedPreferences); quando o push existir,
sincronizar com a nuvem para o servidor respeitar os eventos mutados.

**Segurança:** incêndio é o evento crítico. Permitir desligar (escolha do
usuário), mas exibir um aviso de que desativar o alerta de incêndio é arriscado —
a sirene física do aparelho continua sendo a rede de segurança independente.

## Qual estufa está alertando (29/07/2026)

Até aqui os avisos chegavam anônimos — "Risco de incêndio", sem dizer de onde.
Com uma estufa isso passa; com três, chegam **três avisos idênticos** e
empilhados, e o produtor sai correndo para adivinhar.

O nome ("Estufa do Fundo") só existia **no celular**, no Isar. O servidor, que é
quem monta o texto do push, conhecia o aparelho apenas como `ESP32_215788`.
Agora o app manda o nome junto no cadastro do token (`POST /push/dispositivos`),
o servidor guarda em `push_dispositivos.nome` e o usa no título:

> **Estufa do Fundo · Risco de incêndio**
> O sensor de incêndio detectou chama. Verifique agora.

**No título e no começo dele**, não no corpo: quando os avisos empilham, o
Android corta o título **pelo fim** — e o nome é exatamente o que não pode
sumir. O lembrete de agendamento, que já nomeava a estufa, foi virado na mesma
ordem pelo mesmo motivo.

Três detalhes que o código resolve e não aparecem na tela:

- **O nome não é único.** Ele vem do celular de quem cadastrou, então dois donos
  podem chamar a mesma estufa de coisas diferentes. O envio agrupa por
  *(toque, nome)* e cada um recebe o título que reconhece.
- **Reenvio de preferências não apaga o nome.** Silenciar uma estufa reenvia o
  cadastro sem o nome em mãos; o `coalesce` no upsert preserva o que já estava
  guardado. Sem isso, mexer nas configurações deixaria os avisos anônimos de novo.
- **Renomear se propaga sozinho.** O app recadastra todas as estufas ao abrir
  (`sincronizarEstufas`) e ao salvar uma, então o servidor se atualiza sem rota
  nova. Os tokens já cadastrados ficam sem nome só até a primeira abertura do
  app novo.

## Silenciar uma estufa (escopo por aparelho)

Caso real: a estufada terminou naquela estufa e o produtor não quer mais ser
avisado **dela**, mas continua querendo as outras. O menu de cada estufa tem
**"Silenciar avisos"** para isso.

**A regra que governa os dois escopos:** o escopo menor **pode silenciar, nunca
dessilenciar**. Numa estufa silenciada, incêndio e sem comunicação continuam
avisando — mas só se seguirem ligados nas preferências globais. Se o produtor
desligou o incêndio para todas, silenciar uma não pode ressuscitá-lo. Isso está
travado em `estufa_app/test/silenciamento_estufa_test.dart`.

**O servidor não mudou.** Ele já filtrava por `preferencias` de cada dispositivo
(`preferenciaPermite`, em `routes/estufa_routes.js`); o app apenas registra, para
o aparelho silenciado, um conjunto **reduzido** — os eventos que sempre avisam
mantêm o valor global, e os demais vão como `notificar: false`. Como a supressão
acontece antes do envio, a estufa silenciada não recebe o push nem em segundo
plano nem com o app aberto.

**Onde cada coisa mora:** o sino da lista de estufas abre as preferências
**globais** (eventos, "Não perturbe" e a sirene dos aparelhos, que também é
global — não faz sentido calar uma estufa e deixar as outras apitando). O menu
de uma estufa tem apenas o silenciamento **daquela**. Para calar a sirene de um
único aparelho, o caminho é físico: segurar o botão do buzzer por 3 s (firmware
v1.13.0).

## Validade dos avisos (TTL) e a ponte de leitura

Dois ajustes de 24/07/2026 que atacam **falsos avisos**, os dois nascidos da
mesma pergunta: o que o alerta significa quando a rede falha em vez do aparelho.

**Validade de 30 min nos avisos de comunicação.** Quando o celular está sem
internet, o FCM guarda a mensagem e entrega na reconexão — e o produtor recebia
"estufa sem comunicação" **junto** com o "voltou a se comunicar" que a desmente,
ou pior, lia o alarme horas depois e ia até lá à toa. Avisos de estado valem
enquanto o estado vale, então expiram. **Incêndio não tem validade:** é o único
que precisa chegar por mais tarde que seja, e um teste fixa isso
(`estufa_server/test/push.test.js`).

**Ponte de leitura (app → nuvem).** Com energia na propriedade mas sem internet
lá, o aparelho não consegue publicar e o watchdog acusaria "sem comunicação" com
a estufa funcionando e o app mostrando tudo certo em LOCAL. Quando o app lê o
aparelho localmente **e tem internet própria** (4G), ele repassa a leitura via
`POST /leitura`: o `ultimoContatoMs` fica fresco e o falso alarme não chega a
nascer — melhor que desmenti-lo depois. É oportunista e barato (só em conexão
LOCAL, no máximo 1×/min, contra a cota do banco), e de brinde quem acompanha de
longe volta a ver os dados enquanto alguém estiver perto da estufa.

**O que continua sem solução por software:** se cair luz **e** internet e o
celular não tiver dados móveis, ninguém acorda o produtor remotamente — push
exige internet no celular, e o aparelho morreu junto. A saída real é um hub com
bateria e canal fora da banda (GSM/SMS); ver `VIABILIDADE_COMERCIAL.md`.

## Monitoramento local de alarmes em segundo plano (18/12/2026)

Implementado na edição completa do aplicativo Android. Na tela **Notificações**,
o produtor pode ativar `Monitoramento local em segundo plano`. Um serviço do
Android consulta a cada 8 segundos o `/status` dos endereços cadastrados,
diretamente no aparelho ou no Hub ESP-NOW, e mantém somente a detecção de:

- incêndio/chama;
- temperatura muito elevada;
- alarme de temperatura do processo.

O Hub não envia uma notificação Android por conta própria: ele recebe a leitura
da estufa por ESP-NOW e a oferece no mesmo formato de `/status`; o celular
consulta esse estado e gera a notificação local. Assim, o caminho funciona sem
internet e sem Firebase, mas somente enquanto o celular consegue alcançar o Hub
ou o aparelho pela rede local. Fora da propriedade, o serviço exibe que os
alarmes locais estão pausados e não gera falso alarme.

O serviço respeita os interruptores globais `Notificar` e `Tocar e vibrar`. É
opt-in, usa uma notificação permanente exigida pelo Android e não reinicia
sozinho após o celular ser reiniciado até o aplicativo ser aberto novamente.
`Forçar parada` também encerra o serviço. A sirene física continua independente.

Correções de 18/12/2026 (noite), com as regras em
`android/.../RegrasAlarmeLocal.kt` e testes em
`android/app/src/test/.../RegrasAlarmeLocalTest.kt`
(`gradlew :app:testDebugUnitTest`):

- **Tela apagada.** O serviço em primeiro plano não impede o Android de
  suspender o processador nem de pôr o Wi-Fi em economia: com a tela apagada o
  laço de 8 s parava. Agora o serviço segura uma trava de processador
  (`PARTIAL_WAKE_LOCK`) e uma de Wi-Fi enquanto está ligado. Ao ligar, o app
  também pede para sair da otimização de bateria, porque a Samsung encerra
  serviços de app otimizado; se o produtor recusar, a tela mostra o aviso.
  Custo: mais bateria, e por isso continua opt-in.
- **Hub como reserva.** Pergunta primeiro no endereço cadastrado e, se ele não
  responder, em `sentinela-hub.local` e `192.168.4.1`, só com o id conhecido,
  como o `ApiService`.
- **Estufa certa.** Resposta com `idHardware` de outro aparelho é descartada
  (a mesma regra de `_respondeuOutroAparelho`).
- **Sem aviso em dobro.** A nuvem põe no push a marca
  `sentinela:<idHardware>:<evento>` e o monitor usa a mesma. Com a mesma marca o
  Android troca um aviso pelo outro, e o monitor não publica se o do Firebase
  já está na tela. Com o app aberto, o código Dart também usa a marca.
- **Limite de fogo do aparelho.** “Temperatura muito elevada” vem do
  `riscoIncendio` que o aparelho e o Hub calculam com o ajuste deles, e não
  mais de 175 °F fixo: na versão de ajuste até 200 °F, 185 °F não é alarme.
  Firmware antigo sem o campo usa o mesmo limite (ajuste + 5 acima de 170).
- Os eventos têm os mesmos nomes da nuvem: chama (`incendio`), temperatura
  muito elevada (`temperaturaMuitoAlta`) e fora da faixa (`alarmeProcesso`).

Ainda não testado num celular real com a tela apagada por horas.

### Aviso local de aparelho sem comunicação (implementado em 19/12/2026)

> **Implementado na edição completa em 19/12/2026** (commit `e6f804c`). O texto
> abaixo é o plano original e continua valendo como descrição. O que mudou na
> implementação: o monitor local toca depois de **5 minutos** sem resposta de
> uma estufa que ele já tinha alcançado, repete **a cada minuto**, no mesmo canal
> e com a mesma etiqueta do push da nuvem (os dois não tocam um em cima do
> outro), e para quando o produtor abre a estufa no app. Do celular, falta de
> luz e o produtor saindo da propriedade parecem iguais (o Wi-Fi some nos dois);
> se o celular tiver internet por outro caminho, a nuvem desempata.

O watchdog da nuvem cobre o produtor à distância, mas o FCM precisa de internet
no celular. Há um segundo caminho útil para propriedades com internet instável:
quando o celular estiver no **mesmo Wi-Fi do ESP32**, o próprio app pode observar
que o aparelho parou de responder e publicar uma **notificação local**, sem FCM.

Isso não é uma mensagem enviada pelo ESP ao Android. É o celular que consulta o
ESP periodicamente e conclui, pela ausência de respostas, que há um problema.
Como silêncio não revela a causa, o texto deve continuar honesto:

> **Estufa sem comunicação**
> Não recebo dados há 3 minutos. Pode ser falta de energia ou falha no Wi-Fi da
> propriedade. Verifique a estufa.

### Comportamento esperado

- Reutilizar a regra visual de `SEM SINAL`: disparar depois de **3 minutos sem
  leitura válida**, nunca na primeira falha isolada.
- Gerar somente **um aviso por episódio**. Não repetir a cada sondagem.
- Ao voltar a receber leituras, encerrar o episódio e permitir um novo aviso em
  uma queda futura. O aviso de retorno deve ser silencioso ou opcional.
- Respeitar a preferência global existente de `semComunicacao`: `Notificar`
  decide se a mensagem existe e `Tocar` decide se usa o canal de alarme.
- Identificar a estufa no título e abrir a estufa correta ao tocar na
  notificação.
- Não disparar o aviso local e o push para o mesmo episódio quando os dois
  caminhos estiverem disponíveis. A deduplicação pode usar
  `idHardware + tipoEvento + inicioDoEpisodio`.
- Manter a sirene física independente. Desligar notificações no celular nunca
  pode desligar o buzzer do ESP32.

### Execução em segundo plano no Android

Timers do Flutter não são confiáveis depois que o app vai para segundo plano.
Para vigiar a rede local continuamente, a implementação deve usar um **serviço
em primeiro plano do Android** (*foreground service*) com notificação permanente,
por exemplo `Sentinela monitorando 2 estufas`.

Requisitos e limites:

- O serviço deve ser opt-in: o produtor liga `Monitoramento local em segundo
  plano` e vê claramente o custo de bateria.
- Usar o tipo e as permissões de serviço compatíveis com a versão-alvo do
  Android; validar especialmente Android 13, 14 e Samsung/One UI.
- Solicitar que o usuário retire o Sentinela da otimização de bateria apenas
  com explicação e link para a tela do sistema. Não presumir que a exceção foi
  concedida.
- Se o usuário usar **Forçar parada**, o Android interrompe o serviço; o app
  deve explicar essa limitação. Reinício automático após boot é uma decisão à
  parte e só deve existir se o usuário tiver ativado o monitoramento.
- A sondagem deve ser econômica e não competir com o polling da tela. Enquanto
  a tela estiver aberta, compartilhar o estado de `MonitorEstufas`; em segundo
  plano, consultar apenas os aparelhos cadastrados cujo endereço seja local.
- Endereço `.local` pode falhar em implementações Android em segundo plano.
  Guardar o último IP confirmado como alternativa, sem permitir que ele adote
  outro `idHardware`.

### Som, vibração e canal

O aviso local deve usar o mesmo conceito do push `semComunicacao`: alta
prioridade, vibração e, quando `Tocar` estiver ligado, o som
`alarme_estufa`. O canal deve ser separado do canal de incêndio.

O Android congela som e importância na primeira criação do canal. Se o canal
existente não puder ser reutilizado com exatamente a mesma finalidade, criar
um id versionado, por exemplo `sentinela_sem_comunicacao_local_v1`. Alterar o
som depois exige um novo sufixo. O usuário ainda pode silenciar o canal nas
configurações do sistema; o app não pode contornar essa escolha.

### O que este recurso não resolve

- Se o **roteador desligar**, o celular perde a rede que o ligava ao ESP. Ele
  ainda pode avisar que perdeu comunicação, mas não sabe se caiu o roteador, a
  energia do ESP ou ambos.
- Se o **ESP desligar antes de uma leitura**, ele não consegue enviar uma causa.
- Se o celular estiver fora da propriedade e sem internet, não existe caminho
  até ele. Para atravessar esse cenário é necessário hardware com energia de
  reserva e outro meio físico, como LoRa ou GSM onde houver cobertura.
- Um nobreak para **ESP + roteador** aumenta a disponibilidade do caminho local,
  mas não substitui sensor de tensão quando for necessário distinguir falta de
  energia de falta de internet.

### Critérios de aceite e testes

1. Com internet desligada, mas celular e ESP no mesmo Wi-Fi, as leituras locais
   continuam e nenhum aviso falso é gerado.
2. Desligando o ESP ou o roteador, surge uma única notificação após 3 minutos,
   com nome correto, som e vibração conforme as preferências.
3. App em segundo plano e tela bloqueada continuam sendo monitorados por pelo
   menos 30 minutos nos Androids de teste.
4. Ao restabelecer o aparelho, o episódio fecha; uma segunda queda volta a
   notificar.
5. Push e aviso local simultâneos não criam duas notificações do mesmo evento.
6. Duas estufas cadastradas são vigiadas separadamente; a queda de uma não muda
   o estado nem a notificação da outra.
7. IP reaproveitado pelo DHCP para outro ESP é recusado pela conferência de
   `idHardware`.
8. `Forçar parada`, modo economia de bateria, reinício do celular e canal
   silenciado têm comportamento documentado e não são apresentados como
   garantias que o Android não oferece.

## Dependências e custos

- **Projeto Firebase** (grátis) + `google-services.json` no app.
- Pacote **`firebase_messaging`** no Flutter (permissão de notificação no
  Android 13+; `POST_NOTIFICATIONS`).
- **Chave de servidor / service account** do FCM no servidor (env, fora do Git).
- **Nuvem sempre ligada.** O watchdog e o envio de push precisam de um processo
  rodando de verdade. O Render *free* dorme após ~15 min — o keep-alive ameniza,
  mas para confiar em apagão o ideal é um tier pago (ou um worker dedicado).
- Tabela nova `dispositivos` (token, estufas, `updated_at`) e uma
  `estado_notificado` por estufa para o *debounce*.

## Fases sugeridas

1. ✅ **Preferências (local, sem FCM) — FEITO.** Tela "Notificações" no menu da
   estufa com a matriz global (notificar × tocar/vibrar por evento), persistida
   com `shared_preferences`, carregada no boot. Confirmação ao desligar incêndio.
   Código em `estufa_app/lib/features/notificacoes/`
   (`models/preferencias_notificacao.dart`, `services/…_service.dart` singleton
   `PreferenciasNotificacaoService.instance`, `screens/notificacoes_screen.dart`).
   **Ainda falta desta fase:** som/vibração e supressão de banner com o app
   aberto respeitando os toggles — entra junto da Fase 3 (hoje o app só mostra
   banner visual, não toca som). E o texto de "causa incerta" no `OFFLINE`.
2. ✅ **Base FCM — FEITO.** App: `firebase_messaging` + `flutter_local_notifications`,
   canais Android (`sentinela_alertas`, `sentinela_critico`), registro do token
   por estufa (`PushNotificationService`). Servidor: `push.js` (envio via
   `firebase-admin`), tabela `push_dispositivos`, rotas
   `POST`/`DELETE /push/dispositivos` e `POST /push/teste`.
3. ✅ **Alarme e incêndio — FEITO.** `avaliarAlertas` no `POST /leitura` dispara
   **na borda de subida** (não repete enquanto o problema dura) para incêndio,
   falta de energia e alarme de temperatura, respeitando as preferências
   salvas por aparelho. Tokens recusados pelo FCM são removidos sozinhos.
4. ✅ **Watchdog de energia/comunicação — FEITO.** `watchdog.js` verifica a cada
   **1 min** os aparelhos que têm alguém inscrito no push. Passando **5 min** sem
   reportar, dispara "estufa sem comunicação" com a **mensagem de causa
   incerta** (luz ou internet); avisa de novo só quando **volta** a reportar.
   Último contato vem do estado ao vivo, com fallback no banco — assim um
   aparelho que morreu antes de um restart do servidor continua sendo vigiado.
   Rota `POST /push/verificar-silencio` roda a checagem na hora, para testar sem
   esperar os 5 minutos.

   O limite é **5 pushes perdidos** (o aparelho reporta a cada 60s). Descer mais
   que isso gera alarme falso: um roteador reiniciando ou uma reconexão de Wi-Fi
   levam 1–2 min de silêncio normal. Para afinar sem regravar o servidor, use as
   variáveis `WATCHDOG_SILENCIO_MIN` e `WATCHDOG_VERIFICACAO_MIN` (em minutos);
   valor ausente ou inválido cai no padrão.
5. ✅ **Som de alarme para incêndio — FEITO.** O alerta de incêndio precisa
   acordar alguém às 3h da manhã, e o bipe padrão de notificação dura ~2s.

   **O detalhe que decide tudo:** com o app fechado, o código Dart não roda —
   quem desenha a notificação é o Android, usando **só o que está no canal**.
   Então o que acorda o produtor é a configuração do canal, não o
   `AndroidNotificationDetails`.

   O canal `sentinela_critico_v3` usa som de 24s (`res/raw/sirene_incendio.mp3`,
   gerado por `estufa_app/tools/gerar_som_alarme.js`) com
   `audioAttributesUsage: alarm` — toca no **volume de alarme**, não no de
   notificação, que costuma ficar baixo. Mais vibração longa e `bypassDnd`.

   **Por que `_v2`:** o Android congela som e importância de um canal já
   criado. Manter o id antigo deixaria quem já tinha o app com o bipe curto
   para sempre. O id é fixado por teste (`test/push.test.js`) porque um id
   divergente entre app e servidor não gera erro nenhum — só tira o som,
   calado.

   **"Não perturbe":** `ACCESS_NOTIFICATION_POLICY` no manifesto **não basta**.
   O produtor libera numa tela do sistema, pelo botão na tela de Notificações.
   A permissão precisa vir **antes** de criar o canal, senão o Android ignora o
   `bypassDnd` em silêncio — por isso `inicializar()` pede a permissão primeiro
   e, quando o produtor libera depois, o canal é apagado e recriado. Em algumas
   versões do Android o sistema restaura os ajustes do canal apagado; nesses
   aparelhos pode ser preciso ligar na mão nas configurações.

   **Não vence o modo silencioso** do aparelho — isso exigiria mexer no
   `RingerMode`, o que o app não faz.
6. **Alarme contínuo (não feito):** tocar sem parar até alguém apertar "parar",
   como despertador. Exigiria mensagem só de dados, `fullScreenIntent`, tela
   própria e serviço em primeiro plano — e no Android 14+ o recurso é restrito
   a apps de chamada e despertador, com permissão à parte. Avaliado e adiado:
   o som longo em volume de alarme resolve a maior parte do problema.
7. **Ajustes finos:** link para abrir a estufa certa no app, eventual exceção
   de preferência por estufa.
8. **Pós-TCC — parcial:** o monitor local dos alarmes de fogo e temperatura foi
   implementado na edição completa em 18/12/2026. O watchdog de **ausência de
   comunicação por 3 minutos** continua apenas especificado e não implementado.

## Como ligar o push (configuração)

O código está pronto; falta **só a credencial no servidor**:

1. `google-services.json` → já está em `estufa_app/android/app/` (gitignored).
2. **service-account JSON** → **nunca** no Git nem no chat. No painel do Render,
   criar a variável **`FIREBASE_SERVICE_ACCOUNT`** e colar o **conteúdo do JSON**
   (aceita o JSON cru ou em base64 — o base64 evita problema com as quebras de
   linha da chave privada).

Sem essa variável o servidor sobe normal e apenas registra
`Push desabilitado: FIREBASE_SERVICE_ACCOUNT nao configurado` — o push é camada
extra, não caminho crítico.

### Verificar ponta a ponta

Com o app instalado e uma estufa cadastrada (com `idHardware` preenchido):

```
curl -X POST https://estufa-server.onrender.com/push/teste \
  -H "X-Device-Token: <a chave de acesso>" \
  -H "Content-Type: application/json" \
  -d '{"idHardware":"ESP32_XXXXXX"}'
```

Resposta traz `enviados` e `inscritos`. Se `inscritos` for 0, o app ainda não
registrou o token (abrir o app com internet e a estufa cadastrada).

## Estado atual no app

**A arquitetura push original está implementada** (24/07/2026), incluindo a
tela de preferências, o som e a vibração e a camada FCM com o app fechado — esta
última **confirmada em campo**. O monitor local dos alarmes de fogo e temperatura
foi implementado em 18/12/2026 na edição completa, e o aviso local de "sem
comunicação" em 19/12/2026 (ver acima).

### Repetição até o produtor ver (19/12/2026)

Pedido do produtor: todo alarme insiste até ele dar sinal de que viu — abrir a
estufa no app ou apertar o buzzer no aparelho. Fogo, sem comunicação e sensor
mudo repetem **a cada minuto**. Temperatura fora da faixa é a exceção: repete a
cada 90 s com um toque de 1 minuto (som `alarme_estufa_1min`, canal
`sentinela_temperatura_v2`) e, depois que o produtor reage, pausa e só volta se
a temperatura sair da faixa de novo. Vale para o push da nuvem e para o monitor
local, que conta uma notificação recente do Firebase com a mesma etiqueta como
toque, para os dois não tocarem juntos.

### Chave geral dos avisos: Normal, Silencioso, Desligado (19/12/2026)

No topo da tela de Notificações, por cima das escolhas por evento, sem
desfazê-las. Para quando o celular não pode tocar (reunião, igreja, médico):

- **Normal**: como sempre.
- **Silencioso**: só a mensagem chega, sem alarme e sem som de notificação;
  vibra se o celular estiver no vibrar. A nuvem manda por um canal silencioso.
- **Desligado**: não chega nada, nem fogo. Pede confirmação antes.

Vale em todo lugar onde um aviso é desenhado: push da nuvem, monitor local e
avisos dentro do app.

Além do proposto, foram acrescentados: som em **volume de alarme** com opção de
furar o "Não perturbe" (canal `sentinela_critico_v3`), o **watchdog de silêncio**
no servidor, o **silenciamento por estufa**, a **validade** dos avisos de
comunicação e a **ponte de leitura** — todos descritos acima.

O banner de **falta de energia foi removido**, junto com o evento separado: sem
sensor de tensão e bateria, `temEnergia` era sempre `true` e o aviso nunca
aparecia, enquanto o texto prometia um gerador que não existe. Quem cobre queda
de luz é o "sem comunicação", pela ausência de leituras — a decisão está
explicada em "Por que não existe um evento separado de falta de energia".
