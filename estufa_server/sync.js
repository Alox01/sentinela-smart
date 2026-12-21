const CAMPOS_PERMITIDOS = new Set([
  'temperaturaMeta',
  'tempTimestamp',
  'umidadeMeta',
  'umidTimestamp',
  'modoSilencioso',
  'modoSilenciosoTimestamp',
  'buzzerAtivo',
  'buzzerTimestamp',
  // Trava da ventoinha pelo app. Temporaria no aparelho (solta em 5 min).
  'ventoinhaBloqueada',
  'ventoinhaBloqueadaTimestamp',
  'ventoinhaAtiva',
  'ventoinhaAtivaTimestamp',
  // Histerese e recuperacao escolhidas no app. Um objeto com um carimbo so: as
  // tres mudam juntas, e o LWW por campo deste arquivo decide o conjunto.
  'ventoinhaConfig',
  'ventoinhaConfigTimestamp',
  'comando',
  // Destino do comando. So roteia: nao e um ajuste em si, por isso nao conta
  // como conteudo ao verificar se o payload tem algo a aplicar.
  'idHardware',
]);

const LIMITE_TEMPERATURA_MIN = 50;
const LIMITE_TEMPERATURA_MAX = 200;
const LIMITE_UMIDADE_MIN = 0;
const LIMITE_UMIDADE_MAX = 100;
// Ids reais tem ~12 caracteres (ESP32_XXXXXX); o limite folgado barra strings
// arbitrariamente grandes virando chaves de mapa e linhas no banco.
const LIMITE_ID_HARDWARE = 64;

function idHardwareValido(valor) {
  return (
    typeof valor === 'string' &&
    valor.trim() !== '' &&
    valor.length <= LIMITE_ID_HARDWARE
  );
}

function isObjetoPlano(valor) {
  return valor !== null && typeof valor === 'object' && !Array.isArray(valor);
}

function isNumeroFinito(valor) {
  return typeof valor === 'number' && Number.isFinite(valor);
}

// Mesmas regras do aparelho (logica_controle.h): passos de 0,5 F, ligar de
// 0,5 a 5 abaixo do ajuste, desligar de 0 a 5 acima. O aparelho confere de novo;
// aqui e para o app saber na hora que mandou algo que ia ser recusado.
const HISTERESE_LIGA_MIN = 0.5;
const HISTERESE_MAX = 5;

function isMeioGrau(valor) {
  return isNumeroFinito(valor) && Number.isInteger(valor * 2);
}

function validarVentoinhaConfig(valor) {
  const erros = [];
  if (!isObjetoPlano(valor)) return ['ventoinhaConfig deve ser um objeto.'];
  for (const chave of Object.keys(valor)) {
    if (!['ligaAbaixo', 'desligaAcima', 'recuperacao'].includes(chave)) {
      erros.push(`ventoinhaConfig: campo desconhecido ${chave}.`);
    }
  }
  if (Object.hasOwn(valor, 'ligaAbaixo')) {
    const v = valor.ligaAbaixo;
    if (!isMeioGrau(v) || v < HISTERESE_LIGA_MIN || v > HISTERESE_MAX) {
      erros.push('ventoinhaConfig.ligaAbaixo deve ser de 0.5 a 5, em passos de 0.5.');
    }
  }
  if (Object.hasOwn(valor, 'desligaAcima')) {
    const v = valor.desligaAcima;
    if (!isMeioGrau(v) || v < 0 || v > HISTERESE_MAX) {
      erros.push('ventoinhaConfig.desligaAcima deve ser de 0 a 5, em passos de 0.5.');
    }
  }
  if (Object.hasOwn(valor, 'recuperacao') && typeof valor.recuperacao !== 'boolean') {
    erros.push('ventoinhaConfig.recuperacao deve ser boolean.');
  }
  return erros;
}

function isTimestampValido(valor) {
  return Number.isInteger(valor) && valor > 0;
}

