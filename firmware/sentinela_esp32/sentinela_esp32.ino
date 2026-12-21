/*
  Sentinela Smart - firmware do ESP32 (controlador local + camada de rede)

  Baseado no controlador standalone (DHT22, botoes, display, LEDs, buzzer),
  mantendo toda a logica local intacta - ela continua funcionando mesmo sem
  Wi-Fi (edge-first). Acrescenta por cima uma camada de rede que fala o contrato
  do app (docs/CONTRATO_API.md):

    GET  /status        -> estado completo (status + config)
    GET  /  e  /dados   -> formato simples compativel com o app
    POST /sincronizar   -> ajustes com token e Last-Write-Wins por campo

  Dependencias (Arduino Library Manager):
    - DHT sensor library (Adafruit)
    - TM1637Display (Avishay Orpaz)
    - ArduinoJson v7+ (Benoit Blanchon)
  Placa: ESP32 (framework Arduino).

  Abas (o Arduino junta todas num arquivo so antes de compilar: esta primeiro,
  as outras em ordem alfabetica). Por isso as variaveis globais e os prototipos
  ficam AQUI - numa aba, uma global so seria vista pelas abas depois dela.
    sentinela_esp32.ino  configuracao, pinos, estado, setup, cao de guarda, loop
    rede.ino             tarefa da nuvem no nucleo 0, Wi-Fi, mDNS
    modo_config.ino      ponto de acesso de configuracao, pagina, OTA
    ajustes.ino          alvos, margens, NVS, mudanca de alerta
    nuvem.ino            push da leitura, chave, comandos pendentes, diario
    alarme.ino           relogio, fase, fogo, silencio, sirene, token
    http.ino             rotas /status, /dados, /sincronizar
    controle.ino         botoes, sensores, termostato, ventoinha, saidas
    visor.ino            TM1637
    espnow.ino           radio para o Sentinela Hub (sai com -DSENTINELA_SEM_ESPNOW)
    logica_controle.h    regras puras, testadas no PC (firmware/testes/)

  ATENCAO:
    1. WIFI_SSID e WIFI_PASS abaixo sao apenas o valor DE FABRICA, usado ate
       alguem configurar o aparelho.
    2. Depois de gravado, da para trocar de rede sem computador: segure o VERDE
       e o VERMELHO juntos por 3 s, conecte na rede "Sentinela-Config" e abra o
       app (ou o navegador). O que for salvo ali fica na NVS e tem precedencia.
    3. NAO ha o que preencher em DEVICE_TOKEN. O aparelho gera a propria chave
       no primeiro boot e o app a le dele, com o PIN do visor. Ninguem digita
       chave em lugar nenhum.
*/

#include <esp_task_wdt.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <esp_netif.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <time.h>
// O radio para o Sentinela Hub (ESP-NOW) vem ligado em todas as versoes: custa
// ~12 KB de memoria e, sem Hub por perto, so escuta. Para um binario sem ele,
// compilar com -DSENTINELA_SEM_ESPNOW (ver firmware/README.md). A marca antiga,
// -DSENTINELA_ESPNOW, continua aceita.
#if !defined(SENTINELA_SEM_ESPNOW) && !defined(SENTINELA_ESPNOW)
#define SENTINELA_ESPNOW
#endif
// Os includes ficam aqui porque os prototipos que o Arduino gera para as abas
// usam estes tipos e vem antes da primeira funcao.
// esp_wifi.h fora do #ifdef: o modo de configuracao fixa o protocolo do AP
// mesmo sem o radio do Hub.
#include <esp_wifi.h>
#ifdef SENTINELA_ESPNOW
#include <esp_now.h>
#include "../sentinela_radio_protocol.h"
#endif
#include <esp_system.h>
#include <Update.h>
#include <DHT.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <TM1637Display.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include "logica_controle.h"

// ===================== CONFIG (preencher) =====================
const char* WIFI_SSID       = "SUA_REDE_WIFI";
const char* WIFI_PASS       = "SUA_SENHA_WIFI";
// Deixe como esta. Ate a 1.19.0 esta constante tinha de casar com um campo
// "Chave de acesso" no app; desde a 1.20.0 o aparelho gera a propria chave no
// primeiro boot e o app a le por `/config/identidade`, e na v1.25.0 o campo
// saiu do app de vez. O valor abaixo e reconhecido como "de fabrica" no setup e
// substituido por uma chave aleatoria - preenche-lo a mao so serve para gravar
// varios aparelhos com a MESMA chave, que e o contrario do que se quer.
// Vazio libera comandos sem token, e so faz sentido em bancada.
const char* DEVICE_TOKEN    = "COLE_AQUI_O_MESMO_TOKEN_DO_APP";
// O id do aparelho e gerado do chip (MAC) no setup -> unico por ESP, sem
// precisar configurar nada. Cada aparelho vira o seu na nuvem (status por
// aparelho). Ex.: "ESP32_A1B2C3".
// Reiniciado em 1.0 em 04/08/2026, por decisao do produtor: a numeracao anterior
// ia ate 1.26.0 e era de bancada, contando cada experimento. A de agora e a do
// produto, e comeca quando o aparelho esta pronto para ser usado de verdade.
//
// NAO INCREMENTAR SOZINHO. O produtor avisa quando a versao muda - o numero
// passou a significar "o que esta na mao de alguem", e nao "o que mudou no
// codigo", que e o que o git ja conta. O historico antigo, com o motivo medido
// em campo de cada mudanca, esta em docs/HISTORICO_FIRMWARE.md.
//
// Continua sendo o unico jeito de saber, pelo /status, o que um aparelho em
// campo esta rodando - por isso ele existe e aparece no app.
const char* VERSAO_FIRMWARE = "1.0";
// URL da nuvem: para onde o aparelho empurra as leituras (historico + acesso
// remoto) e de onde ele busca os ajustes feitos pelo app quando o celular esta
// longe da propriedade. Deixe "" para operar so na rede local.
const char* CLOUD_URL = "https://estufa-server.onrender.com";
const unsigned long PUSH_INTERVAL_MS = 60000;  // envia uma leitura a cada 1 min
// Mais frequente que o push: e o tempo que o produtor espera entre mexer no app
// de longe e a estufa obedecer. Nao diminua muito: cada busca e um handshake
// HTTPS que segura o loop por 1-2 s, tempo que falta ao controle local.
const unsigned long COMANDOS_INTERVAL_MS = 20000;

