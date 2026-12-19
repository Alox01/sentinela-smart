import 'dart:async';

import 'package:flutter/widgets.dart';

import '../features/monitoramento/services/detector_oscilacao.dart';
import 'api_service.dart';

/// Uma leitura ja resolvida, do jeito que as telas precisam consumir.
///
/// [dados] nulo significa que a busca falhou (o app nao alcancou nem o aparelho
/// nem a nuvem). [recebidaEmMs] identifica a leitura: quem processa efeitos
/// colaterais usa isso para nao repetir o trabalho na mesma leitura.
@immutable
class LeituraAoVivo {
  final Map<String, dynamic>? dados;
  final String modoConexao;
  final int recebidaEmMs;

  const LeituraAoVivo({
    required this.dados,
    required this.modoConexao,
    required this.recebidaEmMs,
  });

  bool get temDados => dados != null;
}

/// Fonte unica da leitura ao vivo de uma estufa.
///
/// Antes, a tela dos galpoes e a de monitoramento buscavam cada uma por conta
/// propria: abrir uma estufa recomecava do zero (ate ~15s pela nuvem) mesmo com
/// o card tendo acabado de ler, e os dois timers corriam em paralelo. Aqui a
/// busca acontece uma vez so e todo mundo observa o resultado.
///
/// O polling seque a contagem de assinantes: comeca quando o primeiro assina e
/// para quando o ultimo sai. Assim os cards param sozinhos quando a home fica
/// coberta, sem as telas precisarem coordenar nada entre si.
class EstufaMonitor extends ChangeNotifier {
  static const Duration intervaloPadrao = Duration(seconds: 3);

  /// Espaco minimo entre repasses de leitura para a nuvem. A leitura local
  /// acontece a cada 3s, mas o aparelho real reporta a cada 60s - repassar no
  /// ritmo da tela inundaria o banco (que tem cota) sem ganho nenhum. 60s
  /// mantem o `ultimoContatoMs` fresco para o watchdog, que so alarma apos 5min.
  static const Duration intervaloRepasseNuvem = Duration(seconds: 60);

  final ApiService api;
  final Duration intervalo;
  final Future<Map<String, dynamic>?> Function() _buscar;

  /// Vive aqui, e nao na tela, porque a janela de acomodacao precisa sobreviver
  /// a sair e voltar do monitoramento: antes o detector nascia junto com a tela
  /// e a acomodacao era perdida, fazendo o alerta reacender sozinho.
  final DetectorOscilacao detectorOscilacao = DetectorOscilacao();

  LeituraAoVivo? _ultima;
  Timer? _timer;
  int _assinantes = 0;

  /// A busca em curso, se houver. Antes era so um `bool`: quem chegava com uma
  /// busca no meio saia na hora, sem esperar e sem dado novo - e o
  /// puxar-para-atualizar sumia com a roda girando a toa.
  Future<void>? _emCurso;
  bool _pausado = false;
  int _ultimoRepasseMs = 0;
  int _falhasSeguidas = 0;

  /// Quantas leituras seguidas precisam falhar para o selo dizer OFFLINE.
  ///
  /// Uma leitura perdida nao e queda: e um pacote que se perdeu, um nome que
  /// demorou a resolver, o Wi-Fi do celular trocando de canal. Com a tela lendo
  /// a cada 3 s, cada tropeço desses virava um piscar de OFFLINE no selo. Duas
  /// seguidas - 6 s sem resposta nenhuma - ja e outra coisa.
  static const int _falhasParaOffline = 2;

  EstufaMonitor({
    required this.api,
    Future<Map<String, dynamic>?> Function()? buscar,
    this.intervalo = intervaloPadrao,
  }) : _buscar = buscar ?? api.buscarStatus;

  /// A ultima leitura conhecida, disponivel na hora em que alguem assina - e o
  /// que faz a tela de monitoramento abrir ja preenchida.
  LeituraAoVivo? get ultima => _ultima;

  bool get ativo => _timer != null;

  void assinar(VoidCallback ouvinte) {
    addListener(ouvinte);
    _assinantes++;
    if (_assinantes == 1) _iniciar();
  }

