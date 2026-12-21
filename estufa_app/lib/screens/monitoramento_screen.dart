import 'dart:async';
import 'package:flutter/material.dart';
import 'package:intl/intl.dart';

import '../features/monitoramento/credenciais_de_agora.dart';
import '../features/monitoramento/tempo_decorrido.dart';
import '../features/monitoramento/dialogs/detalhes_conexao_dialog.dart';
import '../features/monitoramento/dialogs/monitoramento_confirm_dialogs.dart';
import '../features/monitoramento/services/detector_oscilacao.dart';
import '../features/monitoramento/services/monitoramento_repository.dart';
import '../features/monitoramento/services/rastreador_conexao.dart';
import '../features/monitoramento/widgets/alerta_monitoramento_banner.dart';
import '../features/monitoramento/widgets/estufada_atual_card.dart';
import '../features/monitoramento/widgets/leitura_aparelho_card.dart';
import '../features/monitoramento/widgets/menu_estufa.dart';
import '../features/monitoramento/widgets/monitoramento_app_bar.dart';
import '../features/home/services/atualizacao_estufa.dart';
import '../features/home/services/estufas_repository.dart';
import '../features/aparelho/screens/configurar_aparelho_screen.dart';
import '../features/notificacoes/services/monitor_local_service.dart';
import '../features/notificacoes/services/push_notification_service.dart';
import '../features/notificacoes/services/silenciamento_estufas.dart';
import '../features/ventoinha/models/config_ventoinha.dart';
import '../features/ventoinha/screens/config_ventoinha_screen.dart';
import '../models/ciclo_secagem_entity.dart';
import '../features/relatorio_estufada/services/relatorio_estufada_repository.dart';
import '../services/api_service.dart';
import '../services/isar_service.dart';
import '../services/monitor_estufas.dart';
import '../widgets/painel_controle.dart';
import 'historico_screen.dart';
import '../tema/cores.dart';
import '../widgets/aviso_topo.dart';

class MonitoramentoScreen extends StatefulWidget {
  // Identifica a estufa no registro de monitores, para esta tela e o card da
  // home compartilharem a mesma leitura ao vivo.
  final int idEstufa;
  final String nomeEstufa;
  final String ipEstufa;
  final String? tokenAcesso;
  final String? idHardware;

  const MonitoramentoScreen({
    super.key,
    required this.idEstufa,
    required this.nomeEstufa,
    required this.ipEstufa,
    this.tokenAcesso,
    this.idHardware,
  });

  @override
  State<MonitoramentoScreen> createState() => _MonitoramentoScreenState();
}

// Sem WidgetsBindingObserver: o ciclo de vida do app e tratado no
// MonitorEstufas, que pausa todos os monitores de uma vez. Esta tela nao
// gerencia mais o proprio polling.
class _MonitoramentoScreenState extends State<MonitoramentoScreen> {
  static const int _intervaloRegistroHistoricoMs = 10 * 60 * 1000;
  // Intervalo minimo entre um registro periodico e um registro disparado por
  // evento (mudanca de ajuste, alarme, desvio). Evita marcar pontos redundantes
  // colados no grafico quando varios eventos acontecem em sequencia.
  static const int _cooldownEventoMs = 3 * 60 * 1000;
  // Valores iniciais de uma nova estufada (inicio da amarelacao). Ajustaveis.
  static const double _tempNovaEstufada = 90.0;
  static const double _umidNovaEstufada = 100.0;

  double temperatura = 0.0;
  String avisoEmergencia = '';
  double umidade = 0.0;
  double tempAjuste = 0.0;
  double umidAjuste = 0.0;
  double? _tempAjustePendente;
  double? _umidAjustePendente;

  bool isFire = false;
  bool sireneLigada = false;
  // Silenciamento pedido e ainda nao confirmado pelo aparelho. Mesma ideia dos
  // ajustes pendentes: o botao responde na hora e a leitura seguinte confirma.
  bool _silencioPendente = false;
  int? _silencioSolicitadoEmMs;
  bool _alarmePausado = false;
  int _segundosAteReativarAlarme = 0;
  // Veredito do proprio aparelho sobre a temperatura (o app nao emite um
  // segundo parecer: a borda e a fonte da verdade). 'orange' alta, 'purple'
  // baixa, 'green' ok, 'red' fogo.
  String _corStatusAparelho = 'green';
  // Versao do firmware relatada pelo aparelho. Ate a v1.x nao havia como saber
  // qual versao estava gravada sem ir ate la com um terminal.
  // Estado REAL da sirene de temperatura deste aparelho, como ele reporta. O
  // interruptor global e uma intencao guardada no celular; segurar o botao do
  // aparelho por 3 s muda a coisa em si, e sem ler de volta o app mostrava o
  // contrario do que estava acontecendo na estufa.
  bool? _buzzerAparelhoAtivo;
  int _pendenciasSincronizacao = 0;
  bool _sincronizandoPendencias = false;
  // Comeca em CONECTANDO: antes da 1a resposta nao da para afirmar que esta
  // offline, e mostrar vermelho na abertura assustava a toa.
  String _modoConexao = 'CONECTANDO';
  // Identifica a ultima leitura ja processada, para os efeitos colaterais nao
  // rodarem duas vezes sobre a mesma.
  int? _ultimaLeituraProcessadaMs;
  int _ultimoRegistroHistoricoMs = 0;
  CicloSecagemEntity? _cicloAtual;
  double? _ultimoTempAjusteServidor;
  double? _ultimoUmidAjusteServidor;
  bool? _ultimoAlertaIncendio;
  // Alarme do processo (condicao), separado de `sireneLigada` (barulho).
  bool _alarmeDoProcesso = false;
  // Ja chegou ao menos uma leitura do aparelho nesta tela? Antes disso os
  // valores acima sao os zeros de partida, e nao podem ir para o historico.
  bool _temLeituraReal = false;
  // Quando a tela abre sem conexao, os numeros vem da ultima leitura GRAVADA.
  // Guarda de quando ela e, para a tela dizer isso em vez de passar um retrato
  // velho por ao vivo. Nulo = o que esta na tela e ao vivo (ou nao ha nada).
  DateTime? _leituraGuardadaDe;
  // Aparelho "sem comunicacao": no modo nuvem, quando a ultima leitura recebida
  // fica velha demais (o aparelho parou de reportar por falta de luz/internet),
  // o app mostra isso em vez de fingir que esta tudo ao vivo.
  static const int _limiarSemComunicacaoMs = 3 * 60 * 1000;
  bool _semComunicacaoAparelho = false;
  // O aparelho declarou o sensor de temperatura mudo (5 min sem resposta). A
  // temperatura na tela e entao a ultima lida, nao a de agora.
  bool _sensorTemperaturaMudo = false;
  // Ventoinha como o aparelho reporta. Nulo quando o firmware nao informa a
  // trava: o card esconde a coluna em vez de oferecer um botao sem efeito.
  EstadoVentoinha? _ventoinha;
  // Liga/desliga e recuperacao, como o aparelho relata. `null` = firmware sem a
  // opcao (ou ainda sem leitura).
  ConfigVentoinha? _configVentoinha;
  ConfigVentoinha _padraoVentoinha = ConfigVentoinha.fabrica;
  int? _ultimaLeituraMs;
  // Comando aceito pela nuvem mas ainda nao obedecido pelo aparelho. O valor na
  // tela ja e o novo, entao sem este aviso o produtor acha que a estufa mudou.
  bool _aguardandoAparelho = false;
  // Quando a fila de comandos feitos sem internet foi enviada, enquanto o
  // aparelho ainda nao confirmou o que ela levava. Nulo = nada a caminho.
  int? _filaSincronizadaEmMs;
  // O aparelho busca comando na nuvem a cada 20 s; 90 s cobre uma busca
  // perdida e ainda nao deixa a tela presa num valor recusado.
  static const int _prazoConfirmacaoFilaMs = 90 * 1000;
  DetectorOscilacao get _detectorOscilacao => _monitor.detectorOscilacao;
  final RastreadorConexao _rastreadorConexao = RastreadorConexao();
  final GlobalKey<ScaffoldState> _scaffoldKey = GlobalKey<ScaffoldState>();
  bool _sugestaoFimCicloExibida = false;

  Timer? _debounceTemperatura;
  Timer? _debounceUmidade;
  // Os dados da estufa que esta tela usa. Nascem da copia que o card entregou —
  // para a tela abrir preenchida, sem esperar o banco — e sao corrigidos pela
  // releitura logo em seguida. O banco vence: ver `credenciais_de_agora.dart`.
  late String _ip;
  late String? _token;
  late String? _idHardware;
  late String _nome;
  late EstufaMonitor _monitor;
  ApiService get api => _monitor.api;
  final MonitoramentoRepository _monitoramentoRepository =
      MonitoramentoRepository(IsarService.instance);