function validarPayloadSincronizacao(payload) {
  const erros = [];

  if (!isObjetoPlano(payload)) {
    return {
      valido: false,
      erros: ['Payload deve ser um objeto JSON.'],
    };
  }

  const chaves = Object.keys(payload);
  if (chaves.filter((chave) => chave !== 'idHardware').length === 0) {
    erros.push('Payload nao pode ser vazio.');
  }

  for (const chave of chaves) {
    if (!CAMPOS_PERMITIDOS.has(chave)) {
      erros.push(`Campo desconhecido: ${chave}.`);
    }
  }

  if (
    Object.hasOwn(payload, 'idHardware') &&
    !idHardwareValido(payload.idHardware)
  ) {
    erros.push(
      `idHardware deve ser texto nao vazio de ate ${LIMITE_ID_HARDWARE} caracteres.`,
    );
  }

  const temTemperatura = Object.hasOwn(payload, 'temperaturaMeta');
  const temTempTimestamp = Object.hasOwn(payload, 'tempTimestamp');
  const temUmidade = Object.hasOwn(payload, 'umidadeMeta');
  const temUmidTimestamp = Object.hasOwn(payload, 'umidTimestamp');
  const temModoSilencioso = Object.hasOwn(payload, 'modoSilencioso');
  const temModoTimestamp = Object.hasOwn(payload, 'modoSilenciosoTimestamp');
  const temBuzzer = Object.hasOwn(payload, 'buzzerAtivo');
  const temBuzzerTimestamp = Object.hasOwn(payload, 'buzzerTimestamp');
  const temTrava = Object.hasOwn(payload, 'ventoinhaBloqueada');
  const temTravaTimestamp = Object.hasOwn(payload, 'ventoinhaBloqueadaTimestamp');
  const temVentoinhaAtiva = Object.hasOwn(payload, 'ventoinhaAtiva');
  const temVentoinhaAtivaTimestamp = Object.hasOwn(payload, 'ventoinhaAtivaTimestamp');
  const temVentoinhaConfig = Object.hasOwn(payload, 'ventoinhaConfig');
  const temVentoinhaConfigTimestamp = Object.hasOwn(payload, 'ventoinhaConfigTimestamp');
  const ehComandoLegadoSilenciar = payload.comando === 'silenciar';

  if (Object.hasOwn(payload, 'comando') && !ehComandoLegadoSilenciar) {
    erros.push('comando deve ser "silenciar" quando informado.');
  }

  if (temTemperatura !== temTempTimestamp) {
    erros.push('Ajuste de temperatura e tempTimestamp devem ser enviados juntos.');
  }
  if (temTemperatura) {
    if (!isNumeroFinito(payload.temperaturaMeta)) {
      erros.push('Ajuste de temperatura deve ser numero.');
    } else if (
      payload.temperaturaMeta < LIMITE_TEMPERATURA_MIN ||
      payload.temperaturaMeta > LIMITE_TEMPERATURA_MAX
    ) {
      erros.push(
        `Ajuste de temperatura deve estar entre ${LIMITE_TEMPERATURA_MIN} e ${LIMITE_TEMPERATURA_MAX}.`,
      );
    }
    if (!isTimestampValido(payload.tempTimestamp)) {
      erros.push('tempTimestamp deve ser inteiro positivo.');
    }
  }

  if (temUmidade !== temUmidTimestamp) {
    erros.push('Ajuste de umidade e umidTimestamp devem ser enviados juntos.');
  }
  if (temUmidade) {
    if (!isNumeroFinito(payload.umidadeMeta)) {
      erros.push('Ajuste de umidade deve ser numero.');
    } else if (
      payload.umidadeMeta < LIMITE_UMIDADE_MIN ||
      payload.umidadeMeta > LIMITE_UMIDADE_MAX
    ) {
      erros.push(
        `Ajuste de umidade deve estar entre ${LIMITE_UMIDADE_MIN} e ${LIMITE_UMIDADE_MAX}.`,
      );
    }
    if (!isTimestampValido(payload.umidTimestamp)) {
      erros.push('umidTimestamp deve ser inteiro positivo.');
    }
  }

  if (temModoSilencioso !== temModoTimestamp) {
    erros.push('modoSilencioso e modoSilenciosoTimestamp devem ser enviados juntos.');
  }
  if (temModoSilencioso) {
    if (typeof payload.modoSilencioso !== 'boolean') {
      erros.push('modoSilencioso deve ser boolean.');
    }
    if (!isTimestampValido(payload.modoSilenciosoTimestamp)) {
      erros.push('modoSilenciosoTimestamp deve ser inteiro positivo.');
    }
  }

  if (temBuzzer !== temBuzzerTimestamp) {
    erros.push('buzzerAtivo e buzzerTimestamp devem ser enviados juntos.');
  }
  if (temBuzzer) {
    if (typeof payload.buzzerAtivo !== 'boolean') {
      erros.push('buzzerAtivo deve ser boolean.');
    }
    if (!isTimestampValido(payload.buzzerTimestamp)) {
      erros.push('buzzerTimestamp deve ser inteiro positivo.');
    }
  }

  if (temTrava !== temTravaTimestamp) {
    erros.push('ventoinhaBloqueada e ventoinhaBloqueadaTimestamp devem ser enviados juntos.');
  }
  if (temTrava) {
    if (typeof payload.ventoinhaBloqueada !== 'boolean') {
      erros.push('ventoinhaBloqueada deve ser boolean.');
    }
    if (!isTimestampValido(payload.ventoinhaBloqueadaTimestamp)) {
      erros.push('ventoinhaBloqueadaTimestamp deve ser inteiro positivo.');
    }
  }
  if (temVentoinhaAtiva !== temVentoinhaAtivaTimestamp) {
    erros.push('ventoinhaAtiva e ventoinhaAtivaTimestamp devem ser enviados juntos.');
  }
  if (temVentoinhaAtiva) {
    if (typeof payload.ventoinhaAtiva !== 'boolean') erros.push('ventoinhaAtiva deve ser boolean.');
    if (!isTimestampValido(payload.ventoinhaAtivaTimestamp)) erros.push('ventoinhaAtivaTimestamp deve ser inteiro positivo.');
  }
  if (temVentoinhaConfig !== temVentoinhaConfigTimestamp) {
    erros.push('ventoinhaConfig e ventoinhaConfigTimestamp devem ser enviados juntos.');
  }
  if (temVentoinhaConfig) {
    erros.push(...validarVentoinhaConfig(payload.ventoinhaConfig));
    if (!isTimestampValido(payload.ventoinhaConfigTimestamp)) {
      erros.push('ventoinhaConfigTimestamp deve ser inteiro positivo.');
    }
  }

  const temAlteracao =
    temTemperatura ||
    temUmidade ||
    temModoSilencioso ||
    temBuzzer ||
    temTrava ||
    temVentoinhaAtiva ||
    temVentoinhaConfig ||
    ehComandoLegadoSilenciar;
  if (!temAlteracao && chaves.length > 0) {
    erros.push('Payload nao contem uma alteracao reconhecida.');
  }

  return {
    valido: erros.length === 0,
    erros,
  };
}

