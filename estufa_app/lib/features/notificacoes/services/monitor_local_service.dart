import 'dart:convert';

import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';

import '../../../services/isar_service.dart';
import '../models/preferencias_notificacao.dart';
import 'preferencias_notificacao_service.dart';

class MonitorLocalService extends ChangeNotifier {
  MonitorLocalService._();

  static final instance = MonitorLocalService._();
  static const _canal = MethodChannel('sentinela/monitor_local');

  bool ativo = false;
  bool get compativel => defaultTargetPlatform == TargetPlatform.android;

  Future<void> carregarESincronizar() async {
    if (!compativel) return;
    ativo = await _canal.invokeMethod<bool>('estado') ?? false;
    notifyListeners();
    if (ativo) await sincronizarEstufas();
  }

  Future<void> definir(bool valor) async {
    if (!compativel) return;
    ativo = valor;
    notifyListeners();
    await sincronizarEstufas();
  }

  Future<void> sincronizarEstufas() async {
    if (!compativel) return;
    final estufas = await IsarService.instance.listarEstufas();
    final preferencias = PreferenciasNotificacaoService.instance.preferencias;
    final configuracao = {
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