// Prazos de toda conversa com a nuvem. Sem eles, o aperto de mao TLS herdava o
// padrao da biblioteca - 120 s - e o laco inteiro ficava parado esse tempo com o
// servidor gratuito acordando: sem ler botao, sem atualizar o visor, sem
// atender o app pela rede local. Numa emergencia seria pior: a sirene tocando e
// o botao de silencio morto por dois minutos.
//
// Estourar o prazo nao perde nada. O envio e a busca se repetem no proximo
// ciclo, e a propria tentativa ja acorda o servidor - a seguinte encontra ele de
// pe. O aparelho segue decidindo sozinho enquanto isso; e o ponto do edge-first.
const unsigned long TIMEOUT_HANDSHAKE_S = 4;     // em SEGUNDOS: e a unidade da biblioteca
const unsigned long TIMEOUT_CONEXAO_MS = 3000;
const unsigned long TIMEOUT_RESPOSTA_MS = 3000;

// Quanto um alerta pode esperar o produtor terminar de ajustar. Nao e o tempo
// normal de espera - esse e o proprio fim do ajuste, 5 s depois do ultimo
// toque. E o teto para quando o ajuste nao termina: um botao preso ou em curto
// seguraria o modo de ajuste aberto para sempre, e com ele o aviso de fogo.
const unsigned long ESPERA_MAX_ALERTA_NO_AJUSTE_MS = 30000;
unsigned long alertaRetidoDesdeMs = 0;
// =============================================================

// ---- Pinos (mapa de referencia) ----
#define DHTPIN 32
#define DHTTYPE DHT22
DHT dht(DHTPIN, DHTTYPE);

// A temperatura vem do DS18B20, nao do DHT22. A sonda dele e selada e fica
// dentro da estufa, no meio do fumo; o DHT22 mede a umidade em outro ponto.
// Ler as duas no mesmo sensor seria descrever um lugar so e chamar de dois.
#define SENSOR_TEMP 23
OneWire barramentoTemp(SENSOR_TEMP);
DallasTemperature sensorTemp(&barramentoTemp);

#define SENSOR_LUZ 35
const bool SENSOR_LUZ_ATIVO_LOW = true;

#define BOTAO_BUZZER 13
#define BOTAO_VERDE 4
#define BOTAO_VERMELHO 33

#define LED_ALERTA 26
#define LED_UMIDADE 27
// O GPIO 14 ficou livre: era o LED de controle, que saiu em 09/09/2026 quando o
// rele assumiu a funcao dele (MONTAGEM_DEFINITIVA.md). O firmware parou de
// escreve-lo em 06/12/2026. Nao reaproveitar sem ler aquele documento: ele solta
// um pulso no boot e e ADC2, que nao funciona com o Wi-Fi ligado.
#define BUZZER 25

// Saida da ventoinha da fornalha. O GPIO nao fala com o rele direto: 3,3 V nao
// apagam o optoacoplador do modulo, que e alimentado em 5 V e dispara em nivel
// baixo - o rele ficava colado para sempre. Entre os dois ha um NPN (BC547) com
// 1 k na base, que inverte o sinal: GPIO em HIGH satura o transistor, puxa o IN
// do modulo para o GND e fecha o contato. Por isso HIGH = ventoinha ligada.
// O 16 nao e pino de boot nem de flash, e no reset ele nasce baixo: a ventoinha
// nunca parte sozinha.
#define RELE_VENTOINHA 16

// Quanto a temperatura precisa afastar do ajuste para a ventoinha entrar e para
// ela sair, em decimal e com a leitura sem arredondar. O produtor muda os dois
// pelo app (Ventoinha, no menu da estufa); estes sao o padrao de fabrica, que
// o botao "Padrao" do app devolve.
//
// Versao pessoal: o padrao liga com 0,5 F abaixo do ajuste e desliga ao chegar
// nele (ajuste 110: liga em 109,5, desliga em 110,0). Nas outras versoes o
// padrao desliga 0,5 acima (110,5).
const float VENTOINHA_LIGA_ABAIXO_PADRAO_F = 0.5f;
const float VENTOINHA_DESLIGA_ACIMA_PADRAO_F = 0.0f;
float ventoinhaLigaAbaixoF = VENTOINHA_LIGA_ABAIXO_PADRAO_F;
float ventoinhaDesligaAcimaF = VENTOINHA_DESLIGA_ACIMA_PADRAO_F;
// Desligada, a ventoinha fica so no termostato mesmo com a estufa muito fria.
bool recuperacaoAtiva = true;
// Um carimbo para as tres: vao juntas do app, num campo so (ventoinhaConfig).
long long ventoinhaConfigTimestamp = 0;
// A leitura sem arredondar, so para o termostato. Visor, app e alarmes
// continuam com o inteiro.
float temperaturaFDecimal = 0;

// Teto do que se pode PEDIR. Vale para os botoes do aparelho e para o que
// chega da nuvem, porque os dois passam por definirTemperaturaAlvo().
//
// Ha duas versoes deste firmware, e a diferenca e so este numero:
//   - padrao: 165 F, decisao do produtor de 16/10/2026 (o topo da cura);
//   - fogo alto: 200 F, para o produtor que sobe o ajuste ate la (existe,
//     infelizmente, e decisao de 07/12/2026). Compila com
//     --build-property "compiler.cpp.extra_flags=-DSENTINELA_TETO_AJUSTE_F=200"
// O aplicativo tem a mesma chave (--dart-define=TETO_AJUSTE_F=200) e la, acima
// de 165, pede confirmacao. Aparelho e app vao em par: app de 165 com firmware
// de 200 so nao deixa subir pelo celular; o contrario mostra 180 na tela e o
// aparelho corta para 165.
//
// 200 e o maximo porque e o LIMITE_TEMPERATURA_MAX do servidor: acima disso ele
// recusa a leitura inteira (a configuracao vai junto) e a telemetria para.
#ifndef SENTINELA_TETO_AJUSTE_F
#define SENTINELA_TETO_AJUSTE_F 165
#endif
static_assert(SENTINELA_TETO_AJUSTE_F >= 165 && SENTINELA_TETO_AJUSTE_F <= 200,
              "teto do ajuste fora de 165..200 (o servidor recusa acima de 200)");
const int ALVO_MAXIMO_F = SENTINELA_TETO_AJUSTE_F;

// Piso do que se pode PEDIR. Existe pelo mesmo motivo do teto, e por um defeito
// que custou 14 horas de historico em 21/10/2026: os botoes levaram o ajuste a
// 55 F, o servidor recusava abaixo de 60 e o aplicativo tambem nao oferecia
// menos. So o aparelho ficou de fora, e um ajuste que ele aceitava a nuvem
// recusava.
//
// O piso virou 50 F em 21/10/2026, por decisao do produtor, e foi movido nos
// TRES lugares de uma vez - aqui, em `ajusteTemperaturaMinimoF` no aplicativo e
// em `LIMITE_TEMPERATURA_MIN` no servidor (`sync.js` e `agendamentos.js`).
// Mover em dois e esquecer o terceiro e exatamente o defeito que esta linha
// existe para impedir.
//
// O estrago nao foi um comando recusado - foi TODA a telemetria parar. O envio
// de leitura leva a configuracao vigente junto, entao o servidor devolvia 400 e
// descartava a leitura inteira, a cada minuto, em silencio. Do lado de fora
// parecia falta de internet, e o aparelho estava com a rede perfeita
// (`segundosSemRede: 0`).
const int ALVO_MINIMO_F = 50;

