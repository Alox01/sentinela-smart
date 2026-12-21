# Convenções do projeto

Regras que valem para qualquer um que mexa neste repositório. Existem porque
**cada uma já foi quebrada pelo menos uma vez**, e o estrago só apareceu depois.

## Git

- **Mensagens de commit em inglês**, no imperativo, descrevendo o *porquê* — não
  o *o quê*, que o diff já conta.
- **Nunca `git add .` nem `git add estufa_app`.** O Flutter regenera
  `estufa_app/{linux,macos,windows}/flutter/generated_*` a cada build, e esses
  arquivos **não entram em commit**. Estagie caminho por caminho
  (`git add estufa_app/lib docs/…`).
- **Nada de segredo versionado:** `.env`, `google-services.json` e a credencial
  do Firebase estão no `.gitignore` e devem continuar fora.
- Branch de trabalho: `test/http-local-device` — é dela que o Render publica.

## Build

### Três pastas de distribuição

Desde 16/12/2026, os arquivos entregues ficam em
`Downloads/Sentinela Smart - versoes`, separados assim:

1. **Estável — até 165 °F:** versão já aprovada para uso. App e firmware padrão
   são sempre entregues juntos.
2. **Beta:** recebe primeiro mudanças novas de interface, relatório, controle e
   firmware. Pode ter defeito e existe para validação antes de promover uma
   mudança para as outras duas pastas.
3. **Fogo alto — até 200 °F:** mesma base aprovada da Estável, mas app e
   firmware são compilados juntos com teto de 200 °F. O app pede confirmação
   acima de 165 °F.

Uma mudança comum, como o filtro do relatório ou um ícone, entra primeiro na
Beta. Depois de aprovada, vai para Estável e Fogo alto. Nunca misture o app de
uma pasta com o firmware da outra: o teto da interface, dos botões e do corte da
ventoinha precisa concordar.

**Todo APK novo feito para teste deve ser copiado, na mesma execução do build,
para a pasta `2 - Beta - para ir testando (pode ter defeito)`.** Não deixe a
versão nova apenas em `build/app/outputs`: é a pasta Beta de Downloads que o
produtor usa para encontrar e instalar o que está em validação. Copie ARM64 e
32 bits com a data no nome; não leve o x86_64, que serve somente ao emulador.

Antes de qualquer APK, rode `git branch --show-current`. A branch
`tcc-versao-simplificada` é apenas o registro da banca e não gera mais arquivo
para instalação. O desenvolvimento e os três builds saem da linha completa
iniciada em `test/http-local-device`.

**APK** — o `--dart-define` é obrigatório. Sem ele o app sobe com a nuvem
desconfigurada e **toda estufa aparece OFFLINE**, incluindo o simulador:

```
flutter build apk --release --dart-define=CLOUD_API_URL=https://estufa-server.onrender.com
```

Esse comando gera **um APK só, com as três arquiteturas dentro** — 64,6 MB, dos
quais o celular usa um terço. Para instalar num aparelho de verdade, prefira
separado por arquitetura:

```
flutter build apk --release --split-per-abi --dart-define=CLOUD_API_URL=https://estufa-server.onrender.com
```

Saem três, em `build/app/outputs/flutter-apk/`:

| Arquivo | Tamanho | Para quem |
|---|---|---|
| `app-arm64-v8a-release.apk` | 23,7 MB | **qualquer celular Android dos últimos ~8 anos** — é este |
| `app-armeabi-v7a-release.apk` | 21,4 MB | aparelho antigo, 32 bits |
| `app-x86_64-release.apk` | 25,3 MB | emulador no PC |

Na dúvida sobre o aparelho: `adb shell getprop ro.product.cpu.abi`.

**Não use mais `ESCOPO_TCC=true`.** O recorte serviu somente para a apresentação
e foi aposentado. Os APKs atuais usam o aplicativo completo.

O APK único continua servindo para **mandar para alguém sem perguntar o modelo
do celular** — ele instala em qualquer um, ao custo dos 40 MB que sobram.

**Firmware** — o `arduino-cli` não está no PATH; ele vem dentro da instalação da
IDE do Arduino:

