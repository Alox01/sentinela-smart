const test = require('node:test');
const assert = require('node:assert');

const { criarAlertasPush } = require('../routes/alertas_push');

// O aviso sai na BORDA: quando a condicao comeca, e nao a cada leitura enquanto
// ela dura. Isso evita acordar alguem de 60 em 60 segundos, mas tem um buraco
// que apareceu em campo — ver o teste do silencio, no fim.

function montar() {
  const enviados = [];
  const push = {
    habilitado: true,
    async enviar(mensagem) {
      enviados.push(mensagem);
      return { enviados: mensagem.tokens.length, invalidos: [] };
    },
  };
  const db = {
    async listarDispositivosPush() {
      return [{ tokenPush: 'tok', nome: 'Estufa 1', preferencias: null }];
    },
    async listarAparelhosComPush() {
      return [];
    },
  };
  const estado = { ultimoContatoAoVivoMs: () => 0 };
  const alertas = criarAlertasPush({ db, push, estado });
  return { alertas, enviados };
}

const foraDaFaixa = { alertaTemperatura: true };
const naFaixa = { alertaTemperatura: false };

test('avisa quando a temperatura sai da faixa', async () => {
  const { alertas, enviados } = montar();

  await alertas.avaliarAlertas('ESP32_AAA', foraDaFaixa);

  assert.equal(enviados.length, 1);
  assert.equal(enviados[0].evento, 'alarmeProcesso');
});

test('nao repete a cada leitura', async () => {
  const { alertas, enviados } = montar();

  await alertas.avaliarAlertas('ESP32_BBB', foraDaFaixa);
  await alertas.avaliarAlertas('ESP32_BBB', foraDaFaixa);
  await alertas.avaliarAlertas('ESP32_BBB', foraDaFaixa);

  // O aparelho reporta a cada 60s. A repeticao existe (ver os testes de
  // intervalo), mas presa ao relogio - avisar a cada leitura ensina a ignorar.
  assert.equal(enviados.length, 1);
});

test('volta a avisar depois de normalizar', async () => {
  const { alertas, enviados } = montar();

  await alertas.avaliarAlertas('ESP32_CCC', foraDaFaixa);
  await alertas.avaliarAlertas('ESP32_CCC', naFaixa);
  await alertas.avaliarAlertas('ESP32_CCC', foraDaFaixa);

  assert.equal(enviados.length, 2);
});

// O buraco que custou um aviso de verdade: a estufa ficou desligada a noite e
// voltou de manha AINDA fora da faixa. O servidor comparava com o que sabia
// antes de ela sumir, concluia "ja estava assim" e nao avisava ninguem.
//
// Silencio do aparelho nao deixa o servidor sabendo de nada — entao ele tem de
// esquecer, e o retorno conta como subida nova.
test('depois do silencio, voltar fora da faixa avisa de novo', async () => {
  const { alertas, enviados } = montar();

  await alertas.avaliarAlertas('ESP32_DDD', foraDaFaixa);
  assert.equal(enviados.length, 1);

  // O watchdog avisa que o aparelho ficou mudo.
  await alertas.notificarEvento({
    idHardware: 'ESP32_DDD',
    evento: 'semComunicacao',
    titulo: 'Estufa sem comunicação',
    corpo: 'Parei de receber dados.',
    critico: true,
  });

  // Religada, ainda fria.
  await alertas.avaliarAlertas('ESP32_DDD', foraDaFaixa);

  const alarmes = enviados.filter((m) => m.evento === 'alarmeProcesso');
  assert.equal(
    alarmes.length,
    2,
    'a estufa voltou fora da faixa e ninguem foi avisado',
  );
});

