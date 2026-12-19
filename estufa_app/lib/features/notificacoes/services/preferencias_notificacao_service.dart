import 'package:flutter/foundation.dart';
import 'package:shared_preferences/shared_preferences.dart';

import '../models/preferencias_notificacao.dart';

/// Guarda as preferencias de notificacao (global) e avisa quem escuta quando
/// mudam. Fonte unica: a tela de preferencias edita, o resto do app le daqui
/// para respeitar os interruptores mesmo com o app aberto (e, mais tarde, para
/// o servidor de push saber o que suprimir).
class PreferenciasNotificacaoService extends ChangeNotifier {
  static const String _chave = 'preferencias_notificacao_v1';
  static const String _chaveModo = 'modo_avisos_v1';

  static final PreferenciasNotificacaoService instance =
      PreferenciasNotificacaoService._();

  PreferenciasNotificacaoService._();

  PreferenciasNotificacao _preferencias = PreferenciasNotificacao.padrao();
  bool _carregado = false;

  ModoAvisos _modo = ModoAvisos.normal;

  /// As escolhas por evento, como o produtor deixou (a tela edita estas).
  PreferenciasNotificacao get preferencias => _preferencias;

  /// Chave geral: normal, silencioso ou desligado.
  ModoAvisos get modo => _modo;

  /// O que vale de verdade, com a chave geral aplicada. E o que vai para a
  /// nuvem, para o monitor local e para o aviso com o app aberto.
  PreferenciasNotificacao get efetivas => _preferencias.comModo(_modo);

  bool get carregado => _carregado;

  /// Relido do disco: o alarme com o app fechado roda num isolate separado,
  /// que nao ve a memoria do app.
  Future<void> recarregar() async {
    _carregado = false;
    await carregar();
  }

  Future<void> definirModo(ModoAvisos modo) async {
    _modo = modo;
    notifyListeners();
    try {
      final prefs = await SharedPreferences.getInstance();
      await prefs.setString(_chaveModo, modo.chave);
    } catch (_) {
      // Melhor esforco: em memoria ja vale.
    }
  }

  Future<void> carregar() async {
    if (_carregado) return;
    try {
      final prefs = await SharedPreferences.getInstance();
      _preferencias = PreferenciasNotificacao.fromJsonString(
        prefs.getString(_chave),
      );
      _modo = ModoAvisos.daChave(prefs.getString(_chaveModo));
    } catch (_) {
      _preferencias = PreferenciasNotificacao.padrao();
    }
    _carregado = true;
    notifyListeners();
  }

  Future<void> atualizar(PreferenciasNotificacao novas) async {
    _preferencias = novas;
    notifyListeners();
    try {
      final prefs = await SharedPreferences.getInstance();
      await prefs.setString(_chave, novas.toJsonString());
    } catch (_) {
      // Persistir e melhor esforco: a UI ja refletiu a mudanca em memoria.
    }
  }
}