```
"…/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe" compile --fqbn esp32:esp32:esp32 firmware/sentinela_esp32
```

Saudável: ~86% do flash, ~15% da memória. Salto grande = alguma biblioteca
entrou sem querer.

Para atualizar pela página `192.168.4.1/atualizar`, entregue somente
`sentinela_esp32.ino.bin` (binário da aplicação, cerca de 1,2 MB). O arquivo
`sentinela_esp32.ino.merged.bin` de 4 MB é uma imagem completa para gravação
por cabo e a biblioteca OTA do aparelho o recusa. O arquivo principal colocado
em Downloads deve ser sempre o `.ino.bin`, nunca o `.merged.bin`.

**Duas versões: padrão (ajuste até 165 °F) e fogo alto (até 200 °F)**
(07/12/2026). Há produtor que sobe o ajuste até 200 e, se um dia ele comprar,
leva esta versão. É **o mesmo código**, com uma chave de build no firmware e
outra no app, e os dois vão sempre **em par**:

```
arduino-cli compile --fqbn esp32:esp32:esp32 --build-property "compiler.cpp.extra_flags=-DSENTINELA_TETO_AJUSTE_F=200" firmware/sentinela_esp32
flutter build apk --release --split-per-abi --dart-define=CLOUD_API_URL=https://estufa-server.onrender.com --dart-define=TETO_AJUSTE_F=200
```

No firmware, o teto vale para os botões e para a nuvem, e o **corte da
ventoinha acompanha o teto**. Com o corte em 165 e ajuste em 190, a ventoinha,
que é o que levanta o fogo, pararia aos 166. O incêndio continua no
`limiteFogoF` (ajuste + 5 acima de 170). No app, passar de 165 para 166 **pede
confirmação** uma vez. Os agendamentos, no app completo, pedem confirmação ao
salvar acima de 165. Não passa de 200 porque é o `LIMITE_TEMPERATURA_MAX` do
servidor; acima disso a leitura inteira é recusada. Um `static_assert` no
sketch impede compilar fora de 165..200. O aparelho informa o teto em
`tetoAjusteF`, em `/status`, `/dados` e no envio para a nuvem: é como saber,
de longe, qual das duas versões está gravada. O CI roda os testes do app nas
duas versões.

**Testes** — servidor: `node --test "estufa_server/test/*.test.js"`.
App: `flutter test` dentro de `estufa_app`. Firmware: as regras puras
(`firmware/sentinela_esp32/logica_controle.h`) têm teste em
`firmware/testes/`, que roda no CI com g++. Esta máquina não tem compilador C++
para o PC; o compilador do ESP32 confere ao menos a sintaxe:
`xtensa-esp32-elf-g++ -std=gnu++17 -fsyntax-only -Wall -Wextra -Werror -I firmware/sentinela_esp32 firmware/testes/teste_logica_controle.cpp`
(fica em `%LOCALAPPDATA%/Arduino15/packages/esp32/tools/esp-x32/*/bin`).

**Flutter fixo em 3.44.4 — na máquina e no CI** (06/12/2026). O CI usava o
`stable` solto; quando saiu o 3.47, que marca `package:flutter/material.dart`
como obsoleto (troca por `material_ui`), o `flutter analyze` passou a reprovar
o app inteiro lá, enquanto aqui seguia limpo. O job do app ficou vermelho
vários commits seguidos só por isso. Agora a versão está em
`flutter-version` no `.github/workflows/ci.yml`. **Atualizar o Flutter é
decisão, não acidente:** sobe na máquina e no CI juntos, e, se for 3.47 ou
depois, no mesmo passo os imports de `material.dart` viram `material_ui` —
senão o vermelho volta. CI vermelho no app passa a querer dizer código
quebrado.

