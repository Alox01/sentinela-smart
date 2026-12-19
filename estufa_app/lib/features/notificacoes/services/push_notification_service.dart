import 'dart:async';
import 'dart:convert';

import 'package:firebase_core/firebase_core.dart';
import 'package:firebase_messaging/firebase_messaging.dart';
import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:flutter_local_notifications/flutter_local_notifications.dart';
import 'package:http/http.dart' as http;

import '../../../models/estufa_entity.dart';
import '../../../services/isar_service.dart';
import '../models/preferencias_notificacao.dart';
import 'monitor_local_service.dart';
import 'preferencias_notificacao_service.dart';
import 'silenciamento_estufas.dart';

bool get _androidCompativel => defaultTargetPlatform == TargetPlatform.android;

@pragma('vm:entry-point')
Future<void> tratarPushEmSegundoPlano(RemoteMessage mensagem) async {
  if (!_androidCompativel) return;
  await Firebase.initializeApp();
  // Alarme que a nuvem mandou como DADOS, sem bloco `notification`: o Android
  // nao desenha nada sozinho, e quem monta o aviso e este codigo. E o que deixa
  // marcar a categoria alarme - sem ela o Android 16+ toca no volume de
  // notificacao (ver `mostrarAlarmeEmSegundoPlano`).
  if (PushNotificationService.ehAlarmeEmDados(mensagem)) {
    await PushNotificationService.instance.mostrarAlarmeEmSegundoPlano(
      mensagem,
    );
  }
}

void registrarTratamentoPushEmSegundoPlano() {
  if (_androidCompativel) {
    FirebaseMessaging.onBackgroundMessage(tratarPushEmSegundoPlano);
  }
}

class PushNotificationService {
  PushNotificationService._();

  static final PushNotificationService instance = PushNotificationService._();

  static const String _cloudApiUrl = String.fromEnvironment('CLOUD_API_URL');
  static const String _apiToken = String.fromEnvironment('ESTUFA_API_TOKEN');

  /// Canal nativo (Kotlin, em `MainActivity`) para o que o Flutter nao expoe.
  /// Hoje so o modo de som do celular — o app precisa saber se esta mudo para
  /// avisar que nenhum alerta vai tocar, nem o de incendio.
  static const MethodChannel _canalSistema = MethodChannel(
    'sentinela/nao_perturbe',
  );

  /// Chave geral em "Silencioso": sem som nenhum, so a mensagem. Vibra se o
  /// celular estiver para vibrar. **O id tem que casar com o da nuvem
  /// (push.js, CANAL_QUIETO) e o do monitor local (CANAL_QUIETO).**
  static const String canalQuietoId = 'sentinela_quieto_v1';
  static const AndroidNotificationChannel _canalQuieto =
      AndroidNotificationChannel(
        canalQuietoId,
        'Avisos em silêncio',
        description: 'Avisos com a chave geral em Silencioso: sem som',
        importance: Importance.high,
        playSound: false,
        enableVibration: true,
      );

  static const AndroidNotificationChannel _canalAlertas =
      AndroidNotificationChannel(
        'sentinela_alertas',
        'Alertas cr\u00edticos',
        description: 'Alertas cr\u00edticos',
        importance: Importance.high,
      );

  /// Temperatura acima do limite de incendio (175 °F). Evento separado do sensor
  /// de chama porque as causas sao independentes - o produtor pode querer
  /// desligar o aviso de uma sem perder o da outra.
  ///
  /// **Mesma sirene do incendio**, e `_v2` por causa disso. Som diferente so vale
  /// quando leva a uma acao diferente, e estes dois significam a mesma coisa para
  /// quem esta dormindo: risco de fogo, va agora. Antes ele soava igual a um
  /// desvio comum de temperatura — o produtor acordava, reconhecia o som de
  /// sempre e voltava a dormir. Os sons ficam agrupados por ACAO: sirene do fogo
  /// e "sair", `alarme_estufa` e "ir conferir".
  ///
  /// O canal continua sendo o seu: mesmo som, canais diferentes, para o produtor
  /// silenciar um sem levar o outro e cada aviso aparecer com o nome certo nas
  /// configuracoes do Android.
  /// **Tem que casar com `CANAL_TEMP_MUITO_ALTA` em `estufa_server/push.js`.**
  static const String canalTempMuitoAltaId = 'sentinela_temp_muito_alta_v2';

