import 'package:flutter/foundation.dart' show visibleForTesting;

import '../margem_ajuste.dart';

/// Evento de oscilacao detectado (a leitura ficou fora do ajuste por tempo
/// suficiente). O widget e quem registra o evento/leitura de fato.
class EventoOscilacao {
  final String tipo;
  final String severidade;
  final String descricao;
  final double? valorAnterior;
  final double valorAtual;

  const EventoOscilacao({
    required this.tipo,
    required this.severidade,
    required this.descricao,
    this.valorAnterior,
    required this.valorAtual,
  });
}

class _EstadoGrandeza {
  String estado = 'normal';
  String? pendente;
  int? desdeMs;
  int ultimoRegistroMs = 0;
  int acomodacaoAteMs = 0;
  // Distancia que a ultima mudanca de ajuste CRIOU. E so isso que a janela
  // perdoa: aproximar o ajuste da leitura nao gera folga nenhuma.
  double folgaAcomodacao = 0;

  // Reinicia so a maquina de oscilacao (a janela de acomodacao e preservada,
  // como no comportamento original ao iniciar/finalizar ciclo).
  void reiniciar() {
    estado = 'normal';
    pendente = null;
    desdeMs = null;
    ultimoRegistroMs = 0;
  }
}

/// Maquina de estados que decide quando a temperatura/umidade esta "oscilando"
/// (fora do ajuste) de forma relevante, com persistencia no tempo e uma janela
/// de acomodacao apos mudar o ajuste (para nao confundir a estufa perseguindo o
/// novo ajuste com uma oscilacao de clima). Logica pura, sem dependencia de UI.
class DetectorOscilacao {
  static const int _tempoOscilacaoAtencaoMs = 10 * 60 * 1000;
  static const int _tempoOscilacaoCriticaMs = 5 * 60 * 1000;
  static const int _intervaloContinuaMs = 10 * 60 * 1000;
  // 5 min: medido na estufa real, que alcanca um ajuste 10-15 F acima em menos
  // que isso. Tem que bater com o firmware e o simulador, senao o app acusa
  // oscilacao enquanto o aparelho ainda esta perdoando o desvio.
  static const int _tempoAcomodacaoAjusteMs = 5 * 60 * 1000;
  // A fronteira de "atencao" vem de `margem_ajuste.dart`, a mesma do LED, do
  // grafico e da sirene do aparelho. Ja foi um 5 fixo aqui, e o relatorio
  // registrava como desvio o que o aparelho, o LED e o grafico tratavam como
  // normal.
  // Teto da folga: um salto enorme de ajuste nao pode cegar o alerta por
  // completo. Tem que bater com o firmware e o simulador.
  static const double _folgaAcomodacaoMaxima = 8;

  final _EstadoGrandeza _temperatura = _EstadoGrandeza();
  final _EstadoGrandeza _umidade = _EstadoGrandeza();

  void reiniciar() {
    _temperatura.reiniciar();
    _umidade.reiniciar();
  }

  /// Abre a janela de acomodacao. A folga cobre so a distancia que a mudanca
  /// CRIOU - aproximar o ajuste da leitura atual nao gera folga, porque a
  /// estufa nao precisa percorrer nada e um desvio que ja existia continua
  /// valendo como problema.
  void registrarMudancaAjusteTemperatura(
    int nowMs, {
    double leitura = 0,
    double ajusteAnterior = 0,
    double ajusteNovo = 0,
  }) {
    _abrirAcomodacao(_temperatura, nowMs, leitura, ajusteAnterior, ajusteNovo);
  }

  void registrarMudancaAjusteUmidade(
    int nowMs, {
    double leitura = 0,
    double ajusteAnterior = 0,
    double ajusteNovo = 0,
  }) {
    _abrirAcomodacao(_umidade, nowMs, leitura, ajusteAnterior, ajusteNovo);
  }

  void _abrirAcomodacao(
    _EstadoGrandeza estado,
    int nowMs,
    double leitura,
    double ajusteAnterior,
    double ajusteNovo,
  ) {
    final desvioAntes = (leitura - ajusteAnterior).abs();
    final desvioDepois = (leitura - ajusteNovo).abs();
    final folga = (desvioDepois - desvioAntes).clamp(
      0.0,
      _folgaAcomodacaoMaxima,
    );
    // Ajustes seguidos: vale a maior folga enquanto a janela ainda estiver
    // aberta, senao um toque de 1 grau anularia a folga de um salto grande.
    estado.folgaAcomodacao = nowMs < estado.acomodacaoAteMs
        ? (folga > estado.folgaAcomodacao ? folga : estado.folgaAcomodacao)
        : folga;
    estado.acomodacaoAteMs = nowMs + _tempoAcomodacaoAjusteMs;
  }

  bool temperaturaEmAcomodacao(int nowMs) =>
      nowMs < _temperatura.acomodacaoAteMs;

  bool umidadeEmAcomodacao(int nowMs) => nowMs < _umidade.acomodacaoAteMs;

  /// Tolerancia extra vigente agora (0 fora da janela). O widget usa isto para
  /// decidir o limiar do LED, em vez de um valor fixo.
  @visibleForTesting
  double folgaTemperatura(int nowMs) =>
      temperaturaEmAcomodacao(nowMs) ? _temperatura.folgaAcomodacao : 0;

  double folgaUmidade(int nowMs) =>
      umidadeEmAcomodacao(nowMs) ? _umidade.folgaAcomodacao : 0;