function validarPayloadBotaoFisico(payload) {
  const erros = [];

  if (!isObjetoPlano(payload)) {
    return {
      valido: false,
      erros: ['Payload deve ser um objeto JSON.'],
    };
  }

  if (payload.tipo !== 'temp') {
    erros.push('tipo deve ser "temp".');
  }

  if (!isNumeroFinito(payload.valor)) {
    erros.push('valor deve ser numero.');
  } else if (
    payload.valor < LIMITE_TEMPERATURA_MIN ||
    payload.valor > LIMITE_TEMPERATURA_MAX
  ) {
    erros.push(
      `valor deve estar entre ${LIMITE_TEMPERATURA_MIN} e ${LIMITE_TEMPERATURA_MAX}.`,
    );
  }

  return {
    valido: erros.length === 0,
    erros,
  };
}

const FONTES_LEITURA_VALIDAS = new Set(['hardware', 'simulador', 'manual']);

// Valida uma leitura de telemetria recebida pela rota de ingestao (POST /leitura).
// Exige apenas os campos minimos; os demais sao opcionais para nao travar
// prototipos de hardware que enviem menos informacao.
// Timestamp de uma config RELATADA pelo aparelho: 0 e legitimo e significa
// "nunca ajustado" - um aparelho recem-gravado ainda nao recebeu comando algum.
// Exigir > 0 aqui rejeitava toda leitura de um ESP novo (HTTP 400), deixando-o
// mudo ate alguem mandar um comando. Em COMANDO o criterio segue estrito, que
// e onde o LWW precisa de um instante real.
function isTimestampRelatado(valor) {
  return Number.isInteger(valor) && valor >= 0;
}