  static AndroidNotificationChannel _canalTempMuitoAlta() =>
      AndroidNotificationChannel(
        canalTempMuitoAltaId,
        'Temperatura muito elevada',
        description:
            'Toca como alarme quando a temperatura passa do limite de risco '
            'de incêndio.',
        importance: Importance.max,
        playSound: true,
        sound: const RawResourceAndroidNotificationSound('sirene_incendio'),
        audioAttributesUsage: AudioAttributesUsage.alarm,
        enableVibration: true,
        vibrationPattern: Int64List.fromList([0, 1000, 400, 1000, 400, 1000]),
      );

  /// Aparelho mudo tira da cama: as 3h da manha pode ser queda de energia
  /// com a estufada em andamento. Antes este aviso ia no canal do INCENDIO
  /// (o watchdog o marca como critico) - acordava, mas aparecia como "Incendio"
  /// nas configuracoes do Android, e o produtor nao conseguia silenciar um sem
  /// perder o outro.
  /// **Tem que casar com `CANAL_SEM_COMUNICACAO` em `estufa_server/push.js`.**
  static const String canalSemComunicacaoId = 'sentinela_sem_comunicacao_v1';

  static AndroidNotificationChannel _canalSemComunicacao() =>
      AndroidNotificationChannel(
        canalSemComunicacaoId,
        'Sem comunicação',
        description:
            'Toca como alarme, em volume alto, quando a estufa para de '
            'se comunicar.',
        importance: Importance.max,
        playSound: true,
        sound: const RawResourceAndroidNotificationSound('alarme_estufa'),
        audioAttributesUsage: AudioAttributesUsage.alarm,
        enableVibration: true,
        vibrationPattern: Int64List.fromList([
          0,
          400,
          200,
          400,
          200,
          400,
          200,
          400,
        ]),
      );

  /// Temperatura fora da faixa: toca em volume de **alarme**, como o incendio.
  /// E de madrugada que esse aviso precisa acordar alguem, e o volume de
  /// notificacao costuma estar baixo justamente nessa hora.
  ///
  /// Canal separado do incendio, e nao o mesmo, porque cada um tem a sua
  /// historia de configuracao no Android: o produtor pode querer silenciar um
  /// sem perder o outro, e um canal ja criado nao se reconfigura.
  ///
  /// Usa a mesma sirene do incendio - e o unico som longo disponivel, e o toque
  /// precisa ser **persistente** para acordar, nao um bipe. A vibracao e mais
  /// espacada que a do fogo, o que ajuda a distinguir de perto; pelo som, os
  /// dois sao parecidos (ver ressalva em NOTIFICACOES_PUSH.md).
  /// **Tem que casar com `CANAL_TEMPERATURA` em `estufa_server/push.js`.**
  ///
  /// v2: toque de 1 min (`alarme_estufa_1min`, o mesmo som duas vezes), pedido
  /// do produtor - repete a cada 1 min 30 s. So o app usa este canal: ele monta
  /// o alarme (mensagem de dados) e o monitor local tambem. A nuvem segue com o
  /// v1 no push pronto, para app antigo, que nao tem o v2.
  static const String canalTemperaturaId = 'sentinela_temperatura_v2';

  static AndroidNotificationChannel _canalTemperatura() =>
      AndroidNotificationChannel(
        canalTemperaturaId,
        'Temperatura fora da faixa',
        description:
            'Toca como alarme, em volume alto, quando a temperatura sai da '
            'faixa do ajuste.',
        importance: Importance.max,
        playSound: true,
        sound: const RawResourceAndroidNotificationSound('alarme_estufa_1min'),
        audioAttributesUsage: AudioAttributesUsage.alarm,
        enableVibration: true,
        vibrationPattern: Int64List.fromList([0, 800, 600, 800, 600, 800]),
      );