// Teto do que se pode SUPORTAR. Acima disto a ventoinha nao liga e, se
// estiver girando, para na hora - sem consultar a histerese, o prazo minimo
// nem a trava do botao.
//
// Existe como rede de baixo de propositao: a decisao normal de ligar vem de
// ledControleLigado, calculado la em atualizarEstadoTemperatura(). Se um dia
// um defeito de codigo deixar essa variavel ligada com a estufa a 170 F, a
// ventoinha continuaria soprando ar na fornalha - que e exatamente o que
// transforma temperatura alta em incendio. Esta trava le a temperatura e
// decide sozinha, sem depender de nenhuma outra conta estar certa.
//
// Acompanha o teto do ajuste, e nao 165 fixo: a ventoinha e o que levanta o
// fogo. Com o corte em 165 e ajuste em 190, ela pararia aos 166 e a estufa
// nunca chegaria ao que foi pedido. Na versao padrao os dois sao 165, como
// sempre foram. O incendio continua sendo do limiteFogoF() (ajuste + 5 acima
// de 170), que fica acima deste corte nas duas versoes.
const int TEMPERATURA_LIMITE_VENTOINHA_F = ALVO_MAXIMO_F;
bool ventoinhaLigada = false;
unsigned long ultimaTrocaVentoinhaMs = 0;

// Recuperacao depois de uma queda grande de temperatura. Ao entrar 20 F ou
// mais abaixo do ajuste, limita o sopro continuo: 5 min ligada, 2 min parada,
// ate recuperar a faixa normal (alvo - 1 F). O estado e deliberadamente local
// e nao sobrevive a reinicio: a primeira leitura valida reentra se ainda estiver
// frio. Trava manual, chama, sensor mudo e teto de seguranca continuam acima.
const int RECUPERACAO_ENTRA_ABAIXO_F = 20;
const int RECUPERACAO_SAI_ABAIXO_F = 1;
const unsigned long RECUPERACAO_LIGADA_MS = 5UL * 60 * 1000;
const unsigned long RECUPERACAO_PAUSA_MS = 2UL * 60 * 1000;
bool modoRecuperacaoVentoinha = false;
bool pausaRecuperacaoVentoinha = false;
unsigned long faseRecuperacaoDesdeMs = 0;

// Ventoinha travada desligada pelo botao do buzzer. Serve para o produtor parar
// so a ventoinha enquanto poe lenha ou mexe na fornalha, sem desligar o
// aparelho. E so isso: travar e destravar. NAO existe "ligada na mao" - apertar
// de novo devolve o comando ao ajuste, e e ele que decide se ela gira agora.
// Nao sobrevive a um reinicio: religar o aparelho destrava.
bool ventoinhaBloqueada = false;
bool ventoinhaAtiva = true;

// A trava se solta sozinha depois deste prazo, e o motivo e esquecimento.
// Travada e esquecida, a ventoinha nunca mais gira: a estufa esfria, a fase
// atrasa e a estufada se perde - e o unico aviso sao os dois pontos piscando
// no visor, que ninguem ve de longe nem de noite. Esquecer e barato de
// acontecer e caro de descobrir, entao o prazo existe como rede.
//
// Soltar a trava NAO liga a ventoinha: devolve o comando ao ajuste, que decide
// pela temperatura, como se o produtor tivesse apertado o botao de novo. Se a
// estufa estiver quente, ela segue parada.
const unsigned long TEMPO_MAXIMO_TRAVA_VENTOINHA_MS = 5UL * 60 * 1000;

// Espera minima entre PARTIDAS do contator. So para ligar: desligar e
// instantaneo, sempre, porque desligar e o lado da seguranca.
//
// Voltou em 25/10/2026, depois de o produtor travar o aparelho em campo. O
// prazo de 30 s que existia aqui saiu em 21/10 a pedido dele, e o historico do
// firmware registrou o risco: "se o contator comecar a bater seguido, e aqui
// que se volta, e um prazo curto de uns 5 s cortaria a batida sem o atraso".
// O caso previsto era a temperatura parada na fronteira da histerese. O que
// aconteceu foi mais direto: dois toques no botao preto em poucos segundos
// invertem a trava duas vezes, abrindo e fechando o contator - duas partidas
// de um motor de 1 a 3 CV a centimetros da placa. O transitorio travava o
// ESP32, e so saia tirando da tomada.
//
// Cinco segundos, e nao trinta: o que incomodava era atrasar o que o produtor
// acabara de mandar. Cinco nao se percebe no uso e nao deixa a batida nascer.
const unsigned long ESPERA_ENTRE_PARTIDAS_MS = 5000;

// Depois que o sensor de chama volta ao normal, a ventoinha espera 5 min para
// poder ligar de novo (06/12/2026, pedido do produtor). Chama e o sinal de que o
// fogo saiu da fornalha, empurrado pelo ar que ela sopra - e o sensor parar de
// ver nao quer dizer que a brasa espalhada apagou. Religar na hora devolveria o
// sopro justamente para o que acabou de escapar.
//
// Vale qualquer que tenha sido o motivo - fogo de verdade ou falha do sensor:
// o aparelho nao sabe distinguir, e errar para o lado parado e o barato.
//
// Conta a partir da ULTIMA vez que o sensor liberou: chama que pisca reinicia a
// espera a cada volta. So o sensor de chama; a temperatura de incendio ja tem
// a histerese do termostato, que so religa com a estufa bem abaixo do ajuste.
// Sobrevive a reinicio - ver esperaChamaGravada logo abaixo.
//
// O botao preto encerra a espera (06/12/2026, pedido do produtor): quem esta
// na estufa e viu que o fogo esta sob controle nao precisa ficar 5 min parado.
// Encerrar devolve a decisao ao termostato - nao liga na mao, como em todo o
// resto do botao. Com a chama ainda acusando, o toque nao encerra nada: a
// espera nem comecou, e o fogo para a ventoinha de qualquer jeito.
const unsigned long ESPERA_APOS_CHAMA_MS = 5UL * 60 * 1000;
// Instante em que o sensor de chama liberou. Zero = sem espera em curso.
unsigned long chamaLiberadaEmMs = 0;