  @override
  void initState() {
    super.initState();
    _ip = widget.ipEstufa;
    _token = widget.tokenAcesso;
    _idHardware = widget.idHardware;
    _nome = widget.nomeEstufa;
    _monitor = MonitorEstufas.instance.obter(
      idEstufa: widget.idEstufa,
      ip: _ip,
      token: _token,
      idHardware: _idHardware,
    );
    unawaited(_carregarCicloAtual());
    unawaited(_atualizarPendencias());
    unawaited(_mostrarUltimaLeituraGuardada());
    // O estado de silenciamento por estufa alimenta o interruptor do menu.
    unawaited(SilenciamentoEstufas.instance.carregar());
    unawaited(_garantirVigilancia());
    // Assinar ja entrega a ultima leitura do card, entao a tela abre preenchida
    // em vez de esperar a propria busca.
    _monitor.assinar(_aoMudarLeitura);
    _aoMudarLeitura();
    // Adianta o relatorio desta estufa. Ele custa tres consultas ao banco local,
    // e ate agora elas comecavam quando o produtor ja estava olhando a tela de
    // relatorios, esperando. Nada nelas depende daquela tela - o endereco esta
    // aqui desde sempre -, entao nao havia motivo para so entao comecar.
    RelatorioEstufadaRepository(IsarService.instance).precarregar(_ip);
    // Por ultimo, e sem segurar nada: confere no banco se a copia que esta tela
    // recebeu ainda vale. E o que impede a chave revogada de sobreviver aqui.
    unawaited(_revalidarComOBanco());
    // Abrir esta tela e o sinal de "eu vi" — por toque na notificacao ou por
    // conta propria. A nuvem para de repetir o aviso do episodio em curso.
    unawaited(api.reconhecerAlerta());
    unawaited(MonitorLocalService.instance.reconhecer(_idHardware));
  }

  /// Preenche a tela com a ultima leitura gravada no celular, enquanto nao
  /// houver leitura ao vivo.
  ///
  /// Abrir a estufa sem conexao mostrava 0 degF, 0% e ajuste 0 — numeros que o
  /// app nunca leu de aparelho nenhum, com a mesma cara dos numeros de verdade.
  /// Pior: os botoes + e - trabalhavam sobre esse zero, e o pedido entrava na
  /// fila para ser aplicado na volta da internet. Ajustar sem internet continua
  /// valendo (e proposital, e o produtor usa); ajustar a partir de um numero
  /// inventado, nao.
  ///
  /// Sai na frente de qualquer leitura ao vivo: `_temLeituraReal` so e falso
  /// enquanto nada chegou, e a verificacao acontece de novo depois do await —
  /// uma leitura de verdade pode ter chegado durante a consulta ao banco, e ela
  /// manda.
  Future<void> _mostrarUltimaLeituraGuardada() async {
    if (_temLeituraReal) return;
    final historico = await IsarService.instance.listarHistoricoPorIp(_ip);
    if (!mounted || _temLeituraReal || historico.isEmpty) return;

    final ultima = historico.last;
    setState(() {
      temperatura = ultima.temperatura;
      umidade = ultima.umidade;
      tempAjuste = ultima.temperaturaMeta;
      umidAjuste = ultima.umidadeMeta;
      _leituraGuardadaDe = ultima.timestamp;
    });
  }

  /// Relê a estufa no banco e troca o monitor quando o que chegou por copia
  /// envelheceu — chave revogada, endereco editado, aparelho reidentificado.
  ///
  /// Sem isto, trocar a chave gravava no banco e nao nas copias em transito: o
  /// registro comparava a chave velha com a velha, dizia "nao mudou" e reusava o
  /// `ApiService` morto. Todo comando virava "Chave invalida" ate reiniciar o
  /// app, inclusive na rede local com o aparelho ao lado.
  Future<void> _revalidarComOBanco() async {
    final atual = await credenciaisDeAgora(
      idEstufa: widget.idEstufa,
      ipEmUso: _ip,
      tokenEmUso: _token,
      idHardwareEmUso: _idHardware,
      repositorio: EstufasRepository(IsarService.instance),
    );
    if (atual == null || !mounted) return;

    _monitor.desassinar(_aoMudarLeitura);
    setState(() {
      _ip = atual.estufa.ip;
      _token = atual.estufa.tokenAcesso;
      _idHardware = atual.estufa.idHardware;
      _nome = atual.estufa.nome;
      _monitor = atual.monitor;
    });
    _monitor.assinar(_aoMudarLeitura);
    _aoMudarLeitura();
  }

  @override
  void dispose() {
    _monitor.desassinar(_aoMudarLeitura);
    _debounceTemperatura?.cancel();
    _debounceUmidade?.cancel();
    super.dispose();
  }

  void _aoMudarLeitura() {
    final leitura = _monitor.ultima;
    if (leitura == null) return;
    // Os efeitos abaixo (historico, eventos do ciclo, oscilacao) valem uma vez
    // por leitura. Sem esta guarda, reentrar na tela ou um rebuild qualquer
    // gravaria pontos repetidos no relatorio.
    if (leitura.recebidaEmMs == _ultimaLeituraProcessadaMs) return;
    _ultimaLeituraProcessadaMs = leitura.recebidaEmMs;
    unawaited(atualizarTela());
  }