  /// O numero no fim sobe a cada mudanca de som ou importancia, e nao e
  /// enfeite: o Android **congela a configuracao de um canal quando ele e
  /// criado**, entao trocar o som sem trocar o ID nao muda nada em celular que
  /// ja tem o app. Canal novo e a unica forma de a mudanca valer para todo
  /// mundo. Foi `_v2` quando o bipe curto padrao virou som longo; e `_v3` desde
  /// que o incendio ganhou sirene propria (`sirene_incendio.mp3`, 24 s).
  ///
  /// **Tem que casar com o `channelId` que o servidor envia**
  /// (`estufa_server/push.js`) — divergir faz o Android entregar no canal padrao
  /// e o alerta perde o som de alarme, sem erro nenhum aparecer.
  static const String canalCriticoId = 'sentinela_critico_v3';

  /// Som longo e em volume de ALARME (nao de notificacao). Essa distincao e o
  /// ponto principal: o volume de notificacao costuma ficar baixo, enquanto o
  /// de alarme e o que as pessoas mantem alto justamente para acordar.
  ///
  /// Sirene propria, diferente da dos outros canais: fogo e a unica situacao em
  /// que a resposta e SAIR, e nao ir conferir. De olhos fechados, as 3h da manha,
  /// a diferenca precisa estar no som \u2014 a vibracao sozinha nao carrega isso.
  static AndroidNotificationChannel _canalCritico() =>
      AndroidNotificationChannel(
        canalCriticoId,
        'Inc\u00eandio',
        description:
            'Toca como alarme, em volume alto, mesmo de madrugada. '
            'Reservado a inc\u00eandio.',
        importance: Importance.max,
        playSound: true,
        sound: const RawResourceAndroidNotificationSound('sirene_incendio'),
        audioAttributesUsage: AudioAttributesUsage.alarm,
        enableVibration: true,
        vibrationPattern: Int64List.fromList([0, 1000, 500, 1000, 500, 1000]),
      );

  final FlutterLocalNotificationsPlugin _notificacoesLocais =
      FlutterLocalNotificationsPlugin();

  StreamSubscription<String>? _tokenSubscription;
  StreamSubscription<RemoteMessage>? _mensagemSubscription;
  String? _tokenPush;
  bool _inicializado = false;

  Future<void> inicializar() async {
    if (_inicializado || !_androidCompativel) return;

    try {
      await Firebase.initializeApp();
      await _inicializarNotificacoesLocais();

      final messaging = FirebaseMessaging.instance;
      await messaging.requestPermission(alert: true, badge: true, sound: true);

      _tokenPush = await messaging.getToken();
      // O monitor local usa o token para dizer a nuvem "ja mostrei este
      // alarme aqui" (ver MonitorLocalService); ele foi configurado antes de o
      // token existir.
      unawaited(_atualizarMonitorLocal());
      _tokenSubscription = messaging.onTokenRefresh.listen((token) {
        _tokenPush = token;
        unawaited(sincronizarEstufas());
        unawaited(_atualizarMonitorLocal());
      });
      _mensagemSubscription = FirebaseMessaging.onMessage.listen((mensagem) {
        unawaited(_mostrarMensagemEmPrimeiroPlano(mensagem));
      });
      PreferenciasNotificacaoService.instance.addListener(
        _preferenciasAlteradas,
      );

      _inicializado = true;
      await sincronizarEstufas();
    } catch (erro) {
      debugPrint('Push indisponível neste dispositivo: $erro');
    }
  }

  AndroidFlutterLocalNotificationsPlugin? get _android => _notificacoesLocais
      .resolvePlatformSpecificImplementation<
        AndroidFlutterLocalNotificationsPlugin
      >();

  Future<void> _inicializarNotificacoesLocais() async {
    const settings = InitializationSettings(
      android: AndroidInitializationSettings('@mipmap/ic_launcher'),
    );
    await _notificacoesLocais.initialize(settings: settings);

    final android = _android;
    // A permissao vem ANTES de criar os canais: um canal criado com
    // `bypassDnd: true` sem a permissao concedida nasce sem o bypass, calado,
    // e o Android nao deixa corrigir depois sem recriar o canal.
    await android?.requestNotificationsPermission();
    await _criarCanais();
  }