// A espera sobrevive a reinicio (06/12/2026). Chama perto do contator e
// justamente o momento em que uma queda de tensao - ou o cao de guarda -
// reinicia o aparelho, e sem isto a espera sumia: a ventoinha voltava a soprar
// logo depois do boot, no fogo que acabara de escapar.
//
// Fica gravado "ha chama pendente" desde a DETECCAO, e nao so quando ela
// libera: se o aparelho reinicia com a chama acesa e ela apaga durante o boot,
// o sensor ja sobe limpo e nenhuma transicao avisaria. Apaga quando a espera
// acaba, sozinha ou no botao preto.
//
// Ao ligar com a marca, a espera recomeca CHEIA, 5 min a partir do boot: o
// aparelho nao sabe quanto tempo ficou desligado nem quanto ja tinha passado,
// e errar para o lado parado e o barato. Chama que pisca nao gasta a flash:
// so grava quando a marca muda.
bool esperaChamaGravada = false;

extern Preferences prefs;  // declarado mais abaixo, junto da config

void gravarEsperaChama(bool pendente) {
  if (pendente == esperaChamaGravada) return;
  esperaChamaGravada = pendente;
  prefs.begin("sentinela", false);
  prefs.putBool("esperaChama", pendente);
  prefs.end();
}
// Instante em que a trava foi posta. Zero quer dizer destravada, mesmo idioma
// de ultimaTrocaVentoinhaMs.
unsigned long ventoinhaBloqueadaDesdeMs = 0;

// Os dois pontos do visor piscam enquanto ela esta travada. E o unico aviso de
// que ela nao vai ligar sozinha - sem ele, a estufa esfriaria e todo mundo
// acharia que o aparelho quebrou.
const unsigned long INTERVALO_PISCA_PONTOS_MS = 600;
unsigned long ultimoPiscaPontos = 0;
bool pontosAcesos = false;

#define DISPLAY_CLK 18
#define DISPLAY_DIO 19
TM1637Display display(DISPLAY_CLK, DISPLAY_DIO);

WebServer server(80);

// ---- Estado local (do controlador original) ----
bool ultimoBuzzer = HIGH;
bool ultimoVerde = HIGH;
bool ultimoVermelho = HIGH;

bool estavelBuzzer = HIGH;
bool estavelVerde = HIGH;
bool estavelVermelho = HIGH;

unsigned long debounceBuzzer = 0;
unsigned long debounceVerde = 0;
unsigned long debounceVermelho = 0;

const unsigned long debounceDelay = 80;

unsigned long ultimoTempoLeitura = 0;
unsigned long tempoInicioUmidade = 0;
unsigned long ultimoTempoAjuste = 0;
unsigned long ultimoPiscaAjuste = 0;
unsigned long ultimoTempoBuzzer = 0;

const unsigned long intervaloLeitura = 2500;
const unsigned long tempoMostrarUmidade = 10000;
const unsigned long tempoSairAjuste = 5000;

// Segurar repete. O app usa 200 ms no BotaoContinuo, e aqui os mesmos 200 ms
// pareciam depressa demais - o motivo e o visor: ele pisca a cada
// intervaloPiscaAjuste (400 ms), entao a 200 ms o numero mudava duas vezes por
// lampejo e outras duas com o visor apagado. O produtor via saltos de quatro em
// quatro, sem enxergar onde parar. No celular o numero fica aceso e o mesmo
// ritmo se le com calma.
//
// Casado com o piscar: um valor por lampejo, todos visiveis.
const unsigned long INTERVALO_REPETICAO_MS = 400;
unsigned long ultimaRepeticaoVermelho = 0;
unsigned long ultimaRepeticaoVerde = 0;

// Quanto tempo sem mexer antes de gravar. Antes a gravacao so acontecia ao sair
// do ajuste, 5 s depois do ultimo toque, e um corte de energia nesse intervalo
// levava o ajuste junto.
const unsigned long ESPERA_APOS_ALTERACAO_MS = 1500;
const unsigned long intervaloPiscaAjuste = 400;
// Quanto o visor fica apagado logo ao entrar no ajuste: curto o bastante para
// o numero aparecer em seguida, longo o bastante para o olho pegar a resposta.
const unsigned long APAGADO_AO_ENTRAR_AJUSTE_MS = 120;
const unsigned long intervaloBuzzer = 1000;
const unsigned long duracaoBuzzer = 180;

bool displayAjusteLigado = true;
bool mostrandoUmidade = false;
bool modoAjuste = false;

bool alertaLuz = false;
bool alertaTemperatura = false;
bool buzzerLigadoAgora = false;
bool ledControleLigado = false;

// Silencio com prazo, espelhando TEMPO_SILENCIO do servidor (logica.js): o
// alarme volta sozinho depois de 10 min se a temperatura continuar fora. Guarda
// o instante-limite em millis() (nao no relogio NTP) para funcionar mesmo sem
// hora sincronizada. 0 = nao silenciado.
const unsigned long TEMPO_SILENCIO_MS = 10UL * 60UL * 1000UL;
unsigned long silencioAteMillis = 0;

// Que fogo ja estava acontecendo quando o silencio comecou. E so esse que o
// silencio cobre: quem aperta o botao esta dizendo "ja sei DESTE fogo", e nao
// "nao me avise de fogo por 10 minutos". As duas causas andam separadas porque
// sao noticias diferentes - a chama pegou no papel, ou a estufa inteira passou
// do limite de fogo.
bool luzCobertaPeloSilencio = false;
bool tempIncendioCobertaPeloSilencio = false;

// Leituras em numeros inteiros: o display tem 4 digitos e as casas decimais do
// DHT22 nao acrescentam nada util para o produtor.
int temperaturaF = 0;
int umidade = 0;

// Dois sensores, duas flags. Perder a umidade nao pode derrubar o alarme de
// temperatura, que e a funcao central do aparelho - e antes, com um sensor so,
// derrubava.
// Conversao do DS18B20 em andamento: pedida em lerSensores(), recolhida em
// colherTemperaturaSePronta(). A 10 bits ela leva ~190 ms; 220 da folga.
const unsigned long ESPERA_CONVERSAO_MS = 220;
unsigned long conversaoPedidaEmMs = 0;
bool conversaoPendente = false;

bool leituraOk = false;
// Ja houve alguma leitura boa de temperatura desde o boot? `temperaturaF` guarda
// a ultima, e e com ela que o filtro dos 185 F compara.
bool temperaturaJaLida = false;
// A leitura anterior foi descartada como reinicio do DS18B20. Ver
// logica::descartarComoReinicioDoSensor().
bool ultimaLeituraDescartada = false;
bool umidadeOk = false;
// A ultima leitura do DHT22 falhou. Separado de `umidadeOk` porque antes da
// primeira leitura os dois sao falsos, e so um deles e defeito.
bool umidadeFalhou = false;