  Future<void> atualizarTela() async {
    final leitura = _monitor.ultima;
    final dados = leitura?.dados;
    if (dados == null) {
      if (mounted) {
        setState(() {
          // O selo vem do monitor, que segura o anterior quando uma unica
          // leitura se perde. Aqui era 'OFFLINE' na hora, entao um tropeço de
          // rede piscava OFFLINE na tela a cada 3 s.
          _modoConexao = leitura?.modoConexao ?? 'CONECTANDO';
        });
        _registrarQuedaConexaoSeNecessario();
        await _atualizarPendencias();
      }
      return;
    }
    if (!mounted) return;
    _registrarRetornoConexaoSeNecessario();
    _temLeituraReal = true;
    _leituraGuardadaDe = null;

    final status = dados['status'] ?? {};
    final config = dados['config'] ?? {};

    final chamaDetectada = status['perigoChama'] == true;
    final riscoIncendioDetectado = status['riscoIncendio'] == true;
    final fogoDetectado = chamaDetectada || riscoIncendioDetectado;
    final novaTemperatura = double.parse(
      (status['temperaturaAtual'] ?? 0).toString(),
    );
    final novaUmidade = double.parse((status['umidadeAtual'] ?? 0).toString());
    final novoTempAjuste = double.parse(
      (config['temperaturaMeta'] ?? 0).toString(),
    );
    final novoUmidAjuste = double.parse(
      (config['umidadeMeta'] ?? 0).toString(),
    );
    final novoAviso = status['aviso'] ?? '';
    final novaSireneLigada =
        status['alarmeAtivo'] ?? status['alertaIncendio'] ?? false;
    // O ALARME DO PROCESSO - temperatura fora da faixa ou fogo -, e nao a
    // sirene. E ele que vira evento e vai para o historico. Com a sirene, o
    // buzzer desligado no aparelho apagava o alarme do relatorio: em 13/09/2026
    // foram duas horas 10 F abaixo do ajuste sem nenhum "Alarme acionado". A
    // sirene continua mandando no que a tela mostra como tocando.
    // `alertaTemperatura` so vem do aparelho de verdade; sem ele (simulador,
    // firmware antigo), segue pela sirene como antes.
    final alertaTemperaturaLido = status['alertaTemperatura'];
    final bool novoAlarmeDoProcesso =
        fogoDetectado ||
        (alertaTemperaturaLido is bool
            ? alertaTemperaturaLido
            : novaSireneLigada == true);
    final tsLeitura = (status['timestampLeitura'] as num?)?.toInt();
    final aguardandoAparelho = dados['aguardandoAparelho'] == true;
    final ajusteTempAnterior = _ultimoTempAjusteServidor;
    final ajusteUmidAnterior = _ultimoUmidAjusteServidor;
    // Ao detectar uma mudanca de ajuste (feita no app ou no aparelho), abre a
    // janela de acomodacao para nao confundir a leitura "perseguindo" o novo
    // ajuste com uma oscilacao causada pelo clima/fogo.
    final agoraAjusteMs = DateTime.now().millisecondsSinceEpoch;
    if (ajusteTempAnterior != null &&
        (novoTempAjuste - ajusteTempAnterior).abs() > 0.5) {
      _detectorOscilacao.registrarMudancaAjusteTemperatura(
        agoraAjusteMs,
        leitura: novaTemperatura,
        ajusteAnterior: ajusteTempAnterior,
        ajusteNovo: novoTempAjuste,
      );
    }
    if (ajusteUmidAnterior != null &&
        (novoUmidAjuste - ajusteUmidAnterior).abs() > 0.5) {
      _detectorOscilacao.registrarMudancaAjusteUmidade(
        agoraAjusteMs,
        leitura: novaUmidade,
        ajusteAnterior: ajusteUmidAnterior,
        ajusteNovo: novoUmidAjuste,
      );
    }
    final deveSugerirFimCiclo =
        _cicloAtual != null &&
        !_sugestaoFimCicloExibida &&
        ajusteTempAnterior != null &&
        ajusteTempAnterior >= 140 &&
        novoTempAjuste < 100;

    // O aparelho confirmou um ajuste novo (venha de onde vier): grava a leitura
    // na hora, sem esperar os 10 min. E dela que o relatorio tira o evento de
    // "ajuste alterado" quando a nuvem nao esta disponivel.
    final ajusteMudou =
        (ajusteTempAnterior != null &&
            (novoTempAjuste - ajusteTempAnterior).abs() > 0.5) ||
        (ajusteUmidAnterior != null &&
            (novoUmidAjuste - ajusteUmidAnterior).abs() > 0.5);
    _registrarHistoricoSeNecessario(
      temperaturaAtual: novaTemperatura,
      umidadeAtual: novaUmidade,
      temperaturaAjusteAtual: novoTempAjuste,
      umidadeAjusteAtual: novoUmidAjuste,
      avisoAtual: novoAviso,
      alertaIncendioAtual: novoAlarmeDoProcesso,
      porEvento: ajusteMudou,
    );
    _processarEventosDoCiclo(
      temperaturaAtual: novaTemperatura,
      umidadeAtual: novaUmidade,
      temperaturaAjusteAtual: novoTempAjuste,
      umidadeAjusteAtual: novoUmidAjuste,
      alertaIncendioAtual: novoAlarmeDoProcesso,
      sireneTocando: novaSireneLigada == true,
      riscoIncendioAtual: fogoDetectado,
      motivoIncendio: chamaDetectada
          ? 'sensor de chama ativado'
          : 'risco de incendio detectado',
      avisoAtual: novoAviso,
    );

    setState(() {
      // So o APARELHO confirma um ajuste pendente. A leitura da nuvem com
      // comando ainda na fila do servidor (`aguardandoAparelho`) traz o ajuste
      // PEDIDO, e confirmar por ela apagava o pendente cedo demais: na volta da
      // internet o app passava para LOCAL, lia o valor antigo que o aparelho
      // ainda tinha e mostrava o ajuste voltando para tras por alguns segundos
      // (D8, teste de 14/09).
      if (!aguardandoAparelho) {
        if (_tempAjustePendente != null &&
            _tempAjustePendente == novoTempAjuste) {
          _tempAjustePendente = null;
        }
        if (_umidAjustePendente != null &&
            _umidAjustePendente == novoUmidAjuste) {
          _umidAjustePendente = null;
        }
      }
      // A fila ja saiu e o aparelho confirmou tudo, ou o prazo venceu: sai do
      // "aguardando". O prazo existe para um comando que o aparelho recusou
      // (outro ajuste mais novo, feito nos botoes) nao deixar a tela mostrando
      // para sempre um valor que nao vai chegar.
      final filaEnviadaEm = _filaSincronizadaEmMs;
      if (filaEnviadaEm != null) {
        final nadaPendente =
            _tempAjustePendente == null && _umidAjustePendente == null;
        final venceu =
            DateTime.now().millisecondsSinceEpoch - filaEnviadaEm >
            _prazoConfirmacaoFilaMs;
        if (nadaPendente || venceu) {
          _filaSincronizadaEmMs = null;
          _tempAjustePendente = null;
          _umidAjustePendente = null;
        }
      }
      // Sirene quieta nao confirma silencio: quando nao ha alarme ela ja esta
      // quieta antes do toque. A confirmacao real e o aparelho devolver o modo
      // silencioso. Enquanto o comando viaja pela nuvem, preserva os 10 min
      // mostrados no toque em vez de uma leitura antiga apagar a legenda.
      final silencioConfirmado = config['modoSilencioso'] == true;
      if (_silencioPendente && silencioConfirmado) {
        _silencioPendente = false;
        _silencioSolicitadoEmMs = null;
      }

      temperatura = novaTemperatura;
      umidade = novaUmidade;
      tempAjuste = _tempAjustePendente ?? novoTempAjuste;
      umidAjuste = _umidAjustePendente ?? novoUmidAjuste;
      avisoEmergencia = novoAviso;
      sireneLigada = _silencioPendente ? false : novaSireneLigada;
      _alarmeDoProcesso = novoAlarmeDoProcesso;
      _corStatusAparelho = (status['corStatus'] ?? 'green').toString();
      _sensorTemperaturaMudo = status['sensorTemperaturaMudo'] == true;
      _ventoinha = _lerVentoinha(status, config);
      final configVentoinha = ConfigVentoinha.daConfig(
        config['ventoinhaConfig'],
      );
      if (configVentoinha != null) _configVentoinha = configVentoinha;
      _padraoVentoinha =
          ConfigVentoinha.daConfig(config['ventoinhaConfigPadrao']) ??
          _padraoVentoinha;
      // Guarda a ultima versao vista em vez de zerar quando a leitura nao a
      // traz: firmware nao muda sozinho, e "-" no lugar do numero conhecido
      // seria uma piora.
      final buzzerLido = config['buzzerAtivo'];
      if (buzzerLido is bool) _buzzerAparelhoAtivo = buzzerLido;
      _alarmePausado = _silencioPendente || silencioConfirmado;
      _segundosAteReativarAlarme = _silencioPendente
          ? _segundosDoSilencioPendente()
          : _lerSegundosAteReativarAlarme(status, config);
      isFire = fogoDetectado;
      // So considera "sem comunicacao" no modo nuvem: em LOCAL, uma leitura
      // recebida ja significa que o aparelho esta vivo agora.
      _aguardandoAparelho = aguardandoAparelho;
      _ultimaLeituraMs = tsLeitura;
      final selo = leitura?.modoConexao ?? api.modoConexao;
      _semComunicacaoAparelho =
          selo == 'NUVEM' &&
          tsLeitura != null &&
          (DateTime.now().millisecondsSinceEpoch - tsLeitura) >
              _limiarSemComunicacaoMs;
      _modoConexao = selo;
      _ultimoTempAjusteServidor = novoTempAjuste;
      _ultimoUmidAjusteServidor = novoUmidAjuste;
    });

    if (deveSugerirFimCiclo) {
      _sugestaoFimCicloExibida = true;
      unawaited(_sugerirFinalizacaoPorQuedaAjuste());
    }

    unawaited(_sincronizarPendenciasSeNecessario());
  }