  Future<void> _criarCanais() async {
    final android = _android;
    await android?.createNotificationChannel(_canalAlertas);
    await android?.createNotificationChannel(_canalQuieto);
    await android?.createNotificationChannel(_canalCritico());
    await android?.createNotificationChannel(_canalTemperatura());
    await android?.createNotificationChannel(_canalSemComunicacao());
    await android?.createNotificationChannel(_canalTempMuitoAlta());
  }

  /// Modo de som do celular: `normal`, `vibrar` ou `silencioso`.
  ///
  /// No silencioso **nenhum aviso toca**, nem o de incêndio — medido no
  /// aparelho, e é o Android, não o app. Como é o estado em que se entra sem
  /// querer (baixando o volume, sobrando de uma reunião), a tela avisa em vez de
  /// deixar o alerta simplesmente não tocar de madrugada.
  Future<String> modoDeSom() async {
    if (!_androidCompativel) return 'normal';
    try {
      final modo = await _canalSistema.invokeMethod<String>('modoDeSom');
      return modo ?? 'normal';
    } catch (erro) {
      debugPrint('Nao foi possivel ler o modo de som: $erro');
      return 'normal';
    }
  }

  void _preferenciasAlteradas() {
    unawaited(sincronizarEstufas());
  }

  /// Resultado do ultimo registro por aparelho. Em memoria de proposito: o app
  /// reinscreve todas as estufas ao abrir, entao o valor se refaz sozinho e
  /// guardar em disco arriscaria mostrar "vigiada" com base em ontem.
  final Map<String, bool> _vigiadas = {};

  Future<void> sincronizarEstufas() async {
    if (!_inicializado || _tokenPush == null) return;
    try {
      final estufas = await IsarService.instance.listarEstufas();
      for (final estufa in estufas) {
        await registrarEstufa(estufa);
      }
      await _descartarInscricoesOrfas(estufas);
    } catch (erro) {
      debugPrint('Não foi possível sincronizar o push: $erro');
    }
  }

  /// Monta o pedido de `/push/dispositivos/sincronizar`.
  ///
  /// A chave de qualquer estufa serve, porque a rota fala do CELULAR e nao de
  /// um aparelho. Mas ela tem de ir junto com o `idHardware` DA MESMA estufa:
  /// a nuvem confere a chave contra o aparelho citado no pedido, e sem
  /// `idHardware` no corpo nao ha com o que conferir. Era assim ate 18/12/2026:
  /// o pedido levava so a lista `idHardwares`, a nuvem respondia 401 a todos e
  /// a limpeza nunca rodou - inscricoes de agosto continuavam no banco.
  @visibleForTesting
  static ({String? chave, Map<String, Object> corpo}) pedidoDeSincronizacao(
    String tokenPush,
    List<EstufaEntity> estufas,
  ) {
    final ids = estufas
        .map((e) => e.idHardware?.trim())
        .where((id) => id != null && id.isNotEmpty)
        .cast<String>()
        .toList();
    EstufaEntity? dona;
    for (final estufa in estufas) {
      final chave = estufa.tokenAcesso?.trim();
      final id = estufa.idHardware?.trim();
      if (chave != null && chave.isNotEmpty && id != null && id.isNotEmpty) {
        dona = estufa;
        break;
      }
    }
    return (
      chave: dona?.tokenAcesso?.trim(),
      corpo: {
        'tokenPush': tokenPush,
        'idHardwares': ids,
        if (dona != null) 'idHardware': dona.idHardware!.trim(),
      },
    );
  }

  /// Conta a nuvem quais estufas este celular acompanha, para ela descartar o
  /// resto. Apagar uma a uma nao bastava: o DELETE de uma estufa removida pode
  /// se perder, e nada tentava de novo — o vigia seguia olhando um aparelho que
  /// nao pertence a estufa nenhuma, sem nada indicar isso em lugar algum.
  Future<void> _descartarInscricoesOrfas(List<EstufaEntity> estufas) async {
    final token = _tokenPush;
    final uri = _uriPush('/push/dispositivos/sincronizar');
    if (token == null || uri == null) return;

    final pedido = pedidoDeSincronizacao(token, estufas);

    try {
      await http
          .post(
            uri,
            headers: _headersJson(pedido.chave),
            body: jsonEncode(pedido.corpo),
          )
          .timeout(const Duration(seconds: 8));
    } catch (erro) {
      debugPrint('Não foi possível limpar inscrições antigas: $erro');
    }
  }