function validarConfigLeitura(config) {
  const erros = [];

  if (config == null) return erros;
  if (!isObjetoPlano(config)) return ['config deve ser um objeto JSON.'];

  const validarAjuste = (campo, timestamp, minimo, maximo) => {
    if (Object.hasOwn(config, campo)) {
      if (!isNumeroFinito(config[campo])) {
        erros.push(campo + ' deve ser numero.');
      } else if (config[campo] < minimo || config[campo] > maximo) {
        erros.push(campo + ' deve estar entre ' + minimo + ' e ' + maximo + '.');
      }
    }
    if (Object.hasOwn(config, timestamp) && !isTimestampRelatado(config[timestamp])) {
      erros.push(timestamp + ' deve ser inteiro nao negativo.');
    }
  };

  validarAjuste('temperaturaMeta', 'tempTimestamp', LIMITE_TEMPERATURA_MIN, LIMITE_TEMPERATURA_MAX);
  validarAjuste('umidadeMeta', 'umidTimestamp', LIMITE_UMIDADE_MIN, LIMITE_UMIDADE_MAX);

  if (Object.hasOwn(config, 'modoSilencioso') && typeof config.modoSilencioso !== 'boolean') {
    erros.push('modoSilencioso deve ser boolean.');
  }
  if (Object.hasOwn(config, 'modoSilenciosoTimestamp')
      && !isTimestampRelatado(config.modoSilenciosoTimestamp)) {
    erros.push('modoSilenciosoTimestamp deve ser inteiro nao negativo.');
  }

  if (Object.hasOwn(config, 'buzzerAtivo') && typeof config.buzzerAtivo !== 'boolean') {
    erros.push('buzzerAtivo deve ser boolean.');
  }
  if (Object.hasOwn(config, 'buzzerTimestamp')
      && !isTimestampRelatado(config.buzzerTimestamp)) {
    erros.push('buzzerTimestamp deve ser inteiro nao negativo.');
  }

  if (Object.hasOwn(config, 'ventoinhaBloqueada')
      && typeof config.ventoinhaBloqueada !== 'boolean') {
    erros.push('ventoinhaBloqueada deve ser boolean.');
  }
  if (Object.hasOwn(config, 'ventoinhaBloqueadaTimestamp')
      && !isTimestampRelatado(config.ventoinhaBloqueadaTimestamp)) {
    erros.push('ventoinhaBloqueadaTimestamp deve ser inteiro nao negativo.');
  }
  if (Object.hasOwn(config, 'ventoinhaAtiva') && typeof config.ventoinhaAtiva !== 'boolean') {
    erros.push('ventoinhaAtiva deve ser boolean.');
  }
  if (Object.hasOwn(config, 'ventoinhaAtivaTimestamp') && !isTimestampRelatado(config.ventoinhaAtivaTimestamp)) {
    erros.push('ventoinhaAtivaTimestamp deve ser inteiro nao negativo.');
  }
  // O aparelho relata o que tem gravado; so o formato e conferido, para uma
  // versao futura com outros limites nao ter a leitura recusada.
  for (const campo of ['ventoinhaConfig', 'ventoinhaConfigPadrao']) {
    if (Object.hasOwn(config, campo) && !isObjetoPlano(config[campo])) {
      erros.push(campo + ' deve ser um objeto.');
    }
  }
  if (Object.hasOwn(config, 'ventoinhaConfigTimestamp')
      && !isTimestampRelatado(config.ventoinhaConfigTimestamp)) {
    erros.push('ventoinhaConfigTimestamp deve ser inteiro nao negativo.');
  }

  return erros;
}