// Avisar so na subida deixava quem nao ouviu o primeiro toque sem mais nada, e a
// estufa passava a noite fria. Pior no fogo, onde o primeiro aviso perdido era o
// unico que existia.
test('temperatura fora da faixa repete a cada 1 min 30 s', async (t) => {
  const relogio = t.mock.timers;
  relogio.enable({ apis: ['Date'], now: 0 });
  const { alertas, enviados } = montar();

  await alertas.avaliarAlertas('ESP32_FFF', foraDaFaixa);
  assert.equal(enviados.length, 1);

  relogio.tick(89 * 1000);
  await alertas.avaliarAlertas('ESP32_FFF', foraDaFaixa);
  assert.equal(enviados.length, 1);

  relogio.tick(1 * 1000);
  await alertas.avaliarAlertas('ESP32_FFF', foraDaFaixa);
  assert.equal(enviados.length, 2);
});

test('fora da faixa: ventoinha travada pausa, e 10 min de ventoinha ligada retomam', async (t) => {
  // Regra do produtor: depois do botao preto (ou silenciar / travar pelo app)
  // so volta a tocar se sair da faixa de novo ou se ficar 10 min com a
  // ventoinha ligada e a temperatura ainda fora.
  const relogio = t.mock.timers;
  relogio.enable({ apis: ['Date'], now: 0 });
  const { alertas, enviados } = montar();
  const travada = { ...foraDaFaixa, ventoinhaBloqueada: true };

  await alertas.avaliarAlertas('ESP32_RRR', foraDaFaixa);
  assert.equal(enviados.length, 1);

  // Travou a ventoinha: nada por 20 min, por mais que dure.
  for (let i = 0; i < 20; i++) {
    relogio.tick(60 * 1000);
    await alertas.avaliarAlertas('ESP32_RRR', travada);
  }
  assert.equal(enviados.length, 1, 'travada, nao toca');

  // Destravou: conta 10 min de ventoinha ligada.
  relogio.tick(60 * 1000);
  await alertas.avaliarAlertas('ESP32_RRR', foraDaFaixa);
  relogio.tick(9 * 60 * 1000);
  await alertas.avaliarAlertas('ESP32_RRR', foraDaFaixa);
  assert.equal(enviados.length, 1, 'antes dos 10 min');

  relogio.tick(60 * 1000);
  await alertas.avaliarAlertas('ESP32_RRR', foraDaFaixa);
  assert.equal(enviados.length, 2, 'ligada 10 min e ainda fora: volta a tocar');

  // E volta a insistir no ritmo normal.
  relogio.tick(90 * 1000);
  await alertas.avaliarAlertas('ESP32_RRR', foraDaFaixa);
  assert.equal(enviados.length, 3);
});

test('fora da faixa: pausado, sair da faixa de novo toca na hora', async (t) => {
  const relogio = t.mock.timers;
  relogio.enable({ apis: ['Date'], now: 0 });
  const { alertas, enviados } = montar();

  await alertas.avaliarAlertas('ESP32_SSS', foraDaFaixa);
  alertas.reconhecer('ESP32_SSS');
  relogio.tick(3 * 60 * 1000);
  await alertas.avaliarAlertas('ESP32_SSS', foraDaFaixa);
  assert.equal(enviados.length, 1, 'reconhecido, quieto');

  relogio.tick(60 * 1000);
  await alertas.avaliarAlertas('ESP32_SSS', { alertaTemperatura: false });
  relogio.tick(60 * 1000);
  await alertas.avaliarAlertas('ESP32_SSS', foraDaFaixa);
  assert.equal(enviados.length, 2, 'saiu da faixa de novo');
});

test('a repeticao sai no ritmo certo mesmo sem leitura nova', async (t) => {
  // A estufa manda uma leitura por minuto; sem reconferir, "1 min 30 s"
  // viraria 2 min.
  const relogio = t.mock.timers;
  relogio.enable({ apis: ['Date'], now: 0 });
  const { alertas, enviados } = montar();

  await alertas.avaliarAlertas('ESP32_TTT', foraDaFaixa);
  relogio.tick(90 * 1000);
  await alertas.reavaliarRecentes(Date.now());
  assert.equal(enviados.length, 2);

  // Leitura velha (estufa muda) nao repete: isso e com o vigia de silencio.
  relogio.tick(200 * 1000);
  await alertas.reavaliarRecentes(Date.now());
  assert.equal(enviados.length, 2);
});