**Durante incêndio, comando pela nuvem não chega ao aparelho** (decisão do
produtor, 07/12/2026). Com chama ou temperatura de incêndio, o firmware para de
buscar comandos na nuvem: silenciar, travar a ventoinha ou mudar o ajuste pelo
app longe da estufa fica na fila até o fogo acabar. **Não é defeito:** quem
calaria a sirene de longe não está vendo o fogo, e quem está perto precisa
ouvi-la. Pela rede local (`/sincronizar`) e pelo botão preto continua valendo.
O motivo escrito antes no código (o HTTPS travar o laço) deixou de existir com
a nuvem no núcleo 0; a regra ficou pelo motivo novo.

**O firmware é um sketch em abas.** Globais e protótipos ficam no
`sentinela_esp32.ino`: o Arduino junta as abas depois dele, em ordem
alfabética, e uma global declarada numa aba não seria vista pelas anteriores.
Regra nova que é só conta vai para `logica_controle.h`, com teste.

## Domínio (erros que parecem bug e não são)

### Pontos dos gráficos do relatório

O gráfico mostra a primeira leitura real de cada hora. Leituras intermediárias
só entram quando temperatura/umidade passa para alta ou baixa, ou quando começa
um alarme. Todo ponto desenhado tem bolinha e tooltip; hora sem leitura não cria
ponto. Um desvio que continua não repete bolinhas a cada 10 minutos.
Temperatura e umidade são ligadas por segmentos diagonais retos, apenas para
indicar a tendência entre duas medições; não há curva suavizada. A linha
tracejada do ajuste permanece em degraus, porque o ajuste realmente muda de uma
vez.

### Cadastro e edição da estufa

- No primeiro cadastro, o nome da estufa fica na mesma tela da rede e da senha
  do Wi-Fi. Ao concluir a configuração (ou pegar acesso de um aparelho já
  configurado), o app cadastra a estufa automaticamente, sem voltar a pedir
  nome, endereço e outro toque em `Salvar`.
- Nome e `IP ou endereço` aparecem juntos somente em `Editar estufa`, aberto
  pelos três pontinhos. Convites já trazem esses dados e a demonstração usa os
  seus valores próprios, portanto nenhum desses caminhos expõe o formulário
  antigo.

### Controles de alarme e ventoinha

- Toque curto mantém a ação temporária: alarme pausado por 10 minutos e
  ventoinha travada por até 5 minutos. Outro toque no alarme pausado encerra o
  silêncio imediatamente, inclusive quando o primeiro comando ainda está sendo
  confirmado. O comando de destravar tem timestamp mais novo e vence o de
  travar quando os dois chegam ao aparelho.
- Segurar por 3 segundos alterna o estado permanente. O alarme usa
  `buzzerAtivo`; a ventoinha usa `ventoinhaAtiva`. Ambos sobrevivem ao reinício
  do aparelho e usam timestamp LWW.
- A tela diferencia os estados: ligado com cor viva, pausado/travado em laranja
  e desligado permanente apagado e riscado.
- A legenda do alarme usa `Ligado` quando está disparando, `Armado` quando está
  ativo sem disparo, `Travado · X min` durante o silêncio temporário e
  `Desligado` após o comando permanente. A contagem vem do aparelho.
- A ventoinha usa `Ligada`, `Armada` quando está habilitada mas o termostato não
  pede o relé, `Travada · X min` no toque curto e `Desligada` somente no comando
  permanente. Arrastar a página sobre qualquer botão não executa comando.
- As instruções de toque curto e pressão de 3 segundos ficam sempre abaixo dos
  dois controles. O retorno dos comandos aparece no topo da tela para continuar
  visível mesmo quando o produtor está com a página rolada para baixo.
- No controle automático, a ventoinha liga em `ajuste - 0,5 °F` e desliga em
  `ajuste + 0,5 °F` por padrão, comparando a leitura com decimal (o mesmo que a
  conta antiga em inteiro, 1 abaixo e 1 acima, dava com o arredondamento). O
  produtor muda os dois no app (menu da estufa → Ventoinha), em passos de
  0,5 °F: ligar de 0,5 a 5 abaixo, desligar de 0 a 5 acima. O botão `Padrão`
  volta ao que o firmware relata em `ventoinhaConfigPadrao`. A trava de 5
  minutos é somente do toque curto manual; a espera de 5 minutos após chama é
  uma proteção separada.