// Sensor de temperatura mudo. Sem leitura, o aparelho para a ventoinha e zera o
// alarme de temperatura - e ate aqui era SO isso: o visor mostrava 0, o app
// dizia "Sem leitura de temperatura", e quem estava na estufa nao ouvia nada.
// A fornalha ficava sem ventilacao, a estufa esfriava, e o alarme de fogo por
// temperatura ficava cego junto - sobrava so o sensor de chama.
//
// Toca intermitente, como o alarme comum: e "va ver", nao "corra". Segue as
// mesmas regras dele - silencio de 10 min no botao preto e o interruptor da
// sirene de temperatura -, porque e falha do controle de temperatura, nao fogo.
//
// 5 min de falha seguida antes de tocar (decisao do produtor, 07/12/2026; ate
// ali eram 30 s). Nunca na primeira falha: uma conversao perdida por ruido no
// fio (o contator chaveia 220 V perto dele) nao e sensor morto. Vale tambem
// para o sensor que nunca respondeu desde que o aparelho ligou.
// A espera e SO da sirene e do aviso: a ventoinha para e o visor mostra E1 na
// primeira falha, como sempre.
const unsigned long TEMPO_SENSOR_MUDO_PARA_ALARME_MS = 5UL * 60UL * 1000UL;
// Instante da primeira falha da sequencia atual. Zero = ultima leitura foi boa.
unsigned long falhaTempDesdeMs = 0;
bool alertaSensorMudo = false;

int temperaturaAlvoF = 76;
// Margem do alarme de temperatura, ASSIMETRICA desde 06/12/2026 (decisao do
// produtor): MAIS DE 8 F acima do ajuste, ou 5 F OU MAIS abaixo. Antes eram 8
// dos dois lados; so o de baixo mudou.
//
// As fronteiras tambem sao diferentes de proposito: acima, 8 exato ainda e
// normal e 9 toca; abaixo, 5 exato ja toca. Com ajuste de 90: 99 ou 85.
// Mudar um destes sem os outros lugares (CONVENCOES.md, "Desvio") e o defeito
// que ja aconteceu tres vezes.
int margemF = 8;
const int MARGEM_ABAIXO_F = 5;

// Acomodacao apos mudar o alvo: a estufa leva tempo para alcancar o ajuste
// novo, e alarmar nesse caminho seria acusar um problema que o proprio
// produtor causou. A folga acompanha o tamanho da mudanca (mexer 1 grau nao
// pode perdoar um desvio de 20) e vale por um tempo. Espelha a mesma regra do
// app. Incendio NUNCA e afetado: seguranca nao se acomoda.
// 5 min: medido na estufa real, que alcanca um alvo 10-15 F acima em menos que
// isso. Precisa ser igual ao do app e do simulador.
const unsigned long TEMPO_ACOMODACAO_MS = 5UL * 60UL * 1000UL;
const int FOLGA_ACOMODACAO_MAX = 8;
unsigned long acomodacaoAteMillis = 0;
int folgaAcomodacao = 0;

// Ajustes guardados na memoria nao-volatil (NVS): sem isso, uma queda de
// energia devolvia o alvo ao padrao de fabrica no meio de uma estufada - o
// produtor recuperava a luz e a estufa voltava aquecendo para o alvo errado.
// O silencio do alarme NAO e guardado de proposito: apos um reinicio o alarme
// deve voltar a valer.
Preferences prefs;
bool configSuja = false;
uint32_t configRevisao = 0;
unsigned long ultimoSalvamentoConfig = 0;
const unsigned long INTERVALO_SALVAR_CONFIG_MS = 5000;

// ---- Novo: ajuste de umidade e timestamps para o Last-Write-Wins ----
// O hardware nao controla umidade fisicamente (sem umidificador), mas registra
// o ajuste que o app envia para exibir e reportar. Os timestamps sao epoch ms,
// vindos do app; iniciam em 0 para que o primeiro comando sempre venca.
int umidadeAlvo = 90;
long long tempTimestamp = 0;
long long umidTimestamp = 0;
long long modoSilenciosoTimestamp = 0;

// Buzzer do alarme de TEMPERATURA: o produtor pode desliga-lo (ha quem nao
// aguente o bipe durante a estufada). Fogo NUNCA e afetado - o sensor de chama
// e a temperatura de incendio (limiteFogoF()) sempre tocam. So o alarme de temperatura
// comum cala. Persistido em NVS; LWW pelo buzzerTimestamp.
bool buzzerTemperaturaAtivo = true;
long long buzzerTimestamp = 0;

// Quando a trava da ventoinha mudou por ultimo, pelo botao ou pelo app. E o LWW
// da trava: um comando do app que chega pela nuvem 20 s depois nao desfaz um
// toque no botao mais novo que ele. Nao persiste, como a propria trava.
long long ventoinhaBloqueadaTimestamp = 0;
long long ventoinhaAtivaTimestamp = 0;

unsigned long ultimaTentativaWifi = 0;
const unsigned long intervaloReconexaoWifi = 15000;

// ---- Recuperacao do radio, sem reiniciar o aparelho ----
//
// Repetir WiFi.begin() recupera queda simples de sinal e NAO recupera radio
// travado: sobre uma pilha que ficou num estado intermediario, begin() nao faz
// nada, e o aparelho fica fora da rede ate alguem tirar da tomada. Depois de
// algumas tentativas sem sucesso, o radio e desmontado e montado de novo.
//
// ESP.restart() nao entra nesta escada, em nenhum degrau. Reiniciar e APAGAR o
// aparelho: o visor morre, a sirene cala e o rele abre enquanto o chip sobe.
// Numa estufa com fogo aceso isso e pior do que ficar sem aplicativo - o
// termostato e o alarme sao locais e seguem funcionando sem rede nenhuma. Se o
// radio nao voltar, o aparelho continua cuidando da estufa; so o app se perde.
const int TENTATIVAS_ATE_REMONTAR_RADIO = 4;
int tentativasWifiSeguidas = 0;
unsigned long wifiCaiuEmMs = 0;
// Remontar e um corte de energia do radio seguido de religar. As duas metades
// ficam em passadas diferentes do laco: dormir entre elas pararia o controle,
// que e justamente o que nao pode parar.
bool radioDesligadoParaRemontar = false;
unsigned long radioDesligadoEmMs = 0;
const unsigned long PAUSA_REMONTAGEM_MS = 300;
// Quantas vezes o radio precisou ser remontado desde que o aparelho foi
// gravado. Fica na memoria permanente porque o diario e so RAM: sem isto, um
// aparelho que se recupera sozinho de madrugada nao deixa rastro nenhum, e
// "parece que esta bom" nao se distingue de "aconteceu tres vezes".
unsigned int remontagensDoRadio = 0;
// O que se faz UMA vez por boot ao entrar na rede (relogio, rede aprendida, IP
// fixo). Antes so acontecia se a PRIMEIRA tentativa desse certo; quando a rede
// so aparecia depois, o relogio nunca era acertado.
bool redePreparada = false;
// Por que a ultima tentativa de Wi-Fi falhou, dito pelo proprio radio. Escrito
// pela tarefa de eventos do Wi-Fi, lido pelo laco e pela pagina de configuracao:
// sem isto, "nao conectou" nao tinha causa nenhuma a mostrar.
volatile uint8_t motivoFalhaWifi = 0;
unsigned long ultimoPushNuvem = 0;
// Ultimo estado de emergencia ja enviado, para detectar a borda e empurrar na
// hora em que algo comeca (ou termina), em vez de esperar o ciclo de 1 min.
bool ultimoFogoEnviado = false;
bool ultimoAlarmeEnviado = false;
unsigned long ultimaBuscaComandos = 0;
unsigned long ultimaTentativaMdns = 0;
String idHardware;  // definido no setup a partir do chip (unico por ESP)
String nomeLocal;   // ex.: sentinela-a1b2c3 -> http://sentinela-a1b2c3.local
bool mdnsAtivo = false;
const unsigned long intervaloTentativaMdns = 15000;