test('incendio repete a cada minuto', async (t) => {
  const relogio = t.mock.timers;
  relogio.enable({ apis: ['Date'], now: 0 });
  const { alertas, enviados } = montar();
  const fogo = { perigoChama: true };

  await alertas.avaliarAlertas('ESP32_GGG', fogo);
  relogio.tick(61 * 1000);
  await alertas.avaliarAlertas('ESP32_GGG', fogo);
  relogio.tick(61 * 1000);
  await alertas.avaliarAlertas('ESP32_GGG', fogo);

  // Sair agora nao espera meia hora.
  assert.equal(enviados.length, 3);
});

test('silenciar no aparelho para de insistir no celular', async (t) => {
  const relogio = t.mock.timers;
  relogio.enable({ apis: ['Date'], now: 0 });
  const { alertas, enviados } = montar();
  const fogo = { perigoChama: true };

  await alertas.avaliarAlertas('ESP32_HHH', fogo);
  assert.equal(enviados.length, 1);

  // Ninguem aperta silenciar sem o alarme estar tocando na frente dele.
  relogio.tick(61 * 1000);
  await alertas.avaliarAlertas('ESP32_HHH', fogo, { modoSilencioso: true });
  relogio.tick(61 * 1000);
  await alertas.avaliarAlertas('ESP32_HHH', fogo, { modoSilencioso: true });

  assert.equal(enviados.length, 1);
});

test('desligar o buzzer NAO conta como visto', async (t) => {
  const relogio = t.mock.timers;
  relogio.enable({ apis: ['Date'], now: 0 });
  const { alertas, enviados } = montar();
  const fogo = { perigoChama: true };

  await alertas.avaliarAlertas('ESP32_III', fogo);

  // Preferencia, e pode ter sido decidida semanas atras: nao diz nada sobre
  // ESTE alarme.
  relogio.tick(61 * 1000);
  await alertas.avaliarAlertas('ESP32_III', fogo, { buzzerAtivo: false });

  assert.equal(enviados.length, 2);
});

test('problema resolvido zera o reconhecimento', async (t) => {
  const relogio = t.mock.timers;
  relogio.enable({ apis: ['Date'], now: 0 });
  const { alertas, enviados } = montar();

  await alertas.avaliarAlertas('ESP32_JJJ', foraDaFaixa);
  alertas.reconhecer('ESP32_JJJ');
  await alertas.avaliarAlertas('ESP32_JJJ', naFaixa);

  // Episodio novo comeca limpo: ter visto o anterior nao compra silencio neste.
  await alertas.avaliarAlertas('ESP32_JJJ', foraDaFaixa);
  assert.equal(enviados.length, 2);
});

test('"voltou a se comunicar" nao apaga o estado', async () => {
  const { alertas, enviados } = montar();

  await alertas.avaliarAlertas('ESP32_EEE', foraDaFaixa);

  // Boa noticia (critico: false) nao e silencio: o servidor continua sabendo o
  // que sabia, e repetir o alarme aqui seria aviso duplicado.
  await alertas.notificarEvento({
    idHardware: 'ESP32_EEE',
    evento: 'semComunicacao',
    titulo: 'Estufa voltou a se comunicar',
    corpo: 'A comunicação foi restabelecida.',
    critico: false,
  });
  await alertas.avaliarAlertas('ESP32_EEE', foraDaFaixa);

  const alarmes = enviados.filter((m) => m.evento === 'alarmeProcesso');
  assert.equal(alarmes.length, 1);
});

// Sem leitura, o aparelho zera `alertaTemperatura` - entao o aviso de faixa
// nao sai, e a estufa esfriava sem ninguem saber. O campo proprio cobre isso.
test('sensor de temperatura mudo avisa uma vez, pelo canal de faixa', async () => {
  const { alertas, enviados } = montar();
  const mudo = { alertaTemperatura: false, sensorTemperaturaMudo: true };

  await alertas.avaliarAlertas('ESP32_SMU', mudo);
  await alertas.avaliarAlertas('ESP32_SMU', mudo);

  assert.equal(enviados.length, 1);
  assert.equal(enviados[0].evento, 'alarmeProcesso');
  assert.match(enviados[0].titulo, /Sensor de temperatura sem resposta/);
});