- `ventoinhaConfig` (`ligaAbaixo`, `desligaAcima`, `recuperacao`) viaja num
  campo só, com um `ventoinhaConfigTimestamp` para as três, e fica gravado no
  aparelho. Pelo Hub não é enviado (o pacote de rádio não tem o campo).
- Recuperação após resfriamento forte: ao chegar a `ajuste - 20 °F`, entra em
  ciclo de 5 minutos ligada e 2 minutos desligada. O modo fica memorizado mesmo
  depois que recupera parte da temperatura e só termina em `ajuste - 1 °F`;
  então volta ao controle automático normal. O produtor pode desligar a
  recuperação no app; desligada, ela sai na hora, mesmo no meio de um ciclo. Trava manual, chama, sensor mudo e
  limite máximo continuam tendo prioridade. O app mostra `Recuperação` e
  `Pausa recuperação` com o tempo restante.

- **`Push nuvem -> HTTP 401` pode ser o banco pausado, não chave errada**
  (14/10/2026). O Supabase do plano gratuito **pausa o projeto** depois de dias
  sem atividade. Com o banco fora, a consulta da chave do aparelho volta vazia,
  a nuvem cai na comparação com a chave universal — que o aparelho não manda,
  ele manda a dele — e responde **401**, exatamente como se a chave estivesse
  errada. Antes de mexer em chave, abra o painel do Supabase e veja se o projeto
  está **pausado**; se estiver, "Resume project" resolve e os dados voltam
  inteiros. **Risco de banca:** confirmar o painel na véspera, e deixar o
  aparelho ligado reportando nos dias anteriores, porque é o tráfego dele que
  evita a pausa.

- **Temperatura em Fahrenheit de propósito.** O produtor pensa em °F; converter
  para Celsius "para ficar certo" quebra a leitura dele.
- **Número de versão do firmware não sobe sozinho.** Reiniciou em `1.0` em
  04/08/2026 e só muda quando o produtor pede — ele diz *o que está na mão de
  alguém*, não *o que mudou no código*, que o `git log` já conta. Versões citadas
  em documentos antigos (`v1.16.0`, `v1.18.0`, `v1.24.0`…) são da numeração de
  bancada, listada em `HISTORICO_FIRMWARE.md`, e não existem mais como alvo de
  gravação.
- **Umidade não vira evento no relatório** (11/08/2026). Ela continua sendo
  medida, guardada e desenhada no gráfico, que tem aba própria — mas "umidade
  abaixo do ajuste" se repetia a estufada inteira e empurrava para fora da tela o
  que diz alguma coisa: alarme, mudança de ajuste, queda de conexão. Numa estufa
  de secagem, ficar muito abaixo do ajuste **é o objetivo do processo**.
- **A umidade tem ajuste no aparelho desde 09/09/2026, e ele não aciona nada.**
  Os botões mexem no alvo **do que o visor está mostrando** — umidade se está na
  umidade, temperatura se está na temperatura. Antes, entrar em ajuste jogava o
  visor de volta para a temperatura, e quem estava olhando a umidade concluía que
  tinha errado o botão. O número continua sendo **registrado, nunca atuado**: ele é
  a linha tracejada do gráfico de umidade e o que o app sincroniza, e nenhuma
  decisão do aparelho olha para ele.
- **Durante o ajuste no aparelho, nenhum aviso sai para a nuvem — nem fogo**
  (11/09/2026, decisão do produtor). Enviar é bloqueante, e enviar no meio do
  gesto parava o segurar-para-subir. A **sirene local toca na hora** de qualquer
  jeito, porque ela não trava nada; o que espera é só o aviso para quem não está
  na estufa. O alerta **não se perde**: fica pendente e sai no primeiro laço
  depois do ajuste, com o alvo já no valor final — e passar do ponto e voltar no
  mesmo ajuste não manda nada, porque nada mudou. **Teto de 30 s**
  (`ESPERA_MAX_ALERTA_NO_AJUSTE_MS`): sem ele, um botão preso manteria o ajuste
  aberto para sempre, e o aviso de fogo nunca sairia.
