const { iniciarWatchdog } = require('../watchdog');
const { log } = require('../log');
const { ID_SIMULADOR } = require('./estado_estufa');

// Quem decide se o celular toca. Separado das rotas de push (que so cadastram e
// descadastram token) porque este e o outro lado do assunto: aqui e a leitura
// que chega que vira aviso, e quem chama e a rota de leitura.
// De quanto em quanto tempo um aviso volta a tocar enquanto o problema DURA.
//
// Avisar so na subida deixava um buraco caro: quem nao ouviu o primeiro toque
// nao ouve mais nada, e a estufa passa a noite fria. Pior no fogo, onde o
// primeiro aviso perdido e o unico que existia.
//
// Fogo e superaquecimento repetem de minuto em minuto porque a resposta e sair
// agora. Temperatura fora da faixa espera 30 min: e o tempo de ir ate a estufa,
// mexer na fornalha e o calor responder — cobrar antes disso e cobrar por algo
// que ja esta a caminho. Mais curto que isso vira alarme de carro, e o desfecho
// pior de todos e o produtor desligar a notificacao inteira.
// Por quanto tempo o "ja avisei aqui" de um celular segura o push seguinte do
// mesmo alarme. A estufa publica na nuvem de minuto em minuto; 5 min cobre o
// atraso sem deixar um aviso velho calar um episodio novo.
const AVISO_LOCAL_VALIDADE_MS = 5 * 60 * 1000;

const REPETICAO_MS = {
  incendio: 60 * 1000,
  temperaturaMuitoAlta: 60 * 1000,
  // Risco de fogo sem causa declarada: mesma urgencia, chave propria.
  fogoAgregado: 60 * 1000,
  // Fora da faixa: a cada 1 min 30 s, com toque de 1 min no app - fica 30 s
  // quieto entre um e outro. Tem pausa propria (ver `deveAvisarForaDaFaixa`).
  alarmeProcesso: 90 * 1000,
  // Todo alarme insiste a cada minuto ate o produtor dar sinal de que viu
  // (abrir a estufa no app ou apertar o buzzer no aparelho). Antes o sensor
  // mudo repetia a cada 30 min, e um toque perdido de madrugada custava meia
  // hora.
  sensorTemperaturaMudo: 60 * 1000,
};

// Depois da pausa do "fora da faixa" (botao preto, ou silenciar / travar a
// ventoinha pelo app, ou abrir a estufa no app), quanto tempo a ventoinha tem de
// ficar LIGADA com a temperatura ainda fora da faixa para o alarme voltar.
const RETOMADA_FORA_DA_FAIXA_MS = 10 * 60 * 1000;

// Com que frequencia a nuvem reconfere a ultima leitura de cada estufa, para a
// repeticao sair no ritmo certo e nao so quando a proxima leitura chega (a
// estufa manda uma por minuto). Leitura mais velha que LEITURA_RECENTE_MS nao
// conta: estufa muda e caso do vigia de silencio, nao de repetir o que ela
// disse ha minutos.
const REAVALIACAO_MS = 15 * 1000;
const LEITURA_RECENTE_MS = 150 * 1000;