  Future<void> registrarEstufa(EstufaEntity estufa) => _registrarDispositivo(
    idHardware: estufa.idHardware?.trim(),
    tokenAcesso: estufa.tokenAcesso,
    nome: estufa.nome.trim(),
  );

  /// Reenvia as preferencias de um aparelho (ex.: depois de silenciar ou religar
  /// os avisos daquela estufa). O servidor passa a suprimir ou liberar os avisos
  /// desse aparelho conforme o conjunto enviado.
  Future<void> atualizarPreferenciasDispositivo({
    required String idHardware,
    String? tokenAcesso,
  }) => _registrarDispositivo(
    idHardware: idHardware.trim(),
    tokenAcesso: tokenAcesso,
  );

  /// [nome] vai junto para o servidor poder dizer *qual* estufa esta alertando:
  /// o titulo do push e montado la, e o nome so existe aqui no celular. Vai
  /// nulo quando quem chama nao o tem em maos (reenvio de preferencias) - e o
  /// servidor entao preserva o que ja guardou.
  Future<void> _registrarDispositivo({
    String? idHardware,
    String? tokenAcesso,
    String? nome,
  }) async {
    final token = _tokenPush;
    final uri = _uriPush('/push/dispositivos');
    if (idHardware == null || idHardware.isEmpty) {
      // Sem id nao ha a quem amarrar o aviso, entao esta estufa nunca sera
      // vigiada. E o caso que passou despercebido: um aparelho ficou 24 h fora
      // do ar e nenhum aviso saiu, porque ninguem estava inscrito nele.
      return;
    }
    if (!_inicializado || token == null || uri == null) {
      _vigiadas[idHardware] = false;
      return;
    }

    await SilenciamentoEstufas.instance.carregar();

    try {
      final resposta = await http
          .post(
            uri,
            headers: _headersJson(tokenAcesso),
            body: jsonEncode({
              'tokenPush': token,
              'idHardware': idHardware,
              'plataforma': 'android',
              'preferencias': _prefsParaDispositivo(idHardware),
              if (nome != null && nome.isNotEmpty) 'nome': nome,
            }),
          )
          .timeout(const Duration(seconds: 8));
      final ok = resposta.statusCode >= 200 && resposta.statusCode < 300;
      _vigiadas[idHardware] = ok;
      if (!ok) {
        debugPrint('Registro do push recusado (${resposta.statusCode}).');
      }
    } catch (erro) {
      _vigiadas[idHardware] = false;
      debugPrint('Registro do push adiado: $erro');
    }
  }

  /// Esta estufa esta mesmo inscrita para receber avisos neste celular?
  ///
  /// `null` = ainda nao se tentou nesta sessao. `false` = tentou e nao entrou,
  /// ou a estufa nao tem id. Existe porque uma estufa NAO vigiada era
  /// indistinguivel de uma vigiada na tela: o registro e melhor esforco, e uma
  /// falha silenciosa so aparecia olhando o banco da nuvem.
  bool? vigiada(String? idHardware) {
    final id = idHardware?.trim();
    if (id == null || id.isEmpty) return false;
    return _vigiadas[id];
  }