- **Umidade nunca dispara alarme.** Só temperatura e fogo — e, desde
  06/12/2026, o **sensor de temperatura mudo** por 5 min (30 s até 07/12/2026), que conta como alarme
  de temperatura (intermitente, silenciável, segue o interruptor da sirene). Isso vale também na
  **aparência**: no relatório da estufada a umidade sai como `registro`, em
  cinza, e não com a marca vermelha de quem acionou alarme. Ela chegou a sair
  vermelha, no meio das linhas de "Alarme acionado", e a estufada parecia ter
  tido dezessete emergências que nunca existiram. Numa estufa de secagem a
  umidade ficar muito abaixo do ajuste é **o objetivo do processo**.
- **Desvio de temperatura é mais de 8 °F acima do ajuste ou 5 °F ou mais
  abaixo — em todo lugar** (8 dos dois lados desde 14/09/2026; o de baixo virou
  5 em 06/12/2026, decisão do produtor). A **umidade segue 8 % dos dois lados**.
  Vale para a sirene e o aviso no celular (só temperatura), o LED, o gráfico, os
  eventos do relatório e a gravação antecipada no banco. **As fronteiras são
  diferentes de propósito:** acima, 8 exato ainda é normal e 9 é desvio; abaixo,
  **5 exato já é desvio** (decisão do produtor) e 4 é normal. Com ajuste de 90:
  fora a partir de 99 ou de 85. Os lugares: `margemF` e `MARGEM_ABAIXO_F`
  (firmware; a comparação em `logica_controle.h`, com teste), `temperaturaForaDaFaixa` / `umidadeForaDaFaixa` em
  `margem_ajuste.dart` (app — a única conta, usada pelo
  `detector_oscilacao.dart` e pelos dois gráficos), `TOLERANCIA_TEMP` / `TOLERANCIA_TEMP_ABAIXO` / `TOLERANCIA_UMID`
  (`logica.js`) e `LIMITE_*` (`storage_policy.js`). Mudar um sem os outros é o
  defeito que já aconteceu três vezes: uma tela chamando de desvio o que o
  aparelho trata como normal. Duas coisas somam ou sobem acima da margem de
  propósito: a **folga da acomodação** (até +8 por 5 min depois de mudar o
  ajuste, somada aos dois lados) e o nível **crítico** do relatório (mais de
  20, dos dois lados).
- **O aparelho é a fonte da verdade.** O app espelha o que ele reporta, não emite
  um segundo parecer.
- **O botão preto cala a sirene e trava a ventoinha no mesmo toque — de
  propósito** (06/12/2026, explicado pelo produtor). Parece acoplamento
  indevido: num alarme de temperatura baixa, silenciar também para a ventoinha,
  que é justamente o que esquentaria a estufa. Mas o que o produtor faz em
  seguida é **pôr lenha**, e para abrir a fornalha a ventoinha precisa estar
  parada. Um toque só é o gesto certo. Nos outros alarmes não atrapalha: com
  temperatura alta o termostato já deixou a ventoinha parada (1 °F acima do
  ajuste), e com fogo ela para de qualquer jeito. O esquecimento depois da
  lenha é coberto pela trava que **solta sozinha em 5 min**
  (`TEMPO_MAXIMO_TRAVA_VENTOINHA_MS`). Caso conhecido e aceito: se a ventoinha
  já estava travada quando o alarme toca, o toque de silenciar a destrava.
  **Exceção:** na espera de 5 min depois que o sensor de chama libera, o toque
  **encerra a espera** em vez de travar — o produtor está pedindo a ventoinha de
  volta. Os dois pontos piscando no visor marcam os dois casos.
- **O interruptor da sirene é sobre o ALARME**, não sobre todo som: apitos de
  confirmação tocam mesmo com ela desligada, e a notificação do celular é canal
  separado, com preferências próprias.

## Rádio: Wi-Fi, ESP-NOW e longo alcance

Regra nascida de 21/12/2026, quando o modo de configuração parou de criar a rede
`Sentinela-Config` e ninguém percebeu por um dia (história em
`HISTORICO_FIRMWARE.md`, 21/12). Vale para a estufa e para o Hub.