  void _registrarHistoricoSeNecessario({
    required double temperaturaAtual,
    required double umidadeAtual,
    required double temperaturaAjusteAtual,
    required double umidadeAjusteAtual,
    required String avisoAtual,
    required bool alertaIncendioAtual,
    bool forcar = false,
    bool porEvento = false,
  }) {
    if (_cicloAtual == null) return;
    // Sem leitura do aparelho ainda, os valores da tela sao os zeros de
    // partida. Gravar isso inventava uma leitura de 0°F / 0% — em 14/09/2026 o
    // fim da estufada #22 gravou uma, e o relatorio saiu com temperatura final
    // 0 e "ajuste alterado de 70 para 0°F".
    if (!_temLeituraReal) return;

    final agoraMs = DateTime.now().millisecondsSinceEpoch;
    // forcar: sempre grava (ex: inicio da estufada). porEvento: grava so se
    // passou o cooldown. Caso normal: grava no intervalo periodico (10 min).
    if (!forcar) {
      final intervaloMinimo = porEvento
          ? _cooldownEventoMs
          : _intervaloRegistroHistoricoMs;
      if ((agoraMs - _ultimoRegistroHistoricoMs) < intervaloMinimo) {
        return;
      }
    }

    _ultimoRegistroHistoricoMs = agoraMs;
    unawaited(
      _monitoramentoRepository.salvarLeitura(
        ipEstufa: _ip,
        nomeEstufa: _nome,
        temperatura: temperaturaAtual,
        umidade: umidadeAtual,
        temperaturaAjuste: temperaturaAjusteAtual,
        umidadeAjuste: umidadeAjusteAtual,
        aviso: avisoAtual,
        alertaIncendio: alertaIncendioAtual,
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    final corFundo = isFire ? const Color(0xFF330000) : Cores.fundo;
    final isSuperaquecimentoNaoIntencional =
        temperatura >= 165.0 && temperatura > (tempAjuste + 2.0);
    final agoraLedMs = DateTime.now().millisecondsSinceEpoch;
    final folgaUmid = _detectorOscilacao.folgaUmidade(agoraLedMs);

    return Scaffold(
      key: _scaffoldKey,
      backgroundColor: corFundo,
      endDrawer: _buildMenuEstufa(),
      appBar: MonitoramentoAppBar(
        nomeEstufa: _nome,
        // O aparelho parado pesa mais que o meio de leitura: de nada adianta
        // dizer "NUVEM" em azul quando os dados na tela sao antigos.
        modoConexao: _semComunicacaoAparelho ? 'SEM SINAL' : _modoConexao,
        sincronizando: _sincronizandoPendencias,
        pendencias: _pendenciasSincronizacao,
        onAbrirMenu: () => _scaffoldKey.currentState?.openEndDrawer(),
      ),
      body: Stack(
        children: [
          SafeArea(
            child: RefreshIndicator(
              onRefresh: _onPullRefresh,
              color: Cores.texto,
              backgroundColor: Cores.cartao,
              child: SingleChildScrollView(
                // Sempre rolavel, para o puxar-para-atualizar funcionar mesmo
                // quando o conteudo cabe inteiro na tela.
                physics: const AlwaysScrollableScrollPhysics(),
                child: Padding(
                  padding: const EdgeInsets.all(20.0),
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.stretch,
                    children: [
                      if (isFire || isSuperaquecimentoNaoIntencional)
                        AlertaMonitoramentoBanner(
                          incendioDetectado: isFire,
                          temperaturaAtual: temperatura,
                          temperaturaAjuste: tempAjuste,
                          avisoEmergencia: avisoEmergencia,
                        ),
                      // Sem banner de falta de energia: o aparelho nao tem sensor de
                      // tensao nem bateria, entao `temEnergia` e sempre true e o
                      // aviso nunca aparecia. O texto ainda prometia "o sistema esta
                      // na bateria/gerador", que nao existe. Quem cobre queda de luz
                      // e o banner de sem comunicacao, pela ausencia de leituras.
                      if (_leituraGuardadaDe != null)
                        _buildBannerLeituraGuardada(_leituraGuardadaDe!),
                      if (_semComunicacaoAparelho) _buildBannerSemComunicacao(),
                      if (_sensorTemperaturaMudo && !_semComunicacaoAparelho)
                        _buildBannerSensorMudo(),
                      if (_aguardandoAparelho || _filaSincronizadaEmMs != null)
                        _buildBannerAguardandoAparelho(),
                      LeituraAparelhoCard(
                        temperatura: temperatura,
                        umidade: umidade,
                        temperaturaAjuste: tempAjuste,
                        umidadeAjuste: umidAjuste,
                        sireneLigada: sireneLigada,
                        alarmePausado: _alarmePausado,
                        alarmeAtivo: _buzzerAparelhoAtivo ?? true,
                        segundosAteReativarAlarme: _segundosAteReativarAlarme,
                        estadoTemperaturaAparelho: _estadoTemperaturaAparelho(),
                        folgaUmidade: folgaUmid,
                        onSilenciarAlarme: _silenciarAlarme,
                        onAlternarAlarme: () => unawaited(_alternarAlarme()),
                        ventoinha: _ventoinha,
                        onTocarVentoinha: _ventoinha == null
                            ? null
                            : () => unawaited(_tocarVentoinha()),
                        onAlternarVentoinha: _ventoinha == null
                            ? null
                            : () => unawaited(_alternarVentoinha()),
                      ),
                      const SizedBox(height: 25),
                      PainelControle(
                        tempAjuste: tempAjuste,
                        umidAjuste: umidAjuste,
                        // Sem leitura ao vivo e sem leitura gravada, o app nao sabe
                        // em que ajuste a estufa esta: os botoes ficam parados em
                        // vez de mandar um valor tirado do zero da tela.
                        baseConhecida:
                            _temLeituraReal || _leituraGuardadaDe != null,
                        onMudarTemperatura: (novaTemp) {
                          final ajusteAnterior = tempAjuste;
                          // Abre a acomodacao ja no toque, para o LED nao piscar antes
                          // de o servidor confirmar a mudanca.
                          _detectorOscilacao.registrarMudancaAjusteTemperatura(
                            DateTime.now().millisecondsSinceEpoch,
                            leitura: temperatura,
                            ajusteAnterior: ajusteAnterior,
                            ajusteNovo: novaTemp,
                          );
                          setState(() {
                            tempAjuste = novaTemp;
                            _tempAjustePendente = novaTemp;
                          });
                          _agendarEnvioTemperatura(novaTemp, ajusteAnterior);
                        },
                        onMudarUmidade: (novaUmid) {
                          final ajusteAnterior = umidAjuste;
                          _detectorOscilacao.registrarMudancaAjusteUmidade(
                            DateTime.now().millisecondsSinceEpoch,
                            leitura: umidade,
                            ajusteAnterior: ajusteAnterior,
                            ajusteNovo: novaUmid,
                          );
                          setState(() {
                            umidAjuste = novaUmid;
                            _umidAjustePendente = novaUmid;
                          });
                          _agendarEnvioUmidade(novaUmid, ajusteAnterior);
                        },
                      ),
                      const SizedBox(height: 20),
                      EstufadaAtualCard(
                        ciclo: _cicloAtual,
                        onIniciar: _iniciarCiclo,
                        onFinalizar: _confirmarFinalizarCiclo,
                        onAbrirRelatorio: _abrirRelatorioEstufada,
                      ),
                      const SizedBox(height: 30),
                    ],
                  ),
                ),
              ),
            ),
          ),
        ],
      ),
    );
  }

  // Cala a sirene na hora e envia em segundo plano. Sem isto o icone so mudava
  // quando a leitura seguinte chegasse (ate 3 s em local, mais pela nuvem), e o
  // produtor com a sirene tocando no ouvido apertava de novo achando que o
  // toque nao pegou.
  //
  // Vale tambem para fogo desde o firmware 1.14.0: quem aperta ja esta ciente e
  // foi agir, e a sirene ao lado atrapalha. O prazo de 10 min vence sozinho,
  // entao nao da para silenciar e esquecer.
  /// A trava vem da config, que pela nuvem ja traz o comando pendente por cima
  /// (o botao nao volta atras enquanto o aparelho nao busca); o resto vem do
  /// status. Sem `ventoinhaBloqueada` no status, o firmware e anterior a trava
  /// pelo app.
  EstadoVentoinha? _lerVentoinha(Map status, Map config) {
    final travadaStatus = status['ventoinhaBloqueada'];
    if (travadaStatus is! bool) return null;
    final travadaConfig = config['ventoinhaBloqueada'];
    return EstadoVentoinha(
      ligada: status['ventiladorLigado'] == true,
      ativa: config['ventoinhaAtiva'] is bool
          ? config['ventoinhaAtiva'] as bool
          : true,
      travada: travadaConfig is bool ? travadaConfig : travadaStatus,
      segundosAteDestravar:
          (status['segundosAteDestravar'] as num?)?.toInt() ?? 0,
      segundosEsperaChama:
          (status['segundosAteLiberarAposChama'] as num?)?.toInt() ?? 0,
      emRecuperacao: status['modoRecuperacaoVentoinha'] == true,
      pausaRecuperacao: status['pausaRecuperacaoVentoinha'] == true,
      segundosAteAlternarRecuperacao:
          (status['segundosAteAlternarRecuperacao'] as num?)?.toInt() ?? 0,
    );
  }

  Future<void> _tocarVentoinha() async {
    final atual = _ventoinha;
    if (atual == null) return;

    if (atual.esperandoChama) {
      await avisarEsperaAposChama(
        context,
        segundosRestantes: atual.segundosEsperaChama,
      );
      return;
    }

    final travar = !atual.travada;
    if (!travar) {
      final confirmou = await confirmarDestravarVentoinha(
        context,
        segundosAteDestravar: atual.segundosAteDestravar,
      );
      if (!confirmou || !mounted) return;
    }

    setState(() {
      _ventoinha = EstadoVentoinha(
        // Travar para na hora; destravar deixa o termostato decidir, entao o
        // icone fica apagado ate a proxima leitura dizer o que o rele fez.
        ligada: travar ? false : atual.ligada,
        ativa: atual.ativa,
        travada: travar,
        segundosAteDestravar: travar ? 5 * 60 : 0,
        segundosEsperaChama: atual.segundosEsperaChama,
        emRecuperacao: atual.emRecuperacao,
        pausaRecuperacao: atual.pausaRecuperacao,
        segundosAteAlternarRecuperacao: atual.segundosAteAlternarRecuperacao,
      );
    });

    final enviado = await _enviarComandoComFeedback({
      'ventoinhaBloqueada': travar,
      'ventoinhaBloqueadaTimestamp': DateTime.now().millisecondsSinceEpoch,
    });
    if (!mounted || enviado) return;

    // Nao chegou ao aparelho agora (fica na fila): o icone volta ao que o
    // aparelho de fato esta fazendo.
    setState(() => _ventoinha = atual);
  }

  Future<void> _alternarVentoinha() async {
    final atual = _ventoinha;
    if (atual == null) return;
    final ativar = !atual.ativa;
    setState(
      () => _ventoinha = EstadoVentoinha(
        ligada: ativar ? atual.ligada : false,
        ativa: ativar,
        travada: atual.travada,
        segundosAteDestravar: atual.segundosAteDestravar,
        segundosEsperaChama: atual.segundosEsperaChama,
        emRecuperacao: atual.emRecuperacao,
        pausaRecuperacao: atual.pausaRecuperacao,
        segundosAteAlternarRecuperacao: atual.segundosAteAlternarRecuperacao,
      ),
    );
    final enviado = await _enviarComandoComFeedback({
      'ventoinhaAtiva': ativar,
      'ventoinhaAtivaTimestamp': DateTime.now().millisecondsSinceEpoch,
    });
    if (mounted && !enviado) setState(() => _ventoinha = atual);
  }

  Future<void> _alternarAlarme() async {
    final anterior = _buzzerAparelhoAtivo ?? true;
    final ativar = !anterior;
    setState(() {
      _buzzerAparelhoAtivo = ativar;
      if (!ativar) sireneLigada = false;
    });
    final enviado = await _enviarComandoComFeedback({
      'buzzerAtivo': ativar,
      'buzzerTimestamp': DateTime.now().millisecondsSinceEpoch,
    }, mensagemSucesso: ativar ? 'Alarme ligado.' : 'Alarme desligado.');
    if (mounted && !enviado) setState(() => _buzzerAparelhoAtivo = anterior);
  }

  Future<void> _silenciarAlarme() async {
    // O segundo toque tambem precisa cancelar um silencio que ainda esta a
    // caminho. Os comandos levam timestamp, portanto o `false` mais novo vence
    // o `true` anterior mesmo se a nuvem entregar os dois quase juntos.
    if (_silencioPendente || _alarmePausado) {
      await _destravarAlarme();
      return;
    }

    final pausadoAntes = _alarmePausado;
    final segundosAntes = _segundosAteReativarAlarme;
    final solicitadoAntes = _silencioSolicitadoEmMs;
    final agoraMs = DateTime.now().millisecondsSinceEpoch;
    setState(() {
      _silencioPendente = true;
      _silencioSolicitadoEmMs = agoraMs;
      _alarmePausado = true;
      _segundosAteReativarAlarme = 10 * 60;
      sireneLigada = false;
    });

    // Mesmo caminho dos outros comandos: ele ja busca de novo ao dar certo,
    // atualiza as pendencias e explica a falha (sem conexao, chave invalida...)
    // em vez de um "nao deu" generico.
    final enviado = await _enviarComandoComFeedback({
      'modoSilencioso': true,
      'modoSilenciosoTimestamp': agoraMs,
    }, mensagemSucesso: 'Alarme travado por 10 min.');
    if (!mounted || enviado) return;

    // Nao chegou ao aparelho: a sirene continua tocando, entao o icone volta.
    setState(() {
      _silencioPendente = false;
      _silencioSolicitadoEmMs = solicitadoAntes;
      _alarmePausado = pausadoAntes;
      _segundosAteReativarAlarme = segundosAntes;
      sireneLigada = true;
    });
  }

  Future<void> _destravarAlarme() async {
    final pendenteAntes = _silencioPendente;
    final solicitadoAntes = _silencioSolicitadoEmMs;
    final segundosAntes = _segundosAteReativarAlarme;
    setState(() {
      _silencioPendente = false;
      _silencioSolicitadoEmMs = null;
      _alarmePausado = false;
      _segundosAteReativarAlarme = 0;
    });
    final enviado = await _enviarComandoComFeedback({
      'modoSilencioso': false,
      'modoSilenciosoTimestamp': DateTime.now().millisecondsSinceEpoch,
    }, mensagemSucesso: 'Alarme destravado.');
    if (!mounted || enviado) return;
    setState(() {
      _silencioPendente = pendenteAntes;
      _silencioSolicitadoEmMs = solicitadoAntes;
      _alarmePausado = true;
      _segundosAteReativarAlarme = segundosAntes;
    });
  }

  int _segundosDoSilencioPendente() {
    final inicio = _silencioSolicitadoEmMs;
    if (inicio == null) return 10 * 60;
    final decorrido = (DateTime.now().millisecondsSinceEpoch - inicio) ~/ 1000;
    return (10 * 60 - decorrido).clamp(1, 10 * 60);
  }

  int _lerSegundosAteReativarAlarme(Map status, Map config) {
    if (config['modoSilencioso'] != true) return 0;
    final informado = status['segundosAteReativarAlarme'];
    if (informado is num) return informado.toInt().clamp(0, 10 * 60);

    final timestamp = config['modoSilenciosoTimestamp'];
    if (timestamp is! num || timestamp.toInt() <= 0) return 10 * 60;
    final decorrido =
        (DateTime.now().millisecondsSinceEpoch - timestamp.toInt()) ~/ 1000;
    return (10 * 60 - decorrido).clamp(0, 10 * 60);
  }

  /// Reconfigura o aparelho e, se a chave mudou, atualiza a que o app guarda.
  ///
  /// Sem isto, trocar a chave no aparelho deixava a do app velha: os comandos
  /// passavam a ser recusados com "chave invalida" e nada indicava o porque -
  /// justamente depois de uma acao que o produtor acabou de fazer no app.
  Future<void> _reconfigurarAparelho({
    UsoDaConfiguracao uso = UsoDaConfiguracao.atualizacao,
  }) async {
    final dados = await Navigator.of(context).push<DadosAparelhoConfigurado>(
      MaterialPageRoute(builder: (_) => ConfigurarAparelhoScreen(uso: uso)),
    );
    if (dados == null || !mounted) return;

    // A conta do "mudou?" e a gravacao sao as mesmas do convite de um aparelho
    // ja cadastrado; ver `AtualizacaoDeEstufa`.
    final mudanca = AtualizacaoDeEstufa.entre(
      id: widget.idEstufa,
      nome: _nome,
      enderecoAtual: _ip,
      chaveAtual: _token,
      idHardwareAtual: _idHardware ?? api.idHardware,
      enderecoNovo: dados.endereco,
      chaveNova: dados.chave,
      idHardwareNovo: dados.idHardware,
    );
    if (mudanca == null) return;

    try {
      await mudanca.aplicar(EstufasRepository(IsarService.instance));
    } catch (erro) {
      debugPrint('Nao foi possivel atualizar a estufa: $erro');
      return;
    }
    if (!mounted) return;

    // A tela ja esta montada com o endereco e a chave antigos, e o monitor
    // guarda um ApiService criado com eles. Voltar para a lista e o caminho
    // honesto: ao entrar de novo, tudo nasce com os dados novos.
    mostrarAvisoTopo(
      context,
      'Estufa atualizada. Abra ela de novo para reconectar.',
      duracao: Duration(seconds: 4),
    );
    Navigator.of(context).pop();
  }

  /// Monta a gaveta. Os valores vao num objeto e as tres acoes noutro: o menu
  /// depende de doze coisas desta tela, e doze posicoes soltas no construtor
  /// eram o convite a trocar dois `String?` de lugar sem o compilador reclamar.
  /// O porque da divisao esta em `menu_estufa.dart`.
  Widget _buildMenuEstufa() {
    final idHw = _idHardware ?? api.idHardware;
    return MenuEstufa(
      dados: DadosMenuEstufa(
        idEstufa: widget.idEstufa,
        nomeEstufa: _nome,
        ipEstufa: _ip,
        tokenAcesso: _token,
        idHardware: idHw,
        temperaturaAjuste: tempAjuste,
        umidadeAjuste: umidAjuste,
        vigiada: PushNotificationService.instance.vigiada(idHw?.trim()),
        temperaturaNovaEstufada: _tempNovaEstufada,
        umidadeNovaEstufada: _umidNovaEstufada,
        ventoinhaConfiguravel: _configVentoinha != null,
      ),
      acoes: AcoesMenuEstufa(
        aoAbrirDetalhesConexao: () => unawaited(_mostrarDetalhesConexao()),
        aoConfigurarAparelho: () => unawaited(_reconfigurarAparelho()),
        aoTirarAcessoDosOutros: () =>
            unawaited(_reconfigurarAparelho(uso: UsoDaConfiguracao.revogacao)),
        aoReiniciarAjustes: () => unawaited(_prepararNovaEstufada()),
        aoConfigurarVentoinha: _abrirConfigVentoinha,
      ),
    );
  }

  void _abrirConfigVentoinha() {
    final atual = _configVentoinha;
    if (atual == null) {
      _mostrarMensagemTopo(
        'Este aparelho ainda não tem essa opção. Grave o firmware novo nele '
        'para mudar a ventoinha pelo app.',
      );
      return;
    }
    Navigator.of(context).push(
      MaterialPageRoute(
        builder: (_) => ConfigVentoinhaScreen(
          nomeEstufa: _nome,
          atual: atual,
          padrao: _padraoVentoinha,
          temperaturaAjuste: tempAjuste,
          aoSalvar: (nova) async {
            final enviado = await _enviarComandoComFeedback(
              nova.comoComando(DateTime.now().millisecondsSinceEpoch),
              mensagemSucesso: 'Configuração da ventoinha enviada.',
            );
            if (enviado && mounted) setState(() => _configVentoinha = nova);
            return enviado;
          },
        ),
      ),
    );
  }

  // Vermelho como a falta de comunicacao: nos dois casos a tela nao sabe a
  // temperatura de agora. Some sozinho quando o sensor volta a responder.
  Widget _buildBannerSensorMudo() {
    return Container(
      margin: const EdgeInsets.only(bottom: 12),
      padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 10),
      decoration: BoxDecoration(
        color: Colors.redAccent.withValues(alpha: 0.12),
        borderRadius: BorderRadius.circular(12),
        border: Border.all(color: Colors.redAccent.withValues(alpha: 0.5)),
      ),
      child: const Row(
        children: [
          Icon(Icons.thermostat_rounded, color: Colors.redAccent, size: 20),
          SizedBox(width: 10),
          Expanded(
            child: Text(
              'Sensor de temperatura sem resposta. A ventoinha está parada e '
              'a temperatura mostrada é a última lida — verifique o sensor.',
              style: TextStyle(
                color: Colors.redAccent,
                fontWeight: FontWeight.w600,
                fontSize: 13,
              ),
            ),
          ),
        ],
      ),
    );
  }