  /// Preferencias a enviar para UM aparelho: as globais, mas se aquela estufa
  /// estiver silenciada, mantem so os avisos que nunca calam (incendio e sem
  /// comunicacao) e desliga o resto — sem tocar nas preferencias globais.
  Map<String, dynamic> _prefsParaDispositivo(String idHardware) {
    final servico = PreferenciasNotificacaoService.instance;
    final base = servico.efetivas.toJson();
    if (SilenciamentoEstufas.instance.silenciada(idHardware)) {
      // Os dois avisos de risco de fogo e o de aparelho mudo atravessam o
      // silenciamento: sao os que valem uma ida a estufa mesmo de madrugada.
      const sempreAvisam = {
        'incendio',
        'temperaturaMuitoAlta',
        'semComunicacao',
      };
      for (final chave in base.keys.toList()) {
        if (!sempreAvisam.contains(chave)) {
          base[chave] = {'notificar': false, 'tocarVibrar': false};
        }
      }
    }
    // Diz a nuvem que este app monta o alarme sozinho a partir de uma mensagem
    // de dados. So com este aviso ela deixa de mandar o push pronto - app
    // antigo, que nao sabe montar, continua recebendo o push de sempre.
    base[chaveAlarmeComoDados] = true;
    // Chave geral em "silencioso": a nuvem manda pelo canal quieto (sem som
    // nenhum), e nao pelo comum, que bipa.
    base['modoAvisos'] = servico.modo.chave;
    return base;
  }

  /// Nome do aviso acima. **Tem que casar com `alarmeComoDados` em
  /// `estufa_server/routes/alertas_push.js`.**
  static const String chaveAlarmeComoDados = 'alarmeComoDados';

  /// A mensagem e um alarme mandado como dados (titulo no `data`, sem bloco
  /// `notification`)?
  static bool ehAlarmeEmDados(RemoteMessage mensagem) =>
      mensagem.notification == null &&
      (mensagem.data['titulo']?.toString().isNotEmpty ?? false);

  /// Monta o alarme com o app fechado. Roda num isolate proprio, sem a tela:
  /// nada do que o app carrega na abertura existe aqui, entao inicializa o
  /// plugin e garante os canais. As preferencias (avisar, tocar) a nuvem ja
  /// aplicou antes de mandar; `acorda` vem resolvido na mensagem.
  Future<void> mostrarAlarmeEmSegundoPlano(RemoteMessage mensagem) async {
    try {
      await _notificacoesLocais.initialize(
        settings: const InitializationSettings(
          android: AndroidInitializationSettings('@mipmap/ic_launcher'),
        ),
      );
      await _criarCanais();
      // A chave geral pode ter mudado depois que a nuvem soube: vale a do
      // celular.
      final servico = PreferenciasNotificacaoService.instance;
      await servico.recarregar();
      if (servico.modo == ModoAvisos.desligado) return;
      final quieto = servico.modo == ModoAvisos.silencioso;
      await _exibir(
        mensagem,
        evento: _eventoDaMensagem(mensagem),
        acorda: !quieto && mensagem.data['acorda'] == 'true',
        quieto: quieto,
      );
    } catch (erro) {
      debugPrint('Nao foi possivel montar o alarme em segundo plano: $erro');
    }
  }

  Future<void> removerEstufa(EstufaEntity estufa) async {
    final token = _tokenPush;
    final idHardware = estufa.idHardware?.trim();
    final uri = _uriPush('/push/dispositivos');
    // Sem id nunca houve inscricao a desfazer.
    if (idHardware == null || idHardware.isEmpty) return;
    if (!_inicializado || token == null || uri == null) {
      _vigiadas[idHardware] = false;
      return;
    }

    try {
      await http
          .delete(
            uri,
            headers: _headersJson(estufa.tokenAcesso),
            body: jsonEncode({'tokenPush': token, 'idHardware': idHardware}),
          )
          .timeout(const Duration(seconds: 8));
    } catch (erro) {
      debugPrint('Remoção do push adiada: $erro');
    }
  }

  /// Token deste celular no Firebase; nulo antes de [inicializar].
  String? get tokenPush => _tokenPush;

  /// Endereco da nuvem sem a barra final; nulo sem `CLOUD_API_URL`.
  String? get urlNuvem {
    final base = _cloudApiUrl.trim().replaceFirst(RegExp(r'/+$'), '');
    return base.isEmpty ? null : base;
  }

  Future<void> _atualizarMonitorLocal() async {
    final monitor = MonitorLocalService.instance;
    if (monitor.ativo) await monitor.sincronizarEstufas();
  }