- **O que se muda no rádio fica guardado.** O núcleo Arduino deixa o Wi-Fi em
  modo persistente: `esp_wifi_set_protocol`, canal e outras escolhas vão para a
  memória do driver e voltam em todo boot — inclusive depois de gravar outro
  firmware, porque a NVS não é apagada na atualização. Desfazer a linha no
  código não desfaz o que já está gravado no aparelho.
- **Uma interface contamina a outra.** O longo alcance (`WIFI_PROTOCOL_LR`)
  ligado no STA acabou valendo também no AP. AP em LR **sobe sem erro**
  (`softAP()` devolve `true`) e é invisível para celular e PC.
- **Todo `softAP()` vem logo depois de fixar o AP em 11b/g/n:**

  ```cpp
  esp_wifi_set_protocol(WIFI_IF_AP, WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G |
                                        WIFI_PROTOCOL_11N);
  WiFi.softAP(...);
  ```

  O CI confere isso (`firmware/testes/conferir_radio.sh`): firmware que usa
  `WIFI_PROTOCOL_LR` e chama `softAP` sem essa linha no mesmo arquivo não passa.
- **`softAP()` devolver `true` não prova nada.** A prova é a rede aparecer numa
  busca de verdade (celular ou `netsh wlan show networks` com busca forçada).
- **Mexeu no rádio, testa os três caminhos no aparelho, com o firmware dele:**
  1. conecta no Wi-Fi da casa e fala com a nuvem;
  2. o Hub recebe leituras (e o comando de volta chega);
  3. o modo de configuração (verde + vermelho) cria a rede e a página abre.

  O terceiro é o que se esquece, porque ninguém o usa no dia a dia.
- **Teste de bancada não substitui o aparelho.** O primeiro teste de 21/12, num
  LilyGO, passou porque o programa de teste usava `WiFi.persistent(false)` —
  desligando justamente o que causava a falha. Programa de teste de rádio usa a
  mesma configuração de Wi-Fi do firmware, ou testa o próprio firmware.
- **Desligar o ESP-NOW antes de desmontar o Wi-Fi** (`pararEspNow()`):
  `WiFi.disconnect(true)` desfaz o ESP-NOW por baixo, e a flag
  `espNowIniciado` ficaria mentindo.

## Onde vai um arquivo novo

Convivem duas organizações no app, porque uma migração começou e parou:
`features/<assunto>/` e as pastas por camada na raiz (`screens/`, `services/`,
`widgets/`, `models/`). Sem destino declarado, cada um decide sozinho —
e já aconteceu: uma tela nova criou `features/home/screens/` porque a pasta não
existia, sem que isso fosse decisão de ninguém.

**O destino é `features/`.** Regra de bolso:

- **Tem dono claro?** (agendamento, notificações, monitoramento, aparelho, home,
  relatório) → `features/<assunto>/` — com `models/`, `screens/`, `services/`,
  `widgets/` dentro, conforme precisar.
- **Serve a todo mundo?** (`api_service`, `isar_service`, `monitor_estufas`, as
  entidades do Isar) → fica onde está, na raiz. É infraestrutura, não assunto.
- **Na dúvida entre dois assuntos**, escolha o que *usa*, não o que *parece*.

**Migração por oportunidade, nunca em bloco.** Mover arquivo em massa produz um
commit gigante que ninguém revisa e apaga o histórico de quem mexeu no quê. Ao
tocar num arquivo da raiz que tem dono claro, mova-o **no mesmo commit** se for
barato; se não for, deixe.

O que sobrou na raiz hoje (`screens/`, três widgets) é legado, não
modelo a seguir.

## Plataformas: Android e iOS, mais nada

**Decidido em 04/08/2026.** A web saiu, e junto foram `linux/`, `macos/` e
`windows/`, que existiam só porque o Flutter os cria.