  void desassinar(VoidCallback ouvinte) {
    removeListener(ouvinte);
    if (_assinantes == 0) return;
    _assinantes--;
    if (_assinantes == 0) _parar();
  }

  /// Busca fora do ritmo do timer. Usado logo apos um comando ser aceito, para
  /// a tela e o card refletirem a mudanca sem esperar o proximo tique.
  ///
  /// Se ja havia uma busca no meio, espera ela e faz OUTRA: a que estava em
  /// curso saiu antes do comando (ou do pedido do produtor) e pode trazer o
  /// estado velho.
  Future<void> atualizarAgora() async {
    final emCurso = _emCurso;
    if (emCurso != null) await emCurso;
    await _atualizar();
  }

  /// O puxar-para-atualizar. Alem de buscar de novo, esquece o caminho que a
  /// ultima leitura usou e volta a procurar o aparelho do zero (direto, Hub,
  /// nuvem). Sem isso, uma estufa que caiu para a nuvem ficava nela pelos
  /// segundos seguintes mesmo com a rede local de volta, e puxar a tela nao
  /// mudava nada.
  Future<void> atualizarPorPedido() {
    api.procurarConexaoDeNovo();
    return atualizarAgora();
  }

  void _iniciar() {
    if (_pausado || _timer != null) return;
    unawaited(_atualizar());
    _timer = Timer.periodic(intervalo, (_) => unawaited(_atualizar()));
  }

  void _parar() {
    _timer?.cancel();
    _timer = null;
  }

  /// Chamado pelo registro quando o app sai da frente: sem assinantes ativos na
  /// tela nao ha motivo para gastar bateria e dados moveis.
  void pausar() {
    _pausado = true;
    _parar();
  }

  void retomar() {
    _pausado = false;
    if (_assinantes > 0) _iniciar();
  }

  Future<void> _atualizar() {
    // Uma leitura pela nuvem pode demorar mais que o intervalo; sem esta trava
    // as requisicoes se acumulam e as respostas chegam fora de ordem. Quem
    // chega no meio recebe a mesma busca, em vez de voltar sem nada.
    return _emCurso ??= _buscarEPublicar().whenComplete(() => _emCurso = null);
  }

  Future<void> _buscarEPublicar() async {
    final dados = await _buscar();

    final agoraMs = DateTime.now().millisecondsSinceEpoch;
    _falhasSeguidas = dados == null ? _falhasSeguidas + 1 : 0;
    // O selo publicado aqui e o unico: card da home e tela de monitoramento
    // leem este mesmo valor. Antes cada um perguntava ao ApiService na hora em
    // que desenhava, e as duas perguntas caiam em momentos diferentes - dai o
    // card dizer NUVEM e a tela da mesma estufa dizer LOCAL.
    _ultima = LeituraAoVivo(
      dados: dados,
      modoConexao: _seloDaConexao(dados),
      recebidaEmMs: agoraMs,
    );
    notifyListeners();

    if (dados != null) _repassarParaNuvemSeNecessario(dados, agoraMs);
  }

  /// O que mostrar no selo de conexao.
  ///
  /// Enquanto a leitura chega, e a conexao que a trouxe. Quando ela falha, o
  /// selo anterior fica de pe pela primeira vez - e so na segunda falha seguida
  /// o app assume que perdeu o aparelho.
  String _seloDaConexao(Map<String, dynamic>? dados) {
    if (dados != null) return api.modoConexao;
    if (_falhasSeguidas >= _falhasParaOffline) return 'OFFLINE';
    return _ultima?.modoConexao ?? 'CONECTANDO';
  }

  /// Leitura obtida em LOCAL vira telemetria na nuvem, para o watchdog nao
  /// acusar "sem comunicacao" quando o que faltou foi a internet da propriedade
  /// (o aparelho esta vivo - o app acabou de le-lo). Nao aguarda: e oportunista
  /// e nao pode segurar a tela.
  void _repassarParaNuvemSeNecessario(Map<String, dynamic> dados, int agoraMs) {
    if (api.modoConexao != 'LOCAL') return;
    if (agoraMs - _ultimoRepasseMs < intervaloRepasseNuvem.inMilliseconds) {
      return;
    }
    _ultimoRepasseMs = agoraMs;
    unawaited(api.repassarLeituraParaNuvem(dados));
  }