  Uri? _uriPush(String caminho) {
    final base = _cloudApiUrl.trim();
    if (base.isEmpty) return null;
    return Uri.tryParse('${base.replaceFirst(RegExp(r'/+$'), '')}$caminho');
  }

  /// A chave da propria estufa vem primeiro: e ela que o produtor cadastra no
  /// app e que o servidor espera. O token de build (`--dart-define`) e so
  /// fallback - so com ele o registro ia sem autenticacao e levava 401 calado.
  Map<String, String> _headersJson([String? tokenEstufa]) {
    final token = (tokenEstufa?.trim().isNotEmpty ?? false)
        ? tokenEstufa!.trim()
        : _apiToken.trim();
    return {
      'Content-Type': 'application/json',
      if (token.isNotEmpty) ...{
        'Authorization': 'Bearer $token',
        'X-Device-Token': token,
      },
    };
  }

  /// Cala a sirene dos avisos ao abrir o app.
  ///
  /// A sirene dura 30 s e so parava ao puxar a barra de notificacoes — mas quem
  /// abriu o app **ja viu** o problema, e continuar tocando enquanto ele olha a
  /// tela so ensina o produtor a silenciar tudo. Abrir o app e o unico gesto que
  /// significa "eu vi" sem ambiguidade: destrancar o celular pode ser para outra
  /// coisa, e ai o aviso morreria sem ninguem ter lido.
  ///
  /// So os canais que tocam como alarme sao cancelados. A sirene do proprio
  /// aparelho, na estufa, nao e afetada — ela e hardware.
  Future<void> calarAvisosSonoros() async {
    if (!_androidCompativel) return;
    // Cancela TUDO, sem tentar escolher. A versao anterior listava as
    // notificacoes ativas para cancelar so as que tocam e preservar as
    // informativas na barra - e falhou justamente com o alarme de incendio,
    // porque essa consulta nem sempre enxerga o que o Android postou a partir
    // do push. Preservar um lembrete na barra nao vale o risco de a sirene nao
    // parar, e o que sai da barra continua visivel dentro do app.
    try {
      await _notificacoesLocais.cancelAll();
    } catch (erro) {
      debugPrint('Nao foi possivel calar os avisos: $erro');
    }
  }

  /// Canal de alarme de cada evento. Espelha `CANAIS_QUE_ACORDAM` do servidor —
  /// se os dois divergirem, o Android entrega no canal padrao e o alerta perde o
  /// som de alarme sem erro nenhum aparecer.
  static String _canalDoEvento(EventoNotificacao evento) => switch (evento) {
    EventoNotificacao.incendio => canalCriticoId,
    EventoNotificacao.temperaturaMuitoAlta => canalTempMuitoAltaId,
    EventoNotificacao.alarmeProcesso => canalTemperaturaId,
    EventoNotificacao.semComunicacao => canalSemComunicacaoId,
    // O lembrete de agendamento e local, montado pelo AgendamentoService; nunca
    // chega por push. Cai no canal comum se algum dia chegar.
    EventoNotificacao.ajusteAgendado => _canalAlertas.id,
  };

  Future<void> _mostrarMensagemEmPrimeiroPlano(RemoteMessage mensagem) async {
    final evento = _eventoDaMensagem(mensagem);
    final servico = PreferenciasNotificacaoService.instance;
    final opcao = servico.efetivas.opcao(evento);
    if (!opcao.notificar) return;

    final critico = evento.critico;
    // Quem acorda: fogo, temperatura fora da faixa e aparelho mudo. O servidor
    // manda isso resolvido porque "sem comunicacao" e "voltou a se comunicar"
    // compartilham o mesmo evento, e so um dos dois deve tocar - daqui nao daria
    // para saber qual e.
    //
    // "Tocar" desligado nao silencia o aviso: ele so deixa de ser alarme e passa
    // a ser notificacao comum, com bipe e vibracao seguindo a configuracao do
    // proprio celular - como em qualquer app.
    final acorda =
        opcao.tocarVibrar &&
        (mensagem.data['acorda'] == 'true' ||
            critico ||
            evento == EventoNotificacao.alarmeProcesso);
    await _exibir(
      mensagem,
      evento: evento,
      acorda: acorda,
      quieto: servico.modo == ModoAvisos.silencioso,
    );
  }