function criarAlertasPush({ db, push, estado }) {
  // Ultimo estado notificado por aparelho, para avisar na BORDA (quando o
  // problema comeca) e nao a cada leitura enquanto ele durar.
  const ultimoEstadoNotificado = new Map();

  // Quando cada aviso tocou pela ultima vez, e se o produtor ja o viu.
  // Chave: `idHardware|evento`.
  const repeticoes = new Map();

  /// O aviso deve sair agora? Cobre a subida (problema comecando) e a
  /// repeticao (problema durando sem ninguem dar sinal de vida).
  ///
  /// `reconhecido` vem de o produtor abrir o app na estufa que esta alarmando —
  /// ver a rota `/push/reconhecer`. Nao da para saber que ele DISPENSOU a
  /// notificacao: com o app fechado quem a desenha e o Android, e deslizar para
  /// o lado nao avisa ninguem. Abrir o app e o sinal mais proximo de "eu vi" que
  /// existe sem inventar certeza.
  function deveAvisar({ idHardware, evento, ativo, subida, agoraMs }) {
    const chave = `${idHardware}|${evento}`;
    if (!ativo) {
      // Problema resolvido: esquece tudo, para o proximo episodio comecar limpo
      // e voltar a avisar mesmo que este tenha sido reconhecido.
      repeticoes.delete(chave);
      return false;
    }
    if (subida) {
      repeticoes.set(chave, { ultimoAvisoMs: agoraMs, reconhecido: false });
      return true;
    }

    const anterior = repeticoes.get(chave);
    // Sem registro (servidor reiniciou no meio do episodio): trata como subida.
    if (!anterior) {
      repeticoes.set(chave, { ultimoAvisoMs: agoraMs, reconhecido: false });
      return true;
    }
    if (anterior.reconhecido) return false;

    const intervalo = REPETICAO_MS[evento];
    if (!intervalo) return false;
    if (agoraMs - anterior.ultimoAvisoMs < intervalo) return false;

    anterior.ultimoAvisoMs = agoraMs;
    return true;
  }

  /// O produtor abriu o app nesta estufa: para de insistir no episodio atual.
  /// Nao apaga o estado — se o problema passar e voltar, avisa de novo.
  function reconhecer(idHardware) {
    for (const [chave, valor] of repeticoes) {
      if (chave.startsWith(`${idHardware}|`)) {
        valor.reconhecido = true;
        // O relogio da retomada do "fora da faixa" comeca do "eu vi".
        valor.ventoinhaLigadaDesdeMs = null;
      }
    }
  }

  /// "Fora da faixa" tem pausa propria, pedida pelo produtor: depois do "eu vi"
  /// (abrir a estufa, botao preto, silenciar ou travar a ventoinha pelo app) so
  /// volta a tocar se a temperatura sair da faixa DE NOVO (subida) ou se a
  /// ventoinha ficar ligada RETOMADA_FORA_DA_FAIXA_MS e a temperatura seguir
  /// fora. Ventoinha parada (travada ou desligada) tambem vale como "eu vi": e o
  /// produtor mexendo na estufa por causa do alarme.
  function deveAvisarForaDaFaixa({ idHardware, ativo, subida, agoraMs, ventoinhaParada }) {
    const chave = `${idHardware}|alarmeProcesso`;
    if (!ativo) {
      repeticoes.delete(chave);
      return false;
    }
    const anterior = repeticoes.get(chave);
    if (subida || !anterior) {
      repeticoes.set(chave, {
        ultimoAvisoMs: agoraMs,
        reconhecido: false,
        ventoinhaLigadaDesdeMs: null,
      });
      return true;
    }
    if (ventoinhaParada) anterior.reconhecido = true;
    if (anterior.reconhecido) {
      if (ventoinhaParada) {
        anterior.ventoinhaLigadaDesdeMs = null;
        return false;
      }
      anterior.ventoinhaLigadaDesdeMs ??= agoraMs;
      if (agoraMs - anterior.ventoinhaLigadaDesdeMs < RETOMADA_FORA_DA_FAIXA_MS) {
        return false;
      }
      anterior.reconhecido = false;
      anterior.ventoinhaLigadaDesdeMs = null;
      anterior.ultimoAvisoMs = agoraMs;
      return true;
    }
    if (agoraMs - anterior.ultimoAvisoMs < REPETICAO_MS.alarmeProcesso) return false;
    anterior.ultimoAvisoMs = agoraMs;
    return true;
  }

  // Celulares que JA mostraram este alarme pelo monitor local (sem internet,
  // direto da estufa ou do Hub). Chave: `idHardware|evento|tokenPush`, valor:
  // quando o celular avisou. O proximo push daquele alarme pula esse celular
  // UMA vez - senao o Firebase chegava depois, substituia a notificacao e o
  // celular tocava de novo pelo mesmo alarme.
  //
  // So vale por AVISO_LOCAL_VALIDADE_MS: um aviso antigo nao pode calar um
  // episodio novo. E se o aviso do celular nao chegar, o push sai normal - o
  // erro possivel e tocar duas vezes, nunca deixar de avisar.
  const avisosLocais = new Map();

  function registrarAvisoLocal({ idHardware, evento, tokenPush, agoraMs = Date.now() }) {
    // Aviso que nenhum push veio consumir (o alarme acabou antes) ficaria
    // para sempre; limpa os vencidos a cada registro novo.
    for (const [chave, quando] of avisosLocais) {
      if (agoraMs - quando > AVISO_LOCAL_VALIDADE_MS) avisosLocais.delete(chave);
    }
    avisosLocais.set(`${idHardware}|${evento}|${tokenPush}`, agoraMs);
  }

  function jaAvisadoLocalmente(idHardware, evento, tokenPush, agoraMs) {
    const chave = `${idHardware}|${evento}|${tokenPush}`;
    const quando = avisosLocais.get(chave);
    if (quando === undefined) return false;
    avisosLocais.delete(chave);
    return agoraMs - quando <= AVISO_LOCAL_VALIDADE_MS;
  }

  function preferenciaPermite(preferencias, chaveEvento) {
    if (!preferencias) return true; // sem preferencia salva, o padrao e avisar
    const opcao = preferencias[chaveEvento];
    if (!opcao || typeof opcao !== 'object') return true;
    return opcao.notificar !== false;
  }

  // Com o app FECHADO quem decide o som e o canal do Android, nao o codigo do
  // app - entao respeitar o interruptor "Tocar" exige escolher o canal certo
  // aqui, na hora de enviar. Sem isto o produtor desligava o toque e continuava
  // sendo acordado, porque o canal seguia com a sirene.
  function preferenciaToca(preferencias, chaveEvento) {
    if (!preferencias) return true;
    const opcao = preferencias[chaveEvento];
    if (!opcao || typeof opcao !== 'object') return true;
    return opcao.tocarVibrar !== false;
  }

  async function notificarEvento({
    idHardware,
    evento,
    titulo,
    corpo,
    critico,
    validadeMs,
  }) {
    // Aparelho declarado MUDO: daqui em diante o servidor nao sabe em que estado
    // a estufa esta, entao para de fingir que sabe. Esquecer faz o retorno
    // contar como subida nova.
    //
    // Sem isto, um aparelho que fica horas desligado e volta AINDA fora da faixa
    // nao avisa ninguem: a comparacao e com o que o servidor sabia antes de ele
    // sumir, conclui "ja estava assim" e cala. Aconteceu em campo — estufa
    // desligada de noite, religada fria de manha, nenhum aviso.
    //
    // Antes do `push.habilitado`: isto e sobre o que o servidor SABE, e nao
    // sobre conseguir avisar.
    if (evento === 'semComunicacao' && critico === true) {
      ultimoEstadoNotificado.delete(idHardware);
    }
    if (!push?.habilitado || !db.listarDispositivosPush) return;
    try {
      const agoraMs = Date.now();
      const inscritos = (await db.listarDispositivosPush(idHardware)).filter(
        (i) =>
          preferenciaPermite(i.preferencias, evento) &&
          !jaAvisadoLocalmente(idHardware, evento, i.tokenPush, agoraMs),
      );
      if (inscritos.length === 0) return;

      // Um disparo por (toque, nome). O toque separa porque o canal - e
      // portanto o som - viaja na mensagem. O nome separa porque ele vem do
      // celular de quem cadastrou, e dois donos podem chamar a mesma estufa de
      // coisas diferentes; cada um recebe o titulo que reconhece.
      const grupos = new Map();
      for (const inscrito of inscritos) {
        const toca = preferenciaToca(inscrito.preferencias, evento);
        const nome = inscrito.nome || '';
        // App que sabe montar o alarme sozinho recebe alarme como dados (ver
        // push.js). Grupo a parte: a mensagem muda de forma.
        const dados = inscrito.preferencias?.alarmeComoDados === true;
        // Chave geral do app em "Silencioso": canal sem som nenhum.
        const quieto = inscrito.preferencias?.modoAvisos === 'silencioso';
        const chave = `${toca ? 'toca' : 'mudo'}|${dados ? 'dados' : 'pronto'}|${quieto ? 'quieto' : ''}|${nome}`;
        const grupo = grupos.get(chave) || { toca, dados, quieto, nome, tokens: [] };
        grupo.tokens.push(inscrito.tokenPush);
        grupos.set(chave, grupo);
      }

      const invalidos = [];
      for (const grupo of grupos.values()) {
        const resultado = await push.enviar({
          tokens: grupo.tokens,
          // Nome no titulo, nao no corpo: quando varias estufas alertam
          // juntas o Android empilha os avisos e so o titulo sobrevive - sem
          // ele seriam tres "Risco de incendio" identicos.
          titulo: grupo.nome ? `${grupo.nome} · ${titulo}` : titulo,
          corpo,
          evento,
          critico,
          validadeMs,
          comToque: grupo.toca,
          comoDados: grupo.dados,
          quieto: grupo.quieto,
          marca: `sentinela:${idHardware}:${evento}`,
        });
        invalidos.push(...resultado.invalidos);
      }
      if (invalidos.length > 0 && db.removerTokensPushInvalidos) {
        await db.removerTokensPushInvalidos(invalidos);
      }
    } catch (error) {
      log.erro('Falha ao notificar push:', error.message);
    }
  }

  // Quando cada aparelho acompanhado foi visto pela ultima vez. Prefere o
  // estado ao vivo (desta sessao) e cai para o banco quando o servidor
  // reiniciou - senao um aparelho morto antes do restart nunca seria vigiado.
  async function listarAparelhosVigiados() {
    if (!db.listarAparelhosComPush) return [];
    const ids = await db.listarAparelhosComPush();
    const aparelhos = [];
    for (const idHardware of ids) {
      if (!idHardware || idHardware === ID_SIMULADOR) continue;
      let ultimoContatoMs = estado.ultimoContatoAoVivoMs(idHardware);
      if (!ultimoContatoMs && db.carregarUltimaLeitura) {
        const status = await db.carregarUltimaLeitura(idHardware);
        ultimoContatoMs = Number(status?.timestampLeitura) || 0;
      }
      aparelhos.push({ idHardware, ultimoContatoMs });
    }
    return aparelhos;
  }

  // Minutos vindos do ambiente, para afinar o vigia sem regravar o servidor.
  // Valor invalido ou ausente cai no padrao do watchdog.
  function minutosDoAmbiente(nome) {
    const minutos = Number(process.env[nome]);
    return Number.isFinite(minutos) && minutos > 0 ? minutos * 60 * 1000 : undefined;
  }

  // O episodio de silencio entra em `repeticoes` como os outros alarmes: assim
  // abrir a estufa no app (`reconhecer`) tambem para a repeticao dele.
  const chaveSilencio = (idHardware) => `${idHardware}|semComunicacao`;
  const vigia = iniciarWatchdog({
    listarAparelhos: listarAparelhosVigiados,
    notificar: (aviso) => {
      if (aviso.evento === 'semComunicacao') {
        if (aviso.critico !== true) {
          repeticoes.delete(chaveSilencio(aviso.idHardware));
        } else if (!aviso.repeticao) {
          repeticoes.set(chaveSilencio(aviso.idHardware), {
            ultimoAvisoMs: Date.now(),
            reconhecido: false,
          });
        }
      }
      return notificarEvento(aviso);
    },
    jaReconhecido: (idHardware) =>
      repeticoes.get(chaveSilencio(idHardware))?.reconhecido === true,
    limiteMs: minutosDoAmbiente('WATCHDOG_SILENCIO_MIN'),
    intervaloMs: minutosDoAmbiente('WATCHDOG_VERIFICACAO_MIN'),
    repeticaoMs: minutosDoAmbiente('WATCHDOG_REPETICAO_MIN'),
  });

  // Ultima leitura de cada estufa, reconferida a cada REAVALIACAO_MS para a
  // repeticao sair na hora (ver REAVALIACAO_MS).
  const ultimasLeituras = new Map();
  function reavaliarRecentes(agoraMs = Date.now()) {
    const pendentes = [];
    for (const [idHardware, leitura] of ultimasLeituras) {
      if (agoraMs - leitura.recebidaMs > LEITURA_RECENTE_MS) {
        ultimasLeituras.delete(idHardware);
        continue;
      }
      pendentes.push(avaliar(idHardware, leitura.status, leitura.config));
    }
    return Promise.all(pendentes);
  }
  const reavaliacao = setInterval(() => {
    reavaliarRecentes().catch((erro) =>
      log.erro('Falha ao reavaliar alertas:', erro.message),
    );
  }, REAVALIACAO_MS);
  reavaliacao.unref?.();

  async function avaliarAlertas(idHardware, status, config) {
    if (!idHardware || idHardware === ID_SIMULADOR) return;
    ultimasLeituras.set(idHardware, { status, config, recebidaMs: Date.now() });
    return avaliar(idHardware, status, config);
  }

  // Compara a leitura com o ultimo estado avisado: dispara na subida e repete
  // enquanto durar sem o produtor dar sinal.
  async function avaliar(idHardware, status, config) {
    if (!idHardware || idHardware === ID_SIMULADOR) return;

    // Silencio momentaneo apertado no aparelho vale como "eu vi": ninguem aperta
    // silenciar sem o alarme estar tocando na frente dele. Para de insistir no
    // celular pelo episodio em curso.
    //
    // Diferente de DESLIGAR o buzzer (`buzzerAtivo`), que e preferencia e pode
    // ter sido decidida semanas atras — nao diz nada sobre este alarme. Um vale
    // como reacao; o outro, nao.
    //
    // Na BORDA (silencio comecando), nao a cada leitura: o silencio dura 10 min,
    // e repetir o "eu vi" todo esse tempo zeraria o relogio da retomada do
    // "fora da faixa" sem o produtor ter feito nada de novo.
    const silenciado = config?.modoSilencioso === true;
    const ventoinhaParada =
      status.ventoinhaBloqueada === true || status.ventoinhaAtiva === false;
    if (silenciado && !ultimoEstadoNotificado.get(idHardware)?.silenciado) {
      reconhecer(idHardware);
    }

    const fogoSensor = status.perigoChama === true;
    const tempMuitoAlta = status.riscoIncendio === true;
    const fogo = fogoSensor || tempMuitoAlta || status.alertaIncendio === true;
    // A CONDICAO de temperatura fora da faixa, nao "a sirene esta tocando".
    // `alarmeAtivo` fica false quando o produtor desliga a sirene daquele
    // aparelho (ou pede os 10 min de silencio), e usar isso aqui fazia a sirene
    // da estufa decidir se o celular avisava - apagando, sem dizer nada, as
    // preferencias de notificacao que o produtor tinha configurado. Sao canais
    // diferentes: desligar o barulho na estufa e um pedido sobre o barulho ali.
    //
    // `alertaTemperatura` chega da v1.19.0 em diante; antes dela so havia
    // `alarmeAtivo`, e um aparelho com firmware velho continua avisando como
    // antes em vez de parar de avisar.
    const alarme = status.alertaTemperatura != null
      ? status.alertaTemperatura === true
      : status.alarmeAtivo === true;

    // O aparelho so liga isto depois de 30 s de falha seguida. Firmware
    // anterior nao manda o campo, e ausente conta como falso.
    const sensorMudo = status.sensorTemperaturaMudo === true;

    const anterior = ultimoEstadoNotificado.get(idHardware) || {};
    ultimoEstadoNotificado.set(idHardware, {
      fogo,
      alarme,
      fogoSensor,
      tempMuitoAlta,
      sensorMudo,
      silenciado,
    });

    // Duas causas, dois eventos: chama no sensor e temperatura de incendio sao
    // independentes, e o produtor pode querer desligar um sem perder o outro.
    // Cada um tem a sua propria borda, entao a temperatura subir depois de o
    // sensor ja ter disparado ainda avisa.
    const agoraMs = Date.now();
    const avisar = (evento, ativo, subida) =>
      deveAvisar({ idHardware, evento, ativo, subida, agoraMs });

    if (avisar('incendio', fogoSensor, fogoSensor && !anterior.fogoSensor)) {
      await notificarEvento({
        idHardware,
        evento: 'incendio',
        titulo: 'Risco de incêndio',
        corpo: 'O sensor de incêndio detectou chama. Verifique agora.',
        critico: true,
      });
    }
    if (
      avisar(
        'temperaturaMuitoAlta',
        tempMuitoAlta,
        tempMuitoAlta && !anterior.tempMuitoAlta,
      )
    ) {
      await notificarEvento({
        idHardware,
        evento: 'temperaturaMuitoAlta',
        titulo: 'Temperatura muito elevada',
        corpo:
          'A temperatura passou do limite de risco de incêndio. ' +
          'Verifique agora.',
        critico: true,
      });
    }
    // O aparelho pode reportar risco de fogo sem dizer qual causa (campo
    // agregado). Nesse caso o aviso sai como incendio, que e o mais grave dos
    // dois - calar seria pior. Chave de repeticao propria (`fogoAgregado`) para
    // nao brigar com a do sensor de chama.
    const fogoSemCausa = fogo && !fogoSensor && !tempMuitoAlta;
    if (
      avisar(
        'fogoAgregado',
        fogoSemCausa,
        fogoSemCausa && !anterior.fogo,
      )
    ) {
      await notificarEvento({
        idHardware,
        evento: 'incendio',
        titulo: 'Risco de incêndio',
        corpo: 'Indício de incêndio. Verifique agora.',
        critico: true,
      });
    }
    // Sem aviso proprio de falta de energia: o aparelho nao tem sensor de tensao
    // nem bateria, entao `temEnergia` e sempre true e ele nao consegue avisar
    // que esta morrendo. Quem cobre esse caso e o watchdog, pela ausencia -
    // manter um evento a parte prometeria uma distincao que o sistema nao sabe
    // fazer, e o produtor poderia desligar o aviso que de fato funciona
    // achando que este o cobria. Volta quando existir o sensor de tensao.
    const foraDaFaixa = alarme && !fogo;
    if (
      deveAvisarForaDaFaixa({
        idHardware,
        ativo: foraDaFaixa,
        subida: foraDaFaixa && !anterior.alarme,
        agoraMs,
        ventoinhaParada,
      })
    ) {
      await notificarEvento({
        idHardware,
        evento: 'alarmeProcesso',
        titulo: 'Temperatura fora da faixa',
        corpo: status.aviso || 'A temperatura saiu da faixa do ajuste.',
        critico: false,
      });
    }
    // Sem leitura, o aparelho para a ventoinha e zera o alarme de temperatura -
    // entao `alarme` fica falso e o aviso acima nao sai. Este cobre o buraco.
    //
    // Sai pelo evento `alarmeProcesso` (preferencia e canal de "temperatura
    // fora da faixa"), com chave de repeticao propria: e falha do controle de
    // temperatura, e um evento novo pediria preferencia e canal novos no app
    // para o produtor descobrir que precisa ligar.
    if (
      avisar(
        'sensorTemperaturaMudo',
        sensorMudo,
        sensorMudo && !anterior.sensorMudo,
      )
    ) {
      await notificarEvento({
        idHardware,
        evento: 'alarmeProcesso',
        titulo: 'Sensor de temperatura sem resposta',
        corpo:
          'A estufa está sem leitura de temperatura e a ventoinha parou. ' +
          'Verifique o sensor.',
        critico: false,
      });
    }
  }

  return {
    notificarEvento,
    avaliarAlertas,
    reconhecer,
    registrarAvisoLocal,
    reavaliarRecentes,
    vigia,
  };
}

module.exports = {
  criarAlertasPush,
};