  @override
  void dispose() {
    _parar();
    super.dispose();
  }
}

/// Registro dos monitores vivos, um por estufa.
class MonitorEstufas with WidgetsBindingObserver {
  MonitorEstufas._();

  static final MonitorEstufas instance = MonitorEstufas._();

  final Map<int, _EntradaMonitor> _monitores = {};
  bool _observando = false;

  /// Monitor da estufa, criado sob demanda. A chave e o id do Isar, nao o
  /// endereco: o produtor pode editar o IP da estufa sem que ela vire outra.
  EstufaMonitor obter({
    required int idEstufa,
    required String ip,
    String? token,
    String? idHardware,
  }) {
    _garantirObservador();

    final existente = _monitores[idEstufa];
    if (existente != null) {
      if (existente.combina(ip: ip, token: token, idHardware: idHardware)) {
        return existente.monitor;
      }
      // Endereco, chave ou id do aparelho mudaram: o ApiService antigo aponta
      // para o lugar errado. Pausa em vez de descartar - alguma tela ainda pode
      // estar segurando esta instancia, e chamar removeListener num
      // ChangeNotifier ja descartado quebra em modo debug.
      existente.monitor.pausar();
      _monitores.remove(idEstufa);
    }

    final api = ApiService(ip, token: token, idHardware: idHardware);
    // Recupera o endereco aprendido em sessoes anteriores antes da primeira
    // sonda: e sem nuvem e sem o nome resolvendo que ele importa, e ai nao houve
    // leitura nenhuma nesta sessao para ensina-lo.
    unawaited(api.carregarIpReportado());
    final monitor = EstufaMonitor(api: api);
    _monitores[idEstufa] = _EntradaMonitor(
      monitor: monitor,
      ip: ip,
      token: token,
      idHardware: idHardware,
    );
    return monitor;
  }

  void _garantirObservador() {
    if (_observando) return;
    // Em teste nao ha binding inicializado; o registro segue util sem o
    // controle de ciclo de vida.
    final binding = WidgetsBinding.instance;
    binding.addObserver(this);
    _observando = true;
  }

  @override
  void didChangeAppLifecycleState(AppLifecycleState state) {
    final emPrimeiroPlano = state == AppLifecycleState.resumed;
    for (final entrada in _monitores.values) {
      if (emPrimeiroPlano) {
        entrada.monitor.retomar();
      } else {
        entrada.monitor.pausar();
      }
    }
  }

  /// O puxar-para-atualizar da lista de estufas: todas buscam de novo ao mesmo
  /// tempo, cada uma procurando o proprio aparelho do zero. Termina quando a
  /// mais lenta termina, para a roda so sumir com os cartoes ja atualizados.
  Future<void> atualizarTodasPorPedido() => Future.wait([
    for (final entrada in _monitores.values)
      entrada.monitor.atualizarPorPedido(),
  ]);

  /// Solta o monitor de uma estufa que saiu da lista.
  void remover(int idEstufa) {
    _monitores.remove(idEstufa)?.monitor.pausar();
  }
}

class _EntradaMonitor {
  final EstufaMonitor monitor;
  final String ip;
  final String? token;
  final String? idHardware;

  const _EntradaMonitor({
    required this.monitor,
    required this.ip,
    required this.token,
    required this.idHardware,
  });

  bool combina({
    required String ip,
    required String? token,
    required String? idHardware,
  }) =>
      this.ip == ip &&
      this.token == token &&
      // O id capturado automaticamente preenche um campo antes vazio; isso nao
      // e uma troca de aparelho, entao nao justifica recriar o ApiService (que
      // ja atualizou o proprio idHardware por dentro).
      (this.idHardware == idHardware || this.idHardware == null);
}