// --- Configuracao de rede em tempo de execucao ---
// Wi-Fi e chave saem da NVS; as constantes do topo viram apenas o valor de
// fabrica, usado enquanto ninguem configurou pelo modo de configuracao. Sem
// isto, trocar de roteador exigiria regravar o firmware com um computador.
String wifiSsid;
String wifiPass;
String tokenAparelho;
// Chave anterior, guardada SO enquanto a nuvem nao souber da nova. A rotacao
// precisa provar posse da antiga; sem guardar, gerar chave nova trancaria o
// proprio aparelho fora da nuvem. Apagada assim que a troca e aceita.
String chaveAnterior;
bool chaveRegistradaNaNuvem = false;
// A tarefa de rede descobriu algo sobre a chave e pede ao laco que grave.
volatile bool pedidoGravarChave = false;

// Guardado para poder medir a folga de pilha dela em /dados.
TaskHandle_t tarefaNuvemHandle = NULL;

// Diario das ultimas linhas, lido em /log quando nao ha cabo. Ver registrar().
const int LOG_LINHAS = 24;
String diario[LOG_LINHAS];
int diarioProx = 0;
// Agora o laco e a tarefa de rede escrevem aqui, cada um no seu nucleo, e o
// navegador le em /log. Sem tranca, uma escrita no meio de uma leitura entrega
// um texto que acabou de ser liberado da memoria - e isso reinicia o aparelho.
SemaphoreHandle_t trancaDiario = NULL;

// Protege o estado que os DOIS nucleos escrevem: os alvos com seus carimbos de
// tempo e as marcas de chave. Ate agora so o diario tinha tranca, e o resto
// andava por coincidencia.
//
// O caso que motiva: aplicarAjustes() e chamada pela tarefa de rede (nucleo 0,
// comando vindo da nuvem) e pelo /sincronizar (nucleo 1, comando da rede
// local). Ela faz le-compara-escreve em `long long`, que no ESP32 sao DOIS
// armazenamentos de 32 bits. Duas chamadas no mesmo instante podem deixar
// metade de um carimbo atualizada - e um carimbo com a metade alta absurda faz
// TODO comando futuro ser ignorado ate o proximo reinicio, em silencio.
//
// Regra de ordem, para nao travar: quem segura esta tranca pode pedir a do
// diario (registrar() faz isso), nunca o contrario. E NADA de I/O com ela na
// mao - as funcoes de rede copiam o que precisam e soltam antes do HTTPS.
SemaphoreHandle_t trancaEstado = NULL;

void travarEstado() {
  if (trancaEstado != NULL) xSemaphoreTake(trancaEstado, portMAX_DELAY);
}

void soltarEstado() {
  if (trancaEstado != NULL) xSemaphoreGive(trancaEstado);
}

// IP fixo (opcional). Vazio = DHCP, que e o normal. Existe porque em muita
// propriedade o roteador e do provedor e o produtor nao tem acesso para fazer
// reserva de DHCP - sem isto, so restaria reconferir o IP a cada queda de luz.
String ipFixo;
String gatewayFixo;
String mascaraFixa;
// Gateway e mascara que o roteador entregou na ultima conexao por DHCP. Servem
// de base quando o produtor fixa um IP sem informar os dois - ele nao tem por
// que saber esses numeros, e o roteador ja os disse ao aparelho.
String gatewayAprendido;
String mascaraAprendida;

// --- Modo de configuracao (ponto de acesso) ---
// Entra segurando o VERDE e o VERMELHO juntos por 3 s: quem nao esta na frente
// do aparelho nao abre a pagina. Sai sozinho depois de um tempo ocioso, para um
// modo aberto por engano nao ficar exposto ate alguem lembrar.
// Responder a QUALQUER consulta de nome com o proprio IP e o que faz o celular
// abrir a pagina sozinho ("conectar-se a rede"), como num Wi-Fi de hotel. Sem
// isto o produtor teria que digitar 192.168.4.1 de cabeca.
DNSServer dnsServer;
const byte PORTA_DNS = 53;
const char* NOME_AP_CONFIG = "Sentinela-Config";
const unsigned long TEMPO_SEGURAR_CONFIG_MS = 3000;
// Quanto tempo os dois podem parecer soltos sem que a contagem recomece. Um
// unico digitalRead solto zerava tudo, e sem nada na tela dizendo - a pessoa
// continuava segurando achando que estava em 2,5 s quando estava em 0,3.
//
// Era 150 ms ate 21/12/2026. Em campo, segurando verde + vermelho, o apito
// demorava a sair e os LEDs nao ficavam acesos direito: falha de contato ou mao
// escorregando por mais de 150 ms recomecava a contagem. 400 ms ainda exige
// segurar de proposito. Cada tentativa vai para o /log (ver modo_config.ino).
const unsigned long TOLERANCIA_SOLTURA_MS = 400;
// Quanto tempo segurar QUALQUER botao para sair do modo de configuracao. Nao e
// toque: o aparelho fica na estufa, e um esbarrao no meio do preenchimento
// custaria refazer os 3 s da combinacao e reconectar o celular na rede dele.
const unsigned long TEMPO_SAIR_CONFIG_MS = 1500;
unsigned long algumBotaoDesdeMs = 0;
// Entrar exige segurar dois botoes por 3 s, entao no instante em que o modo
// abre a mao AINDA esta em cima deles. Sem esperar a soltura, os mesmos dedos
// que abriram fechariam 1,5 s depois - o modo piscaria e ninguem entenderia por
// que. So conta para sair depois que todos ficarem soltos uma vez.
bool botoesSoltosDesdeQueEntrou = false;
const unsigned long TEMPO_CONFIG_OCIOSO_MS = 5UL * 60UL * 1000UL;
bool modoConfig = false;
// PIN de emparelhamento: 4 digitos sorteados a cada entrada no modo de
// configuracao e mostrados no visor. E o que prova que quem pede a chave esta
// OLHANDO o aparelho - sem ele, o ponto de acesso e aberto e qualquer um ao
// alcance do wifi naquele momento levaria a chave. O visor tem 4 digitos, entao
// o PIN cabe nele inteiro; a chave longa, nao.
//
// 4 digitos bastam porque o PIN e temporario: vale so enquanto o modo de
// configuracao durar (que ja expira sozinho), so na rede local, e morre depois
// de poucos erros. Mesmo racional do pareamento de Bluetooth.
int pinConfig = -1;
int tentativasPin = 0;
const int MAX_TENTATIVAS_PIN = 5;
unsigned long comboConfigDesdeMs = 0;
// Ultima vez que os dois estavam mesmo apertados. Serve para nao desistir da
// contagem por causa de um chacoalho do contato ou de um dedo que escorrega.
unsigned long ultimoComboPressionadoMs = 0;
// Quantas vezes o contato falhou dentro da tolerancia nesta tentativa, e se a
// leitura anterior estava solta. So para o registro.
unsigned int falhasContatoCombo = 0;
bool comboSoltoNaVoltaAnterior = false;
unsigned long ultimaAtividadeConfig = 0;