function validarPayloadLeitura(payload, config) {
  const erros = [];

  if (!isObjetoPlano(payload)) {
    return {
      valido: false,
      erros: ['Payload deve ser um objeto JSON.'],
    };
  }

  if (!isNumeroFinito(payload.temperaturaAtual)) {
    erros.push('temperaturaAtual deve ser numero.');
  }
  if (!isNumeroFinito(payload.umidadeAtual)) {
    erros.push('umidadeAtual deve ser numero.');
  } else if (payload.umidadeAtual < 0 || payload.umidadeAtual > 100) {
    erros.push('umidadeAtual deve estar entre 0 e 100.');
  }

  if (
    Object.hasOwn(payload, 'timestampLeitura')
    && !isTimestampValido(payload.timestampLeitura)
  ) {
    erros.push('timestampLeitura deve ser inteiro positivo.');
  }

  // O id vira chave do estado ao vivo e linha na tabela de dispositivos; sem
  // limite, um cliente autenticado poderia inflar os dois com lixo.
  if (!idHardwareValido(payload.idHardware)) {
    erros.push(
      `idHardware deve ser texto nao vazio de ate ${LIMITE_ID_HARDWARE} caracteres.`,
    );
  }

  if (Object.hasOwn(payload, 'fonte') && !FONTES_LEITURA_VALIDAS.has(payload.fonte)) {
    erros.push('fonte deve ser hardware, simulador ou manual.');
  }

  // A configuracao vem SEPARADA de proposito, e nao somada a `erros`.
  //
  // Ate 21/10/2026 os dois erros caiam no mesmo balaio, e qualquer problema de
  // configuracao devolvia 400 e descartava a leitura inteira. O estrago disso
  // foi medido em campo (D22): o ajuste do aparelho foi a 55 F pelos botoes, a
  // faixa aqui comeca em 60, e a cada minuto o servidor recusava a leitura toda
  // - temperatura, umidade, alarme e historico - por causa de um numero que nem
  // e medicao. Catorze horas sem telemetria, com a rede perfeita, parecendo
  // falta de internet.
  //
  // Medicao invalida continua sendo 400: ai o que chegou nao serve para nada.
  // Configuracao invalida nao derruba a leitura; ela e descartada sozinha, e
  // quem chamou decide o que fazer com o aviso.
  const errosConfig = validarConfigLeitura(config);

  return {
    valido: erros.length === 0,
    erros,
    errosConfig,
  };
}

function aplicarSincronizacao(configLocal, payload, options = {}) {
  const now = options.now ?? Date.now;
  const alteracoesAplicadas = [];
  const alteracoesIgnoradas = [];
  const payloadNormalizado = { ...payload };

  if (payloadNormalizado.comando === 'silenciar') {
    payloadNormalizado.modoSilencioso = true;
    payloadNormalizado.modoSilenciosoTimestamp = now();
  }

  const aplicarCampo = (chaveValor, chaveTimestamp) => {
    if (!Object.hasOwn(payloadNormalizado, chaveValor)) return;

    const atualizou = configLocal.atualizarSeMaisRecente(
      chaveValor,
      payloadNormalizado[chaveValor],
      payloadNormalizado[chaveTimestamp],
    );

    if (atualizou) {
      alteracoesAplicadas.push(chaveValor);
    } else {
      alteracoesIgnoradas.push(chaveValor);
    }
  };

  aplicarCampo('temperaturaMeta', 'tempTimestamp');
  aplicarCampo('umidadeMeta', 'umidTimestamp');
  aplicarCampo('modoSilencioso', 'modoSilenciosoTimestamp');
  aplicarCampo('buzzerAtivo', 'buzzerTimestamp');
  aplicarCampo('ventoinhaBloqueada', 'ventoinhaBloqueadaTimestamp');
  aplicarCampo('ventoinhaAtiva', 'ventoinhaAtivaTimestamp');
  aplicarCampo('ventoinhaConfig', 'ventoinhaConfigTimestamp');

  return {
    sucesso: true,
    alteracoesAplicadas,
    alteracoesIgnoradas,
    configAtualizada: configLocal,
  };
}

module.exports = {
  aplicarSincronizacao,
  validarPayloadBotaoFisico,
  validarPayloadLeitura,
  validarPayloadSincronizacao,
};