  /// Desenha o aviso. Serve ao push pronto (app aberto) e ao alarme mandado
  /// como dados (app aberto ou fechado): titulo, corpo e marca vem do bloco
  /// `notification` no primeiro caso e do `data` no segundo.
  Future<void> _exibir(
    RemoteMessage mensagem, {
    required EventoNotificacao evento,
    required bool acorda,
    bool quieto = false,
  }) async {
    final titulo =
        mensagem.notification?.title ??
        mensagem.data['titulo']?.toString() ??
        evento.titulo;
    final corpo =
        mensagem.notification?.body ??
        mensagem.data['corpo']?.toString() ??
        mensagem.data['mensagem']?.toString() ??
        evento.descricao;
    // Um canal por assunto, para o produtor silenciar um sem perder os outros
    // nas configuracoes do Android.
    final canalId = quieto
        ? canalQuietoId
        : !acorda
        ? _canalAlertas.id
        : _canalDoEvento(evento);

    // Com o app aberto quem monta a notificacao e este codigo; com o app
    // fechado quem monta e o Android, so com o que esta no canal. Por isso o
    // som de alarme aparece nos dois lugares - senao o alerta seria forte de
    // madrugada e fraco com o app na mao.
    // Marca que a nuvem poe no push (`sentinela:<id>:<evento>`), a mesma do
    // monitor local sem internet. Com ela o Android troca um aviso pelo outro
    // em vez de mostrar o mesmo alarme duas vezes.
    final marca =
        mensagem.notification?.android?.tag ??
        mensagem.data['marca']?.toString();
    final detalhes = NotificationDetails(
      android: AndroidNotificationDetails(
        canalId,
        tag: marca,
        quieto
            ? _canalQuieto.name
            : acorda
            ? evento.titulo
            : _canalAlertas.name,
        channelDescription: quieto
            ? _canalQuieto.description
            : acorda
            ? null
            : _canalAlertas.description,
        importance: acorda ? Importance.max : Importance.high,
        priority: acorda ? Priority.max : Priority.high,
        // Sem `silent`: mesmo com o toque desligado o aviso continua sendo uma
        // notificacao comum. Quem decide se ela bipa, vibra ou so aparece na
        // tela e a configuracao do celular, nao o app.
        playSound: !quieto,
        sound: acorda
            ? const RawResourceAndroidNotificationSound('alarme_estufa')
            : null,
        audioAttributesUsage: acorda
            ? AudioAttributesUsage.alarm
            : AudioAttributesUsage.notification,
        // Desde o Android 16 o sistema so toca no volume de ALARME a notificacao
        // marcada como categoria alarme; sem isso ele troca o volume pelo de
        // notificacao, sem aviso. Medido no S25 em 19/12/2026: o canal pedia
        // alarme e o som saiu a 5/15 do volume de notificacao, quase mudo.
        category: acorda ? AndroidNotificationCategory.alarm : null,
        enableVibration: true,
      ),
    );
    await _notificacoesLocais.show(
      // Com marca, o id e 0: e o par (marca, 0) que o Android usa quando ele
      // mesmo desenha o push com o app fechado.
      id: marca != null
          ? 0
          : mensagem.messageId?.hashCode ??
                DateTime.now().millisecondsSinceEpoch.remainder(1 << 31),
      title: titulo,
      body: corpo,
      notificationDetails: detalhes,
      payload: jsonEncode(mensagem.data),
    );
  }

  EventoNotificacao _eventoDaMensagem(RemoteMessage mensagem) {
    final chave = mensagem.data['evento']?.toString();
    return EventoNotificacao.values.firstWhere(
      (evento) => evento.chave == chave,
      orElse: () => EventoNotificacao.alarmeProcesso,
    );
  }

  Future<void> encerrar() async {
    PreferenciasNotificacaoService.instance.removeListener(
      _preferenciasAlteradas,
    );
    await _tokenSubscription?.cancel();
    await _mensagemSubscription?.cancel();
    _inicializado = false;
  }
}
