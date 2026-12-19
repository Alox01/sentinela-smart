import 'dart:convert';

import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';

import '../../../services/isar_service.dart';
import '../../hub/services/modo_conexao_local.dart';
import '../models/preferencias_notificacao.dart';
import 'preferencias_notificacao_service.dart';
import 'push_notification_service.dart';

class MonitorLocalService extends ChangeNotifier {
  MonitorLocalService._();

  static final instance = MonitorLocalService._();
  static const _canal = MethodChannel('sentinela/monitor_local');

  bool ativo = false;
  bool get compativel => defaultTargetPlatform == TargetPlatform.android;

  /// O app esta fora da otimizacao de bateria do Android. Sem isso a Samsung
  /// encerra o monitor algum tempo depois de a tela apagar.
  bool semOtimizacaoBateria = true;

  Future<void> atualizarBateria() async {
    if (!compativel) return;
    try {
      semOtimizacaoBateria =
          await _canal.invokeMethod<bool>('semOtimizacaoBateria') ?? true;
    } on PlatformException {
      semOtimizacaoBateria = true;
    }
    notifyListeners();
  }

  Future<void> pedirSemOtimizacaoBateria() async {
    if (!compativel) return;
    await _canal.invokeMethod<void>('pedirSemOtimizacaoBateria');
  }

  /// O produtor abriu esta estufa: o monitor para de repetir o alarme em curso,
  /// como a nuvem faz no `/push/reconhecer`.
  Future<void> reconhecer(String? idHardware) async {
    final id = idHardware?.trim() ?? '';
    if (!compativel || id.isEmpty) return;
    try {
      await _canal.invokeMethod<void>('reconhecer', {'idHardware': id});
    } on PlatformException catch (erro) {
      debugPrint('Monitor local nao registrou o "eu vi": $erro');
    }
  }

  Future<void> carregarESincronizar() async {
    if (!compativel) return;
    ativo = await _canal.invokeMethod<bool>('estado') ?? false;
    await atualizarBateria();
    if (ativo) await sincronizarEstufas();
  }

  Future<void> definir(bool valor) async {
    if (!compativel) return;
    ativo = valor;
    notifyListeners();
    await sincronizarEstufas();
    if (valor) {
      await atualizarBateria();
      if (!semOtimizacaoBateria) await pedirSemOtimizacaoBateria();
    }
  }

  Future<void> sincronizarEstufas() async {
    if (!compativel) return;
    final estufas = await IsarService.instance.listarEstufas();
    final servicoPrefs = PreferenciasNotificacaoService.instance;
    final preferencias = servicoPrefs.efetivas;
    final push = PushNotificationService.instance;
    final configuracao = {
      // Para o monitor dizer a nuvem "ja mostrei este alarme aqui" e o push
      // do Firebase nao tocar de novo pelo mesmo alarme. Vazios, o monitor so
      // nao avisa a nuvem: o alarme local sai igual.
      'tokenPush': push.tokenPush ?? '',
      'nuvem': push.urlNuvem ?? '',
      // Por onde procurar as estufas (tela Conexao local), igual ao app.
      'modoConexao': PreferenciaConexaoLocal.instance.modo.chave,
      // Chave geral dos avisos: em silencioso o monitor usa o canal quieto.
      'modoAvisos': servicoPrefs.modo.chave,
      'estufas': [
        for (final estufa in estufas)
          {
            'chave': estufa.chave,
            'nome': estufa.nome,
            'endereco': estufa.ip,
            'idHardware': estufa.idHardware ?? '',
            'token': estufa.tokenAcesso ?? '',
          },
      ],
      'preferencias': {
        for (final evento in [
          EventoNotificacao.incendio,
          EventoNotificacao.temperaturaMuitoAlta,
          EventoNotificacao.alarmeProcesso,
          // Perda de contato com a estufa: o monitor toca "sem comunicacao"
          // para quem nao tem sinal de celular na propriedade.
          EventoNotificacao.semComunicacao,
        ])
          evento.chave: preferencias.opcao(evento).toJson(),
      },
    };
    await _canal.invokeMethod<void>('configurar', {
      'ativo': ativo,
      'estufas': jsonEncode(configuracao),
    });
  }
}