  Widget _buildBannerSemComunicacao() {
    final ms = _ultimaLeituraMs;
    final texto = ms == null
        ? 'Aparelho sem comunicação com a nuvem.'
        : 'Aparelho sem comunicação há ${formatarTempoDecorrido(ms)}. '
              'Pode ser falta de energia ou de internet na estufa — verifique.';
    return Container(
      margin: const EdgeInsets.only(bottom: 12),
      padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 10),
      decoration: BoxDecoration(
        color: Colors.redAccent.withValues(alpha: 0.12),
        borderRadius: BorderRadius.circular(12),
        border: Border.all(color: Colors.redAccent.withValues(alpha: 0.5)),
      ),
      child: Row(
        children: [
          const Icon(
            Icons.cloud_off_rounded,
            color: Colors.redAccent,
            size: 20,
          ),
          const SizedBox(width: 10),
          Expanded(
            child: Text(
              texto,
              style: const TextStyle(
                color: Colors.redAccent,
                fontWeight: FontWeight.w600,
                fontSize: 13,
              ),
            ),
          ),
        ],
      ),
    );
  }

  // Cinza, nao vermelho nem ambar: nao e falha nem espera. E um retrato, e o
  // unico defeito possivel aqui seria o produtor achar que esta vendo o agora.
  // Por isso o banner diz a hora da leitura, e nao so "sem conexao".
  Widget _buildBannerLeituraGuardada(DateTime quando) {
    final formato = DateFormat('dd/MM HH:mm');
    return Container(
      margin: const EdgeInsets.only(bottom: 12),
      padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 10),
      decoration: BoxDecoration(
        color: Cores.texto10,
        borderRadius: BorderRadius.circular(12),
        border: Border.all(color: Cores.texto24),
      ),
      child: Row(
        children: [
          Icon(Icons.history_rounded, color: Cores.texto54, size: 20),
          const SizedBox(width: 10),
          Expanded(
            child: Text(
              'Sem conexão agora. Estes números são da última leitura '
              'guardada, de ${formato.format(quando)}.',
              style: TextStyle(
                color: Cores.texto70,
                fontWeight: FontWeight.w600,
                fontSize: 13,
              ),
            ),
          ),
        ],
      ),
    );
  }

  /// Traduz o veredito do aparelho para o indicador de temperatura. Assim a
  /// sirene e o LED nunca se contradizem: os dois saem da mesma decisao.
  String _estadoTemperaturaAparelho() {
    switch (_corStatusAparelho) {
      case 'orange':
        return 'alta';
      case 'purple':
        return 'baixa';
      // 'deepOrange' e fogo com o alarme SILENCIADO - so a nuvem emite, quando
      // rebaixa o vermelho. Faltava aqui, caia no default e devolvia 'ok': os
      // dois LEDs apagavam justamente na situacao em que a tela mais precisa
      // dizer alguma coisa.
      case 'red':
      case 'deepOrange':
        // Fogo: o alarme e quem manda na tela, mas ainda vale mostrar o lado
        // em que a temperatura esta.
        return temperatura > tempAjuste ? 'alta' : 'ok';
      default:
        return 'ok';
    }
  }

  // Ambar, nao vermelho: nao e falha, e espera. O ajuste na tela ja e o novo,
  // mas o aparelho so busca o comando de tempos em tempos.
  Widget _buildBannerAguardandoAparelho() {
    return Container(
      margin: const EdgeInsets.only(bottom: 12),
      padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 10),
      decoration: BoxDecoration(
        color: Colors.amberAccent.withValues(alpha: 0.12),
        borderRadius: BorderRadius.circular(12),
        border: Border.all(color: Colors.amberAccent.withValues(alpha: 0.5)),
      ),
      child: Row(
        children: [
          const SizedBox(
            width: 18,
            height: 18,
            child: CircularProgressIndicator(
              strokeWidth: 2,
              color: Colors.amberAccent,
            ),
          ),
          const SizedBox(width: 12),
          const Expanded(
            child: Text(
              'Ajuste enviado. Aguardando a estufa aplicar — '
              'pode levar alguns segundos.',
              style: TextStyle(
                color: Colors.amberAccent,
                fontWeight: FontWeight.w600,
                fontSize: 13,
              ),
            ),
          ),
        ],
      ),
    );
  }

  /// Reinscreve esta estufa para avisos ao abri-la. Nao e so para saber o estado:
  /// abrir a estufa passa a CONSERTAR uma inscricao que nao aconteceu, em vez de
  /// so relatar. Ate aqui o conserto dependia de reabrir o app inteiro.
  Future<void> _garantirVigilancia() async {
    final id = (_idHardware ?? api.idHardware)?.trim();
    if (id == null || id.isEmpty) return;
    await PushNotificationService.instance.atualizarPreferenciasDispositivo(
      idHardware: id,
      tokenAcesso: _token,
    );
    if (mounted) setState(() {});
  }

  // Puxar a tela para baixo, no topo, atualiza a leitura na hora e sincroniza
  // os ajustes que ficaram pendentes - o mesmo que o item do menu fazia, mas
  // num gesto mais natural (como o "puxar para atualizar" de outros apps).
  Future<void> _onPullRefresh() async {
    await _monitor.atualizarPorPedido();
    await _sincronizarPendenciasSeNecessario(forcar: true);
  }

  Future<void> _prepararNovaEstufada() async {
    final confirmar = await showDialog<bool>(
      context: context,
      builder: (context) => AlertDialog(
        backgroundColor: Cores.cartao,
        title: Text(
          'Reiniciar ajustes do aparelho',
          style: TextStyle(color: Cores.texto),
        ),
        content: Text(
          'Reinicia os valores de temperatura e umidade para '
          '${_tempNovaEstufada.toStringAsFixed(0)}°F e '
          '${_umidNovaEstufada.toStringAsFixed(0)}%. Deseja continuar?',
          style: TextStyle(color: Cores.texto70),
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(context, false),
            child: const Text('Cancelar'),
          ),
          TextButton(
            onPressed: () => Navigator.pop(context, true),
            child: const Text('Reiniciar'),
          ),
        ],
      ),
    );
    if (confirmar != true) return;

    final tempAnterior = tempAjuste;
    final umidAnterior = umidAjuste;
    final agoraMs = DateTime.now().millisecondsSinceEpoch;
    _detectorOscilacao.registrarMudancaAjusteTemperatura(
      agoraMs,
      leitura: temperatura,
      ajusteAnterior: tempAnterior,
      ajusteNovo: _tempNovaEstufada,
    );
    _detectorOscilacao.registrarMudancaAjusteUmidade(
      agoraMs,
      leitura: umidade,
      ajusteAnterior: umidAnterior,
      ajusteNovo: _umidNovaEstufada,
    );
    setState(() {
      tempAjuste = _tempNovaEstufada;
      umidAjuste = _umidNovaEstufada;
      _tempAjustePendente = _tempNovaEstufada;
      _umidAjustePendente = _umidNovaEstufada;
    });
    // Usa o caminho normal de comando: a queda para <100 dispara a mesma
    // sugestao de "quer terminar a estufada?" quando ha um ciclo ativo.
    _agendarEnvioTemperatura(_tempNovaEstufada, tempAnterior);
    _agendarEnvioUmidade(_umidNovaEstufada, umidAnterior);
  }

  void _abrirRelatorioEstufada() {
    Navigator.push(
      context,
      MaterialPageRoute(
        builder: (context) => HistoricoScreen(
          nomeEstufa: _nome,
          ipEstufa: _ip,
          idHardware: _idHardware ?? api.idHardware,
          tokenAcesso: _token,
        ),
      ),
    );
  }

  Future<void> _sincronizarPendenciasSeNecessario({bool forcar = false}) async {
    if (_sincronizandoPendencias || !mounted) return;
    if (!forcar && _pendenciasSincronizacao <= 0) return;

    setState(() {
      _sincronizandoPendencias = true;
    });
    try {
      final enviados = await api.sincronizarComandosPendentes();
      // A fila saiu, mas pode ter saido pela NUVEM - e o aparelho so busca
      // comando la a cada 20 s. Ate ele confirmar, a tela segura o valor pedido
      // e mostra o "aguardando", em qualquer modo (D8).
      if (enviados > 0 &&
          mounted &&
          (_tempAjustePendente != null || _umidAjustePendente != null)) {
        setState(() {
          _filaSincronizadaEmMs = DateTime.now().millisecondsSinceEpoch;
        });
      }
    } finally {
      if (mounted) {
        setState(() {
          _sincronizandoPendencias = false;
        });
      }
      await _atualizarPendencias();
    }
  }

  Future<void> _carregarCicloAtual() async {
    final ciclo = await _monitoramentoRepository.buscarCicloAbertoPorIp(_ip);
    if (!mounted) return;
    setState(() {
      _cicloAtual = ciclo;
      _sugestaoFimCicloExibida = false;
    });
  }

  Future<void> _iniciarCiclo() async {
    final ciclo = await _monitoramentoRepository.iniciarCicloSecagem(
      ipEstufa: _ip,
      nomeEstufa: _nome,
    );
    if (!mounted) return;
    setState(() {
      _cicloAtual = ciclo;
      _sugestaoFimCicloExibida = false;
      _ultimoRegistroHistoricoMs = 0;
      _detectorOscilacao.reiniciar();
    });
    _registrarEventoCiclo(
      tipo: 'inicio_estufada',
      severidade: 'info',
      descricao: 'Estufada iniciada pelo operador.',
      registrarLeitura: false,
    );
    mostrarAvisoTopo(context, 'Estufada iniciada.');
    _registrarHistoricoSeNecessario(
      temperaturaAtual: temperatura,
      umidadeAtual: umidade,
      temperaturaAjusteAtual: tempAjuste,
      umidadeAjusteAtual: umidAjuste,
      avisoAtual: avisoEmergencia,
      alertaIncendioAtual: _alarmeDoProcesso,
      forcar: true,
    );
  }

  Future<void> _confirmarFinalizarCiclo() async {
    final ciclo = _cicloAtual;
    if (ciclo == null) return;

    final confirmar = await confirmarFinalizacaoEstufada(context);
    if (confirmar) {
      await _finalizarCiclo(ciclo.id);
    }
  }

  Future<void> _finalizarCiclo(int cicloId) async {
    _registrarEventoCiclo(
      tipo: 'fim_estufada',
      severidade: 'info',
      descricao: 'Estufada finalizada pelo operador.',
    );
    await _monitoramentoRepository.finalizarCicloSecagem(cicloId);
    if (!mounted) return;
    setState(() {
      _cicloAtual = null;
      _sugestaoFimCicloExibida = false;
      _detectorOscilacao.reiniciar();
    });
    mostrarAvisoTopo(context, 'Estufada finalizada.');
  }

  Future<void> _sugerirFinalizacaoPorQuedaAjuste() async {
    if (!mounted || _cicloAtual == null) return;

    final confirmar = await confirmarSugestaoFimEstufada(context);

    if (confirmar && _cicloAtual != null) {
      await _finalizarCiclo(_cicloAtual!.id);
    }
  }

  void _registrarQuedaConexaoSeNecessario() {
    if (_cicloAtual == null) return;
    final agoraMs = DateTime.now().millisecondsSinceEpoch;
    if (_rastreadorConexao.avaliarQueda(agoraMs)) {
      _registrarEventoCiclo(
        tipo: 'queda_conexao',
        severidade: 'alerta',
        descricao: 'A estufa ficou sem conex\u00E3o por mais de 2 minutos.',
      );
    }
  }

  void _registrarRetornoConexaoSeNecessario() {
    if (_rastreadorConexao.avaliarRetorno()) {
      _registrarEventoCiclo(
        tipo: 'retorno_conexao',
        severidade: 'info',
        descricao: 'A conex\u00E3o da estufa foi restabelecida.',
      );
    }
  }

  void _processarEventosDoCiclo({
    required double temperaturaAtual,
    required double umidadeAtual,
    required double temperaturaAjusteAtual,
    required double umidadeAjusteAtual,
    required bool alertaIncendioAtual,
    required bool sireneTocando,
    required bool riscoIncendioAtual,
    required String motivoIncendio,
    required String avisoAtual,
  }) {
    if (_cicloAtual == null) {
      _ultimoAlertaIncendio = alertaIncendioAtual;
      return;
    }

    // Nao ha evento de queda/retorno de energia: sem sensor de tensao o
    // aparelho reporta `temEnergia` sempre true, e a transicao nunca ocorria.
    // Volta quando o sensor existir.
    if (alertaIncendioAtual && _ultimoAlertaIncendio != true) {
      final ehIncendio = riscoIncendioAtual;
      // O alarme entra no relatorio mesmo sem barulho, e a linha diz isso: sem
      // a nota, quem le o PDF acha que a sirene tocou.
      final semSirene = sireneTocando
          ? ''
          : ' (sirene desligada ou silenciada no aparelho)';
      _registrarEventoCiclo(
        tipo: ehIncendio ? 'alerta_incendio' : 'alarme_processo',
        severidade: ehIncendio ? 'critico' : 'alerta',
        descricao: ehIncendio
            ? 'Alerta de inc\u00EAndio acionado: $motivoIncendio$semSirene.'
            : 'Alarme acionado: ${_formatarAvisoAlarme(avisoAtual, temperaturaAtual, temperaturaAjusteAtual)}$semSirene.',
        temperaturaAtual: temperaturaAtual,
        umidadeAtual: umidadeAtual,
        temperaturaAjusteAtual: temperaturaAjusteAtual,
        umidadeAjusteAtual: umidadeAjusteAtual,
        avisoAtual: avisoAtual,
        alertaIncendioAtual: alertaIncendioAtual,
      );
    } else if (!alertaIncendioAtual && _ultimoAlertaIncendio == true) {
      _registrarEventoCiclo(
        tipo: 'alarme_normalizado',
        severidade: 'info',
        descricao: 'Alarme normalizado.',
        temperaturaAtual: temperaturaAtual,
        umidadeAtual: umidadeAtual,
        temperaturaAjusteAtual: temperaturaAjusteAtual,
        umidadeAjusteAtual: umidadeAjusteAtual,
        avisoAtual: avisoAtual,
        alertaIncendioAtual: alertaIncendioAtual,
      );
    }
    _ultimoAlertaIncendio = alertaIncendioAtual;

    final agoraOscMs = DateTime.now().millisecondsSinceEpoch;
    final eventoTemp = _detectorOscilacao.avaliarTemperatura(
      leitura: temperaturaAtual,
      ajuste: temperaturaAjusteAtual,
      nowMs: agoraOscMs,
    );
    if (eventoTemp != null) {
      _registrarEventoOscilacao(
        eventoTemp,
        temperaturaAtual: temperaturaAtual,
        umidadeAtual: umidadeAtual,
        temperaturaAjusteAtual: temperaturaAjusteAtual,
        umidadeAjusteAtual: umidadeAjusteAtual,
        avisoAtual: avisoAtual,
        alertaIncendioAtual: alertaIncendioAtual,
      );
    }
    // A umidade continua sendo AVALIADA — o detector guarda o estado dela, e a
    // folga da acomodacao alimenta o limiar do LED —, mas o evento e descartado.
    //
    // Ela nao vira linha no relatorio por decisao do produtor (11/08/2026): numa
    // estufa de secagem a umidade ficar muito abaixo do ajuste e o OBJETIVO do
    // processo, entao "umidade abaixo do ajuste" se repetia a estufada inteira,
    // empurrando para fora da tela os eventos que dizem alguma coisa — alarme,
    // mudanca de ajuste, queda de conexao. O comportamento da umidade continua
    // visivel onde ele se le melhor: no proprio grafico, que tem aba propria.
    _detectorOscilacao.avaliarUmidade(
      leitura: umidadeAtual,
      ajuste: umidadeAjusteAtual,
      nowMs: agoraOscMs,
    );
  }

  void _registrarEventoOscilacao(
    EventoOscilacao evento, {
    required double temperaturaAtual,
    required double umidadeAtual,
    required double temperaturaAjusteAtual,
    required double umidadeAjusteAtual,
    required String avisoAtual,
    required bool alertaIncendioAtual,
  }) {
    _registrarEventoCiclo(
      tipo: evento.tipo,
      severidade: evento.severidade,
      descricao: evento.descricao,
      valorAnterior: evento.valorAnterior,
      valorAtual: evento.valorAtual,
      temperaturaAtual: temperaturaAtual,
      umidadeAtual: umidadeAtual,
      temperaturaAjusteAtual: temperaturaAjusteAtual,
      umidadeAjusteAtual: umidadeAjusteAtual,
      avisoAtual: avisoAtual,
      alertaIncendioAtual: alertaIncendioAtual,
    );
  }

  String _formatarAvisoAlarme(String aviso, double temperatura, double ajuste) {
    final formatado = aviso
        .replaceAll(RegExp(r'\s*\([^)]*\)'), '')
        .replaceAll('Temp ', 'Temperatura ')
        .replaceAll('Umid ', 'Umidade ')
        .trim();
    if (formatado.isNotEmpty) return formatado;
    if (temperatura > ajuste) return 'temperatura alta';
    if (temperatura < ajuste) return 'temperatura baixa';
    return 'temperatura fora da faixa';
  }

  void _registrarEventoCiclo({
    required String tipo,
    required String severidade,
    required String descricao,
    double? valorAnterior,
    double? valorAtual,
    double? temperaturaAtual,
    double? umidadeAtual,
    double? temperaturaAjusteAtual,
    double? umidadeAjusteAtual,
    String? avisoAtual,
    bool? alertaIncendioAtual,
    bool registrarLeitura = true,
  }) {
    final ciclo = _cicloAtual;
    if (ciclo == null) return;

    unawaited(
      _monitoramentoRepository.salvarEventoCiclo(
        ipEstufa: _ip,
        nomeEstufa: _nome,
        cicloId: ciclo.id,
        tipo: tipo,
        severidade: severidade,
        descricao: descricao,
        valorAnterior: valorAnterior,
        valorAtual: valorAtual,
      ),
    );

    if (registrarLeitura) {
      _registrarHistoricoSeNecessario(
        temperaturaAtual: temperaturaAtual ?? temperatura,
        umidadeAtual: umidadeAtual ?? umidade,
        temperaturaAjusteAtual: temperaturaAjusteAtual ?? tempAjuste,
        umidadeAjusteAtual: umidadeAjusteAtual ?? umidAjuste,
        avisoAtual: avisoAtual ?? avisoEmergencia,
        alertaIncendioAtual: alertaIncendioAtual ?? _alarmeDoProcesso,
        porEvento: true,
      );
    }
  }

  Future<void> _mostrarDetalhesConexao() async {
    final pendencias = await _monitoramentoRepository.listarPendenciasPorIp(
      api.localBaseUrl,
      limite: 5,
    );
    if (!mounted) return;

    await mostrarDetalhesConexaoDialog(
      context: context,
      // Mesmo rotulo do indicador na AppBar, para o menu nao dizer "NUVEM"
      // enquanto a tela avisa que o aparelho esta mudo.
      modoConexaoAtual: () =>
          _semComunicacaoAparelho ? 'SEM SINAL' : _modoConexao,
      atualizacoesConexao: _monitor,
      idHardware: _idHardware ?? api.idHardware,
      totalPendencias: _pendenciasSincronizacao,
      pendencias: pendencias,
      alcanceConhecido: api.ultimoAlcance,
      alcanceAtual: api.alcanceAtual,
      testarAlcance: () => api.verificarConexoes(forcar: true),
      sincronizandoPendencias: _sincronizandoPendencias,
      onLimparFila: () => unawaited(_confirmarLimpezaPendencias()),
      onSincronizar: () =>
          unawaited(_sincronizarPendenciasSeNecessario(forcar: true)),
    );
  }

  Future<void> _confirmarLimpezaPendencias() async {
    final confirmar = await confirmarLimpezaPendencias(context);
    if (!confirmar) return;

    final removidas = await _monitoramentoRepository.limparPendenciasPorIp(
      api.localBaseUrl,
    );
    await _atualizarPendencias();
    if (!mounted) return;
    mostrarAvisoTopo(context, 'Pend\u00EAncias removidas: $removidas');
  }

  Future<void> _atualizarPendencias() async {
    final total = await _monitoramentoRepository.contarPendenciasPorIp(
      api.localBaseUrl,
    );
    if (!mounted) return;
    setState(() {
      _pendenciasSincronizacao = total;
    });
  }

  void _agendarEnvioTemperatura(double novaTemp, double ajusteAnterior) {
    _debounceTemperatura?.cancel();
    _debounceTemperatura = Timer(const Duration(milliseconds: 1000), () {
      unawaited(
        _enviarComandoComFeedback({
          'temperaturaMeta': novaTemp,
          'tempTimestamp': DateTime.now().millisecondsSinceEpoch,
        }).then((sucesso) {
          // Sem evento aqui: o "ajuste alterado" do relatorio sai das leituras
          // (`eventos_de_ajuste.dart`), que tambem veem a mudanca feita no
          // aparelho. Daqui saia uma linha por pausa do produtor.
          if (!mounted || !sucesso || _tempAjustePendente != novaTemp) return;
          setState(() {
            _tempAjustePendente = null;
          });
        }),
      );
    });
  }

  void _agendarEnvioUmidade(double novaUmid, double ajusteAnterior) {
    _debounceUmidade?.cancel();
    _debounceUmidade = Timer(const Duration(milliseconds: 1000), () {
      unawaited(
        _enviarComandoComFeedback({
          'umidadeMeta': novaUmid,
          'umidTimestamp': DateTime.now().millisecondsSinceEpoch,
        }).then((sucesso) {
          // Sem evento aqui: ver `_agendarEnvioTemperatura`.
          if (!mounted || !sucesso || _umidAjustePendente != novaUmid) return;
          setState(() {
            _umidAjustePendente = null;
          });
        }),
      );
    });
  }

  Future<bool> _enviarComandoComFeedback(
    Map<String, dynamic> payload, {
    String? mensagemSucesso,
  }) async {
    final sucesso = await api.enviarSincronizacao(payload);
    final falha = api.ultimaFalhaComando;
    // Busca fora do ritmo do timer: esta tela e o card da home compartilham o
    // monitor, entao os dois refletem o comando juntos e na hora.
    if (sucesso) unawaited(_monitor.atualizarAgora());
    await _atualizarPendencias();
    if (!mounted) return sucesso;
    _mostrarMensagemTopo(
      sucesso && mensagemSucesso != null
          ? mensagemSucesso
          : _mensagemEnvioComando(sucesso: sucesso, falha: falha),
    );
    return sucesso;
  }

  // O mesmo aviso do topo das outras telas (widgets/aviso_topo.dart). Nasceu
  // aqui e foi para la quando as outras telas, com o SnackBar branco do
  // Material, pediram a mesma cara.
  void _mostrarMensagemTopo(String mensagem) {
    if (!mounted) return;
    mostrarAvisoTopo(context, mensagem);
  }

  String _mensagemEnvioComando({
    required bool sucesso,
    required ApiCommandFailure falha,
  }) {
    if (sucesso) return 'Comando aplicado.';

    return switch (falha) {
      ApiCommandFailure.unauthorized =>
        'Chave inv\u00E1lida. Verifique a chave de acesso da estufa.',
      ApiCommandFailure.invalidRequest =>
        'Comando recusado. Verifique os dados enviados.',
      ApiCommandFailure.serverError =>
        'Servidor indispon\u00EDvel. Comando salvo para sincronizar depois.',
      ApiCommandFailure.offline || ApiCommandFailure.none =>
        'Sem conex\u00E3o agora. Comando salvo para sincronizar depois.',
    };
  }
}