O que a web custava, e que agora não existe: um **banco em memória inteiro**
escrito à mão (`isar_service_web`, 316 linhas) mais uma segunda cópia dentro do
próprio `isar_service_native` (22 desvios `kIsWeb`), três pares
`_web`/`_io`/`_stub`, cinco modelos `_web` e um caminho separado de formulário. E
o preço apareceu no mesmo dia: remover o backup exigiu editar os dois lados do
banco, e a remoção automática levou junto o `_limparHistoricoAntigo` do lado web.
O `analyze` pegou — mas o lado que ninguém executava foi quem quase quebrou a
retenção do lado que todo mundo executa.

Além disso a web nunca poderia contar a história do sistema: **no navegador não
existe rede local com o aparelho**, então ela seria só a nuvem — o contrário do
edge-first que o projeto defende.

**iOS é alvo declarado, e ainda não existe de fato.** A pasta `ios/` é o
esqueleto que o Flutter criou. Para valer, falta: `GoogleService-Info.plist`
(push), `NSLocalNetworkUsageDescription` e `NSBonjourServices` no `Info.plist`
(sem isso o iOS **bloqueia mDNS e a rede local**, e o app só falaria com a
nuvem), um Mac para compilar e conta de desenvolvedor. Nada disso é obstáculo de
código — mas quem mexer no app deve saber que **iOS hoje não é testado**.

**Consequência boa e imediata:** sumiu a armadilha de `estufa_app/{linux,macos,
windows}/flutter/generated_*` reaparecer modificado a cada build e entrar em
commit sem querer. Ela já pegou duas vezes.

## Arquivos gerados (`.g.dart`)

Os `.g.dart` do Isar são **versionados de propósito** — ~8.500 linhas, 38% do
app. Não é descuido: eles precisam estar em sincronia com os modelos, e já houve
incidente de código gerado desatualizado derrubando o app no boot
(`IsarError: Collection id is invalid`).

Portanto: **ao mexer numa entidade do Isar, regenere e commite junto.**

```
dart run build_runner build --delete-conflicting-outputs
```

Não confundir com os `generated_*` de `linux/macos/windows`, que o Flutter
regera a cada build e **não entram em commit**.

## Onde está o plano

- `AUDITORIA.md` — dívida técnica, com caixas de progresso. **É a fila de
  trabalho.**
- `HANDOFF.md` — estado geral e o que falta.
- `PLANO_POS_TESTES.md` — testes de campo e resultados.

Marque a caixa **no mesmo commit** da mudança. Documento que diz "feito" sobre
trabalho que não existe é pior que documento nenhum — já aconteceu aqui.

## Trabalho em partes

O projeto é grande demais para uma tacada só, e trabalho longo demais erra mais
perto do fim. Então:

- **Uma tarefa por vez**, ou em áreas que não se cruzam. Duas frentes na mesma
  tela dão conflito silencioso.
- **Quem escreve não verifica.** Conferir o próprio trabalho tende a acreditar em
  si mesmo; a conferência vale mais vinda de fora.
- **Mutação de teste se desfaz com cópia, nunca com `git checkout`.** Provar que
  um teste pega a regressão exige estragar o código de propósito — e desfazer
  isso com `git checkout -- arquivo` **apaga todo o trabalho não commitado
  daquele arquivo**, não só a estragadinha. Já aconteceu aqui, e custou a
  reconstrução de uma tela inteira. Copie antes, restaure da cópia.
- **Refatoração precisa de prova de que nada mudou** — inventário antes/depois,
  a suíte inteira, e um teste de fumaça que exercite o caminho real.

## Tabelas de cura no aplicativo

O menu da tela de monitoramento oferece três tabelas de cura para consulta
offline: folha solta/grampo por bulbo úmido, folha solta/grampo por umidade
relativa e ar forçado recirculador por umidade relativa. As imagens foram
enquadradas e tratadas para leitura, mas preservam a identificação visual da
JTI como fonte do material.

Essas tabelas são **material de apoio**, não uma curva automática nem uma
prescrição a seguir sem avaliação. A própria tela informa que os valores não
substituem a observação das folhas, das condições da estufa e a orientação
técnica. O aplicativo não usa esses dados para alterar ajustes por conta
própria.
