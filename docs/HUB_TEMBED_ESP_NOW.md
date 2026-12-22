# Variante Hub ESP-NOW com LilyGO T-Embed CC1101 Plus

Esta é uma variante experimental e separada. Ela não substitui o firmware
normal da estufa nem a versão Beta do aplicativo. No LilyGO de testes, porém,
ela substitui o Launcher e é gravada diretamente pela USB, conforme decisão de
18/12/2026.

## Como a comunicação foi dividida

1. O ESP32 da estufa mantém todo o controle de segurança local, sensores,
   alarme e ventoinha. Nada disso depende do Hub.
2. O firmware da estufa (todas as versões desde 19/12/2026) também transmite
   leituras e recebe comandos pelo ESP-NOW (ver `firmware/README.md`).
3. O LilyGO recebe até oito estufas, guarda leituras no microSD e oferece uma
   API HTTP local compatível com o aplicativo.
4. O celular pode entrar na rede da casa ou diretamente no ponto de acesso
   `Sentinela-Hub`. Não é necessário entrar nas configurações do roteador nem
   abrir portas fornecidas pela operadora.

## O que já está implementado

- protocolo compacto versionado, com sequência e CRC32;
- descoberta por broadcast e procura de canal quando a estufa perde o Hub;
- anúncio do Hub em broadcast a cada 5 s, para a estufa achar o canal dele
  antes de qualquer leitura chegar;
- leitura de até oito aparelhos;
- rotas locais `/estufas`, `/status` e `/sincronizar`;
- nome na rede `sentinela-hub.local` (mDNS), além do IP;
- página de configuração do Wi-Fi da casa em `/` (lista de redes e senha);
- armazenamento de leituras em JSONL no microSD;
- ponto de acesso de emergência do Hub;
- tela escura (hub-0.3.x, 20/12/2026) em três páginas: início (rede, SD,
  bateria, versão), **Sinal** (RSSI ao vivo de cada estufa, para achar onde
  posicionar o Hub) e **Leituras** (valores, últimos comandos e eventos);
- roda: girar troca de página (horário avança); apertar abre o menu de
  comandos — mudar temperatura, mudar umidade, silenciar/tirar silêncio,
  desligar/ligar a ventoinha, voltar. Botão de cima: clique volta, segurar 2 s
  desliga (sono profundo); apertar de novo liga. Detalhes em
  `firmware/sentinela_hub_tembed/README.md`, seção "Telas e botões";
- bateria em ícone e %, ou símbolo de USB e carga quando ligado;
- opção de desligar o ESP-NOW (com o Wi-Fi inteiro) para carregar mais rápido,
  apertando a roda na tela inicial (hub-0.3.3, 22/12/2026); reiniciar religa;
- o Hub lembra as estufas que já ouviu (chipId e MAC) depois de reiniciar;
- **longo alcance** (LR da Espressif, 250 kbps) com estufas que também o têm
  (firmware desde 20/12/2026): uns 6 a 8 dB a mais de margem. O LR é definido
  antes de entrar no roteador, e o Hub tenta a rede de casa de novo a cada 30 s
  se cair;
- fluxo “Adicionar pelo Sentinela Hub” no aplicativo;
- o aplicativo usa o Hub sozinho como reserva da rede local (ver abaixo);
- várias estufas podem usar o mesmo endereço do Hub, diferenciadas pelo
  `idHardware`.

## Validado em bancada (18/12/2026)

Hub `hub-0.2.0` no Wi-Fi da casa (canal 8) e a estufa 215788 com a variante
ESP-NOW, atrás do repetidor da varanda, também no canal 8:

- o Hub recebe as leituras (46 bytes, a cada 10 s) e lista a estufa online,
  com temperatura, umidade, ajuste e horário corretos (NTP pelo Hub);
- o log da estufa registra `ESP-NOW: hub encontrado`;
- comandos pelo Hub chegam e são aplicados: silenciar e reativar o alarme
  foram enviados por `/sincronizar` do Hub e o `modoSilenciosoTimestamp` da
  estufa passou a ser exatamente o enviado;
- `sentinela-hub.local` resolve na rede da casa.

Ajuste de temperatura e trava da ventoinha usam o mesmo caminho, mas ainda não
foram testados pelo Hub.

## Por que o Hub mostrava “0 estufas”