// --- Liga/desliga a sirene de temperatura no proprio aparelho ---
// Segurar SO o botao do buzzer por 3 s alterna `buzzerTemperaturaAtivo`. Existe
// porque o interruptor do app e global (vale para todas as estufas): desligar
// uma so estufa e uma decisao tomada na frente daquele aparelho, e o produtor no
// meio da lavoura pode nao ter celular, sinal, nem internet. Fogo nunca e
// afetado - so a sirene de temperatura cala.
const unsigned long TEMPO_SEGURAR_BUZZER_MS = 3000;
unsigned long buzzerSeguradoDesdeMs = 0;
bool buzzerAlternadoNesteAperto = false;

// Prototipos explicitos: o gerador automatico do Arduino as vezes nao monta a
// assinatura certa para funcoes que recebem tipos do ArduinoJson.
void aplicarAjustes(JsonObjectConst entrada, JsonArray aplicadas,
                    JsonArray ignoradas);
void buscarComandosNuvem();
const char* motivoDoReinicio();
void prepararConexaoNuvem(WiFiClientSecure &cliente, HTTPClient &http);
void sincronizarChaveNuvem();
bool estadoDeAlertaMudou();
void carregarConfigPersistida();
void salvarConfigSeNecessario();
bool botaoRepetindo(int pino, unsigned long &ultimaRepeticao);
void definirTemperaturaAlvo(int novoAlvo);
void definirUmidadeAlvo(int novoAlvo);
void ajustarAlvo(int passo);
int margemVigente();
int margemVigenteAbaixo();
void atualizarEstadoTemperatura();
bool estaSilenciado();
void silenciarPorPrazo();
void reativarAlarme();
void verificarSegurarBuzzer();
void confirmarAlternanciaBuzzer(bool ligou);
long long nowMs();
void iniciarMdns();
void aplicarIpFixoSeCouberNaRede();
void verificarModoConfig();
void entrarModoConfig();
void descartarAjusteAcidental();
void sairModoAjuste();
void handleConfigPagina();
void handleConfigSalvar();
void guardarRedeAprendida();
void handleConfigIdentidade();
void prepararRedeConectada();
void marcarChaveRegistrada();
void aoPerderWifi(arduino_event_id_t evento, arduino_event_info_t info);
const char* textoMotivoFalhaWifi(uint8_t motivo);
void aplicarVentoinha();
void ligarCaoDeGuarda();
void colherTemperaturaSePronta();
void forcarReescritaVisor();
void tarefaNuvem(void* _);
void gravarPendenciasDeChave();
uint8_t pontosDoVisor();
void registrar(const String& linha);
void handleLog();
void handleAtualizarUpload();
void handleAtualizarFim();
bool pinDoVisorConfere();