test('sensor que volta e cai de novo avisa de novo', async () => {
  const { alertas, enviados } = montar();
  const mudo = { alertaTemperatura: false, sensorTemperaturaMudo: true };

  await alertas.avaliarAlertas('ESP32_SMV', mudo);
  await alertas.avaliarAlertas('ESP32_SMV', naFaixa);
  await alertas.avaliarAlertas('ESP32_SMV', mudo);

  assert.equal(enviados.length, 2);
});

test('firmware sem o campo nao avisa sensor mudo', async () => {
  const { alertas, enviados } = montar();

  await alertas.avaliarAlertas('ESP32_SMW', naFaixa);

  assert.equal(enviados.length, 0);
});

test('o push leva a marca da estufa e do evento', async () => {
  // A mesma marca que o monitor local do app usa no aviso que gera sem
  // internet (RegrasAlarmeLocal.marca). Com marca igual o Android mostra um
  // aviso so, em vez do mesmo alarme duas vezes.
  const { alertas, enviados } = montar();

  await alertas.avaliarAlertas('ESP32_AAA', foraDaFaixa);

  assert.equal(enviados[0].marca, 'sentinela:ESP32_AAA:alarmeProcesso');
});

test('abrir a estufa no app para a repeticao do sem comunicacao', async () => {
  const push = {
    habilitado: true,
    async enviar(m) {
      return { enviados: m.tokens.length, invalidos: [] };
    },
  };
  const db = {
    async listarDispositivosPush() {
      return [{ tokenPush: 'a', nome: 'Estufa', preferencias: null }];
    },
    async listarAparelhosComPush() {
      return ['ESP32_AAA'];
    },
    async carregarUltimaLeitura() {
      // Ultima leitura ha 3 h: mudo desde entao.
      return { timestampLeitura: Date.now() - 3 * 60 * 60 * 1000 };
    },
  };
  const enviados = [];
  push.enviar = async (m) => {
    enviados.push(m);
    return { enviados: m.tokens.length, invalidos: [] };
  };
  process.env.WATCHDOG_REPETICAO_MIN = '0.0001';
  try {
    const alertas = criarAlertasPush({ db, push, estado: { ultimoContatoAoVivoMs: () => 0 } });
    await alertas.vigia.verificar();
    await new Promise((r) => setTimeout(r, 20));
    await alertas.vigia.verificar();
    assert.equal(enviados.length, 2, 'sem reconhecer, repete');

    alertas.reconhecer('ESP32_AAA');
    await new Promise((r) => setTimeout(r, 20));
    await alertas.vigia.verificar();
    assert.equal(enviados.length, 2, 'reconhecido, para');
    clearInterval(alertas.vigia.timer);
  } finally {
    delete process.env.WATCHDOG_REPETICAO_MIN;
  }
});

test('so o celular que avisou saber montar o alarme recebe como dados', async () => {
  // App antigo nao sabe montar: se recebesse so os dados, nada apareceria.
  const enviados = [];
  const push = {
    habilitado: true,
    async enviar(m) {
      enviados.push(m);
      return { enviados: m.tokens.length, invalidos: [] };
    },
  };
  const db = {
    async listarDispositivosPush() {
      return [
        { tokenPush: 'app-novo', nome: 'Estufa', preferencias: { alarmeComoDados: true } },
        { tokenPush: 'app-antigo', nome: 'Estufa', preferencias: null },
      ];
    },
    async listarAparelhosComPush() {
      return [];
    },
  };
  const alertas = criarAlertasPush({ db, push, estado: { ultimoContatoAoVivoMs: () => 0 } });
  await alertas.avaliarAlertas('ESP32_AAA', foraDaFaixa);

  const porToken = Object.fromEntries(
    enviados.flatMap((m) => m.tokens.map((t) => [t, m.comoDados])),
  );
  assert.deepEqual(porToken, { 'app-novo': true, 'app-antigo': false });
});