Conectado ao roteador, o Wi-Fi do ESP32 entra em economia de energia: dorme
entre os beacons e perde os quadros ESP-NOW que chegam nesse intervalo. Com o
Hub ao lado da estufa e no mesmo canal, o contador ficava em zero, enquanto o
log da estufa mostrava `ESP-NOW iniciado`. O Hub agora chama
`WiFi.setSleep(false)` antes de `esp_now_init()`, como a estufa já fazia.

Para diagnosticar, a tela mostra `radio: N pacotes`, e o log serial registra
o último remetente e o RSSI:

- contador parado com o Hub ao lado da estufa: a estufa não transmite (firmware
  errado) ou o Hub não escuta;
- contador subindo e lista vazia: pacotes recusados (versão ou CRC);
- contador subindo só perto da estufa: alcance.

O ESP-NOW exige o mesmo canal nos dois aparelhos. O Wi-Fi da casa não leva os
dados; ele só fixa o canal. Um repetidor repete o canal do roteador, então
estufa no repetidor e Hub no roteador ficam no mesmo canal.

## Como o aplicativo escolhe o caminho

Cada estufa continua cadastrada com o endereço dela. O aplicativo tenta, nesta
ordem:

1. os endereços da própria estufa (nome `.local`, IP aprendido);
2. só se nenhum responder, o Hub: `sentinela-hub.local` e `192.168.4.1`
   (celular na rede `Sentinela-Hub`);
3. por último, a nuvem.

O Hub é reserva e não concorre com a estufa: a leitura dele chega com até
10 s de atraso e os comandos dão uma volta a mais pelo rádio. Pelo Hub, a
conexão continua aparecendo como LOCAL, e `ApiService.viaHub` diz que passou
por ele.

Regras de segurança:

- o Hub só é tentado para estufa com `idHardware` conhecido (cadastrado ou
  tirado do nome `sentinela-XXXXXXXXXXXX`);
- a conferência de `_respondeuOutroAparelho` recusa um Hub que só conhece
  outra estufa;
- o `ipLocal` que o Hub informa é o dele, então não é guardado como endereço
  da estufa.

Com o Hub desligado, tudo funciona como antes. Testes em
`estufa_app/test/hub_como_reserva_test.dart`.

## Limitações desta versão

- o pareamento seguro e a chave LMK do ESP-NOW ainda precisam ser concluídos;
- a senha provisória do ponto de acesso deve ser alterada antes de uso real;
- a ponte do Hub para a API em nuvem ainda não está ativa. Nesta etapa, o Hub
  fornece acesso local; a variante da estufa preserva o Wi-Fi/nuvem próprios
  da Beta quando estiverem configurados;
- estufa cadastrada pelo “Adicionar pelo Sentinela Hub” fica sem a chave de
  acesso, e por isso sem nuvem. Prefira manter o cadastro direto da estufa;
- o IP que o roteador entrega ao Hub pode mudar. Use `sentinela-hub.local`;
- o sinal medido na bancada, dentro de casa, ficou entre -88 e -94 dBm. Sem
  longo alcance perdia a maior parte das leituras; com ele (20/12/2026),
  chegaram 7 de 7 em 70 s a −88 a −91 dBm. Ainda é perto do limite: instalar o
  Hub mais perto das estufas, ou partir para LoRa no próximo hardware
  (`docs/PCB.md`, "Próximos aparelhos");
- o Hub não leva a configuração da ventoinha (`ventoinhaConfig`): o pacote de
  rádio não tem o campo. Ajuste, umidade, silêncio, trava e ventoinha
  ligada/desligada passam;
- `/sincronizar` do Hub não pede chave: qualquer um na rede de casa pode mandar
  comando. Ver `docs/AUDITORIA.md` §2.19;
- não instalar esta variante em uma estufa de produção sem testar antes os
  comandos de ajuste e ventoinha pelo Hub.

## Gravação no LilyGO de testes

O Launcher foi removido a pedido do produtor porque a execução por ele estava
instável. Grave `firmware.factory.bin` pela USB no endereço `0x0`; essa imagem
contém bootloader, a tabela `partitions_ffat.csv` e o aplicativo. Os arquivos do
cartão SD não são apagados, mas o Bruce e o Launcher deixam de existir na flash
interna até serem reinstalados.

## Pastas

- `firmware/sentinela_esp32/espnow.ino`: rádio da estufa, ligado por padrão (sai com `-DSENTINELA_SEM_ESPNOW`);
- `firmware/sentinela_hub_tembed`: projeto PlatformIO do LilyGO;
- `firmware/sentinela_radio_protocol.h`: protocolo compartilhado;
- `estufa_app/lib/features/hub`: descoberta/adicionamento pelo Hub.