// ============================================================
//  SETUP
// ============================================================
// Monta o aparelho na ordem em que uma coisa depende da outra: identidade a
// partir do chip, config gravada, sensores e saidas, rede, e so entao as rotas
// HTTP. O controle local ja funciona antes da rede - e o ponto do edge-first.
void setup() {
  // Antes de qualquer outra coisa: a ventoinha move um motor de 220 V, e o
  // caminho ate aqui (Serial, MAC, config, sensores) leva mais de um segundo.
  // Deixar o pino solto nesse intervalo e deixar o contator no chute.
  pinMode(RELE_VENTOINHA, OUTPUT);
  digitalWrite(RELE_VENTOINHA, LOW);

  trancaDiario = xSemaphoreCreateMutex();
  trancaEstado = xSemaphoreCreateMutex();

  Serial.begin(115200);
  delay(1000);

  // Identidade usa o MAC inteiro. Usar so os 6 hex finais causou uma colisao
  // real entre dois ESP32 em propriedades diferentes: ambos viraram 215788,
  // compartilharam a mesma linha na nuvem e a segunda chave recebeu HTTP 401.
  uint64_t chipMac = ESP.getEfuseMac();
  char idBuf[20];
  snprintf(idBuf, sizeof(idBuf), "ESP32_%012llX",
           (unsigned long long)(chipMac & 0xFFFFFFFFFFFFULL));
  idHardware = idBuf;
  char nomeLocalBuf[28];
  snprintf(nomeLocalBuf, sizeof(nomeLocalBuf), "sentinela-%012llx",
           (unsigned long long)(chipMac & 0xFFFFFFFFFFFFULL));
  nomeLocal = nomeLocalBuf;
  Serial.print("ID do aparelho: ");
  Serial.println(idHardware);
  Serial.print("Motivo do ultimo reinicio: ");
  Serial.println(motivoDoReinicio());

  carregarConfigPersistida();

  // Chama pendente de antes do reinicio: a espera recomeca cheia. Se a chama
  // ainda estiver acesa, a primeira leitura do sensor zera isto e a espera
  // comeca de novo quando ela liberar.
  if (esperaChamaGravada) {
    chamaLiberadaEmMs = millis();
    if (chamaLiberadaEmMs == 0) chamaLiberadaEmMs = 1;
    registrar(F("Chama pendente antes do reinicio: ventoinha espera 5 min"));
  }

  dht.begin();

  // 10 bits: 0,25 C de resolucao, ~187 ms de conversao. O display mostra
  // Fahrenheit inteiro e a menor margem de alarme e de 5 F, entao resolucao maior so
  // custaria tempo de laco - a 12 bits a conversao trava 750 ms, e esse laco
  // tambem atende HTTP.
  sensorTemp.begin();
  sensorTemp.setResolution(10);
  // A biblioteca, por padrao, segura requestTemperatures() ate a conversao
  // terminar. Aqui quem espera e o laco, sem travar.
  sensorTemp.setWaitForConversion(false);
  Serial.print("DS18B20 encontrados no barramento: ");
  Serial.println(sensorTemp.getDeviceCount());

  pinMode(SENSOR_LUZ, INPUT);
  pinMode(BOTAO_BUZZER, INPUT_PULLUP);
  pinMode(BOTAO_VERDE, INPUT_PULLUP);
  pinMode(BOTAO_VERMELHO, INPUT_PULLUP);

  pinMode(LED_ALERTA, OUTPUT);
  pinMode(LED_UMIDADE, OUTPUT);
  pinMode(BUZZER, OUTPUT);

  digitalWrite(LED_ALERTA, LOW);
  digitalWrite(LED_UMIDADE, LOW);
  digitalWrite(BUZZER, LOW);

  display.setBrightness(7);
  display.clear();

  WiFi.onEvent(aoPerderWifi, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  conectarWifi();
#ifdef SENTINELA_ESPNOW
  iniciarEspNow();
#endif

  // Coleta os cabecalhos de autenticacao (o WebServer so guarda os listados).
  const char* cabecalhos[] = {"Authorization", "X-Device-Token", "X-API-Token"};
  server.collectHeaders(cabecalhos, 3);

  server.on("/status", HTTP_GET, handleStatus);
  server.on("/", HTTP_GET, handleSimple);
  server.on("/dados", HTTP_GET, handleSimple);
  server.on("/log", HTTP_GET, handleLog);
  server.on("/sincronizar", HTTP_POST, handleSincronizar);
  server.on("/salvar", HTTP_POST, handleConfigSalvar);
  server.on("/config/identidade", HTTP_GET, handleConfigIdentidade);
  // Gravacao sem cabo: o upload roda no terceiro parametro, e o primeiro so
  // e chamado quando o arquivo inteiro chegou.
  server.on("/atualizar", HTTP_POST, handleAtualizarFim, handleAtualizarUpload);
  server.onNotFound([]() {
    // No ponto de acesso, qualquer endereco cai no formulario: o produtor nao
    // precisa acertar a URL, basta abrir o navegador.
    if (modoConfig) {
      String meuEndereco = WiFi.softAPIP().toString();
      // O celular testa a internet buscando uma URL conhecida e esperando uma
      // resposta especifica. Responder com DESVIO para o aparelho e o sinal que
      // ele entende como "esta rede tem uma pagina para abrir" - e o que faz
      // surgir o aviso de conectar-se a rede. Servir a pagina direto aqui nao
      // aciona esse aviso de forma confiavel.
      if (server.hostHeader() != meuEndereco) {
        server.sendHeader("Location", "http://" + meuEndereco + "/", true);
        server.send(302, "text/plain", "");
        return;
      }
      handleConfigPagina();
      return;
    }
    server.send(404, "application/json", "{\"erro\":\"Rota nao encontrada\"}");
  });
  server.begin();
  iniciarMdns();

  ligarCaoDeGuarda();

  // 12 KB de pilha: o handshake TLS e guloso, e uma pilha curta aqui vira
  // reinicio por estouro no meio de uma conexao.
  xTaskCreatePinnedToCore(tarefaNuvem, "nuvem", 12288, NULL, 1,
                          &tarefaNuvemHandle, 0);

  Serial.println("Sistema iniciado");
  Serial.print("Servidor HTTP em: http://");
  Serial.println(WiFi.localIP());
}

// ============================================================
//  CAO DE GUARDA
// ============================================================
// Se o laco de controle parar por 8 s, o chip reinicia sozinho.
//
// Ate 06/12/2026 nao havia nada vigiando o laco: o cao de guarda do ESP32 vem
// ligado, mas so olha uma tarefa interna do nucleo 0. Em 25/10 o transitorio do
// contator travou o aparelho e ele so voltou tirando da tomada - sem ler
// sensor, sem sirene, com o rele parado no ultimo estado.
//
// Isto nao contradiz a regra de nunca reiniciar por causa do radio (ver
// "Recuperacao do radio"): la o laco segue cuidando da estufa e reiniciar
// pioraria. Aqui o laco ja parou - nao ha termostato nem alarme para perder, e o
// boot comeca abrindo o rele.
//
// So o laco do nucleo 1. A tarefa da nuvem fica de fora de proposito: uma
// chamada HTTPS legitima chega a ~10 s (conexao, aperto de mao, resposta), e
// ela travada nao deixa a estufa desprotegida.
//
// Cobre travamento de SOFTWARE. Se o chip inteiro congelar por interferencia,
// o cao de guarda de interrupcao do proprio ESP32 e quem age - e nada garante
// que o caso de 25/10 era do tipo que um deles pega.
//
// O reinicio aparece depois como "TRAVOU: cao de guarda" em motivoReinicio, no
// /dados e no Serial.
const uint32_t PRAZO_CAO_DE_GUARDA_MS = 8000;

void ligarCaoDeGuarda() {
  // O nucleo ja iniciou o cao de guarda (5 s, vigiando o ocioso do nucleo 0).
  // Reconfigura so o prazo, mantendo o resto: ocioso do nucleo 0 vigiado e
  // reinicio (panic) ao estourar.
  esp_task_wdt_config_t config = {
      .timeout_ms = PRAZO_CAO_DE_GUARDA_MS,
      .idle_core_mask = (1 << 0),
      .trigger_panic = true,
  };
  esp_task_wdt_reconfigure(&config);
  // O nucleo do Arduino alimenta o cao de guarda a cada volta do loop() quando
  // ele esta ligado.
  enableLoopWDT();
  registrar(F("Cao de guarda ligado: laco parado por 8 s reinicia o aparelho"));
}

// ============================================================
//  LOOP
// ============================================================
// O laco e todo por tempo decorrido, sem delay(): qualquer espera bloqueante
// aqui atrasaria a leitura do sensor e a resposta dos botoes, que sao a parte
// que precisa funcionar mesmo com a internet fora.
void loop() {
  unsigned long agora = millis();

  server.handleClient();
  if (modoConfig) dnsServer.processNextRequest();
  manterWifi();
#ifdef SENTINELA_ESPNOW
  manterEspNow();
#endif

  verificarModoConfig();

  // A tarefa de rede descobriu algo sobre a chave e pediu para gravar. A
  // gravacao fica aqui porque o objeto Preferences e um so para os dois
  // nucleos. Ver tarefaNuvem().
  gravarPendenciasDeChave();

  verificarSensorLuz();
  verificarBotoes();
  verificarTempos();
  salvarConfigSeNecessario();

  if (agora - ultimoTempoLeitura >= intervaloLeitura) {
    ultimoTempoLeitura = agora;
    lerSensores();
  }
  colherTemperaturaSePronta();

  atualizarSaidas();
  atualizarDisplay();
}
