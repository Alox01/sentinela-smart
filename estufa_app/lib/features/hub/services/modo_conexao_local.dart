import 'package:flutter/foundation.dart';
import 'package:shared_preferences/shared_preferences.dart';

/// Por onde o app procura as estufas na rede local. Vale para TODAS as estufas
/// de uma vez: o Hub atende a propriedade inteira, entao escolher por estufa
/// nao faria sentido.
///
/// E ordem de tentativa, nao exclusividade (menos no [semHub]): se o caminho
/// preferido nao responde, o outro continua de reserva, e a nuvem fica por
/// ultimo. "So pelo Hub" deixaria o produtor sem aviso nenhum no dia em que o
/// Hub desligasse junto com a internet, com a estufa ali no Wi-Fi.
enum ModoConexaoLocal {
  /// Direto no aparelho pelo Wi-Fi; o Hub so se nenhum endereco responder.
  automatico(
    'automatico',
    'Automático',
    'Direto pelo Wi-Fi; se não achar, tenta o Hub.',
  ),

  /// Hub primeiro; direto pelo Wi-Fi se o Hub nao responder.
  hubPrimeiro(
    'hubPrimeiro',
    'Hub primeiro',
    'Tenta o Hub; se não achar, vai direto pelo Wi-Fi.',
  ),

  /// Nunca procura o Hub. Para quem nao tem um: poupa a espera de tentar um
  /// Hub que nao existe quando a estufa esta fora do alcance.
  semHub(
    'semHub',
    'Sem Hub',
    'Só direto pelo Wi-Fi. Use se você não tem o Hub.',
  );

  const ModoConexaoLocal(this.chave, this.titulo, this.descricao);

  /// Gravada no celular e mandada ao monitor local. **Tem que casar com
  /// `RegrasAlarmeLocal.enderecos` (Kotlin).**
  final String chave;
  final String titulo;
  final String descricao;

  static ModoConexaoLocal daChave(String? chave) => values.firstWhere(
    (modo) => modo.chave == chave,
    orElse: () => ModoConexaoLocal.automatico,
  );
}

class PreferenciaConexaoLocal extends ChangeNotifier {
  PreferenciaConexaoLocal._();

  static final PreferenciaConexaoLocal instance = PreferenciaConexaoLocal._();
  static const String _chave = 'modo_conexao_local_v1';

  ModoConexaoLocal _modo = ModoConexaoLocal.automatico;

  /// Lido de forma sincrona pelo ApiService a cada resolucao de conexao.
  ModoConexaoLocal get modo => _modo;

  @visibleForTesting
  set modoParaTeste(ModoConexaoLocal modo) => _modo = modo;

  Future<void> carregar() async {
    try {
      final prefs = await SharedPreferences.getInstance();
      _modo = ModoConexaoLocal.daChave(prefs.getString(_chave));
    } catch (_) {
      _modo = ModoConexaoLocal.automatico;
    }
    notifyListeners();
  }

  Future<void> definir(ModoConexaoLocal modo) async {
    _modo = modo;
    notifyListeners();
    try {
      final prefs = await SharedPreferences.getInstance();
      await prefs.setString(_chave, modo.chave);
    } catch (_) {
      // Melhor esforco: em memoria ja vale ate o app fechar.
    }
  }
}