test('celular com a chave geral em silencioso recebe pelo canal quieto', async () => {
  const enviados = [];
  const push = {
    habilitado: true,
    async enviar(m) {
      enviados.push(m);
      return { enviados: m.tokens.length, invalidos: [] };
    },
  };
  const db = {
    async listarDispositivosPush() {
      return [
        { tokenPush: 'na-reuniao', nome: 'Estufa', preferencias: { alarmeComoDados: true, modoAvisos: 'silencioso' } },
        { tokenPush: 'normal', nome: 'Estufa', preferencias: { alarmeComoDados: true, modoAvisos: 'normal' } },
      ];
    },
    async listarAparelhosComPush() {
      return [];
    },
  };
  const alertas = criarAlertasPush({ db, push, estado: { ultimoContatoAoVivoMs: () => 0 } });
  await alertas.avaliarAlertas('ESP32_AAA', foraDaFaixa);

  const porToken = Object.fromEntries(
    enviados.flatMap((m) => m.tokens.map((t) => [t, m.quieto])),
  );
  assert.deepEqual(porToken, { 'na-reuniao': true, normal: false });
});

test('celular que ja mostrou o alarme pelo monitor local nao recebe o push dele', async () => {
  // O Firebase chegava depois do aviso local, substituia a notificacao e o
  // celular tocava duas vezes pelo mesmo alarme.
  const enviados = [];
  const push = {
    habilitado: true,
    async enviar(m) {
      enviados.push(m);
      return { enviados: m.tokens.length, invalidos: [] };
    },
  };
  const db = {
    async listarDispositivosPush() {
      return [
        { tokenPush: 'celular-local', nome: 'Estufa', preferencias: null },
        { tokenPush: 'outro-celular', nome: 'Estufa', preferencias: null },
      ];
    },
    async listarAparelhosComPush() {
      return [];
    },
  };
  const alertas = criarAlertasPush({ db, push, estado: { ultimoContatoAoVivoMs: () => 0 } });

  alertas.registrarAvisoLocal({
    idHardware: 'ESP32_AAA', evento: 'alarmeProcesso', tokenPush: 'celular-local',
  });
  await alertas.avaliarAlertas('ESP32_AAA', foraDaFaixa);

  assert.deepEqual(enviados.flatMap((m) => m.tokens), ['outro-celular']);
});

test('o "ja avisei" vale uma vez so e expira', async (t) => {
  const enviados = [];
  const push = {
    habilitado: true,
    async enviar(m) {
      enviados.push(m);
      return { enviados: m.tokens.length, invalidos: [] };
    },
  };
  const db = {
    async listarDispositivosPush() {
      return [{ tokenPush: 'tok', nome: 'Estufa', preferencias: null }];
    },
    async listarAparelhosComPush() {
      return [];
    },
  };
  const alertas = criarAlertasPush({ db, push, estado: { ultimoContatoAoVivoMs: () => 0 } });

  // Aviso de 6 min atras: velho demais para calar este episodio.
  alertas.registrarAvisoLocal({
    idHardware: 'ESP32_BBB', evento: 'alarmeProcesso', tokenPush: 'tok',
    agoraMs: Date.now() - 6 * 60 * 1000,
  });
  await alertas.notificarEvento({
    idHardware: 'ESP32_BBB', evento: 'alarmeProcesso', titulo: 't', corpo: 'c',
  });
  // Aviso novo: segura um push, e o seguinte (lembrete) sai normal.
  alertas.registrarAvisoLocal({ idHardware: 'ESP32_BBB', evento: 'alarmeProcesso', tokenPush: 'tok' });
  await alertas.notificarEvento({
    idHardware: 'ESP32_BBB', evento: 'alarmeProcesso', titulo: 't', corpo: 'c',
  });
  await alertas.notificarEvento({
    idHardware: 'ESP32_BBB', evento: 'alarmeProcesso', titulo: 't', corpo: 'c',
  });

  assert.equal(enviados.length, 2);
});