  EventoOscilacao? avaliarTemperatura({
    required double leitura,
    required double ajuste,
    required int nowMs,
  }) {
    return _avaliar(
      estado: _temperatura,
      leitura: leitura,
      ajuste: ajuste,
      nowMs: nowMs,
      prefixoTipo: 'temperatura',
      nomeGrandeza: 'Temperatura',
      unidade: '°F',
      // Os textos acompanham a fronteira. Aqui ja disse 10 F com o limite
      // em 5, e o relatorio saia com "por mais de 10°F (8°F de diferença)".
      limiteAtencaoTexto: 'por mais de 8°F',
      limiteCriticoTexto: 'por mais de 20°F',
      foraDaFaixa: temperaturaForaDaFaixa,
      limiteAtencaoAbaixoTexto: 'por 5°F ou mais',
    );
  }

  EventoOscilacao? avaliarUmidade({
    required double leitura,
    required double ajuste,
    required int nowMs,
  }) {
    return _avaliar(
      estado: _umidade,
      leitura: leitura,
      ajuste: ajuste,
      nowMs: nowMs,
      prefixoTipo: 'umidade',
      nomeGrandeza: 'Umidade',
      unidade: '%',
      limiteAtencaoTexto: 'por mais de 8%',
      limiteCriticoTexto: 'por mais de 20%',
      foraDaFaixa: umidadeForaDaFaixa,
      podeAlarmar: false,
    );
  }

  EventoOscilacao? _avaliar({
    required _EstadoGrandeza estado,
    required double leitura,
    required double ajuste,
    required int nowMs,
    required String prefixoTipo,
    required String nomeGrandeza,
    required String unidade,
    required String limiteAtencaoTexto,
    required String limiteCriticoTexto,
    // A fronteira da grandeza (`margem_ajuste.dart`): a temperatura e
    // assimetrica, a umidade nao.
    required bool Function(double diferenca, {double folga}) foraDaFaixa,
    // Texto do lado de baixo, quando a fronteira dele difere da de cima.
    String? limiteAtencaoAbaixoTexto,
    // Umidade nunca sobe de 'registro'. Ela nao aciona alarme em lugar nenhum
    // do sistema - nem no aparelho, nem na nuvem, nem no push -, mas no
    // relatorio saia com a MESMA marca vermelha da temperatura critica, no meio
    // de linhas de "Alarme acionado" e "Alarme normalizado". Lida ali, a estufa
    // parecia ter tido dezessete emergencias que nunca existiram - e numa estufa
    // de secagem a umidade ficar muito abaixo do ajuste e o objetivo do
    // processo, nao um defeito.
    bool podeAlarmar = true,
  }) {
    final diferenca = leitura - ajuste;
    final diferencaAbs = diferenca.abs();
    final estadoAlvo = diferencaAbs > 20
        ? 'critico'
        : foraDaFaixa(diferenca)
        ? 'atencao'
        : 'normal';

    if (estadoAlvo == 'normal') {
      estado.pendente = null;
      estado.desdeMs = null;
      estado.ultimoRegistroMs = 0;
      if (estado.estado != 'normal') {
        estado.estado = 'normal';
        return EventoOscilacao(
          tipo: 'oscilacao_${prefixoTipo}_normalizada',
          severidade: podeAlarmar ? 'info' : 'registro',
          descricao: '$nomeGrandeza voltou para a faixa proxima do ajuste.',
          valorAtual: leitura,
        );
      }
      return null;
    }

    // Durante a acomodacao apos mudar o ajuste, a diferenca de "atencao" e
    // esperada (estufa indo ate o novo ajuste): zera o relogio e nao gera evento.
    // Mas so ate a folga daquela mudanca: um desvio que ela nao criou continua
    // valendo como oscilacao. O nivel critico (>20) nunca e suprimido.
    if (estadoAlvo == 'atencao' &&
        nowMs < estado.acomodacaoAteMs &&
        !foraDaFaixa(diferenca, folga: estado.folgaAcomodacao)) {
      estado.pendente = 'atencao';
      estado.desdeMs = nowMs;
      return null;
    }
    if (estado.pendente != estadoAlvo) {
      estado.pendente = estadoAlvo;
      estado.desdeMs = nowMs;
      return null;
    }

    final tempoMinimo = estadoAlvo == 'critico'
        ? _tempoOscilacaoCriticaMs
        : _tempoOscilacaoAtencaoMs;
    final desdeMs = estado.desdeMs ?? nowMs;
    if ((nowMs - desdeMs) < tempoMinimo) return null;

    if (estado.estado == estadoAlvo) {
      if ((nowMs - estado.ultimoRegistroMs) < _intervaloContinuaMs) {
        return null;
      }
      estado.ultimoRegistroMs = nowMs;
      return EventoOscilacao(
        tipo: 'oscilacao_${prefixoTipo}_continua',
        severidade: !podeAlarmar
            ? 'registro'
            : estadoAlvo == 'critico'
            ? 'critico'
            : 'alerta',
        descricao:
            '$nomeGrandeza ainda fora do ajuste (${diferencaAbs.toStringAsFixed(0)}$unidade de diferença).',
        valorAnterior: ajuste,
        valorAtual: leitura,
      );
    }

    estado.estado = estadoAlvo;
    estado.ultimoRegistroMs = nowMs;
    final direcao = diferenca > 0 ? 'acima' : 'abaixo';
    final limiteTexto = estadoAlvo == 'critico'
        ? limiteCriticoTexto
        : (diferenca < 0 ? limiteAtencaoAbaixoTexto : null) ??
              limiteAtencaoTexto;
    return EventoOscilacao(
      tipo: 'oscilacao_$prefixoTipo',
      severidade: !podeAlarmar
          ? 'registro'
          : estadoAlvo == 'critico'
          ? 'critico'
          : 'alerta',
      descricao:
          '$nomeGrandeza $direcao do ajuste $limiteTexto (${diferencaAbs.toStringAsFixed(0)}$unidade de diferença).',
      valorAnterior: ajuste,
      valorAtual: leitura,
    );
  }
}
