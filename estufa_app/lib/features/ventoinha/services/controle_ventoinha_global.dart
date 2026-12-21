import '../../../services/api_service.dart';
import '../../../services/isar_service.dart';
import '../models/config_ventoinha.dart';

/// O que se sabe de uma estufa antes de mandar a configuração da ventoinha.
class EstadoVentoinhaEstufa {
  final String nome;

  /// O que o aparelho relata agora. `null` quando ele não respondeu ou não
  /// tem a opção (ver [respondeu]).
  final ConfigVentoinha? atual;

  /// Padrão de fábrica da versão do firmware dele (a Pessoal desliga no
  /// ajuste, as outras 0,5 acima).
  final ConfigVentoinha? padrao;

  final bool respondeu;

  const EstadoVentoinhaEstufa({
    required this.nome,
    required this.atual,
    required this.padrao,
    required this.respondeu,
  });

  /// Respondeu, mas sem o campo: firmware anterior à opção.
  bool get semOpcao => respondeu && atual == null;
}

/// Quantas estufas receberam, e por que as outras não.
class ResultadoVentoinhaGlobal {
  final int total;
  final int enviadas;
  final int semOpcao;
  final int falharam;

  const ResultadoVentoinhaGlobal({
    required this.total,
    required this.enviadas,
    required this.semOpcao,
    required this.falharam,
  });

  String get mensagem {
    if (total == 0) return 'Nenhuma estufa cadastrada neste celular.';
    final partes = <String>[
      'Ventoinha: enviado para $enviadas de $total '
          '${total == 1 ? 'estufa' : 'estufas'}.',
    ];
    if (semOpcao > 0) {
      partes.add(
        '$semOpcao com firmware antigo, sem essa opção: grave o firmware '
        'novo nelas.',
      );
    }
    if (falharam > 0) {
      partes.add('$falharam sem resposta agora: tente de novo depois.');
    }
    return partes.join(' ');
  }
}

/// A configuração da ventoinha vale para TODAS as estufas deste celular, como
/// o buzzer em `ControleBuzzerGlobal`: o produtor regula o jeito dele de curar
/// uma vez, e não estufa por estufa.
///
/// Mora em cada aparelho (gravada na memória dele), então quem tiver acesso
/// compartilhado a uma dessas estufas vê a mesma configuração. Estufa de outra
/// pessoa, que não está cadastrada aqui, nunca é tocada.
class ControleVentoinhaGlobal {
  ControleVentoinhaGlobal({
    Future<List<({String nome, ApiService api})>> Function()? listarEstufas,
  }) : _listarEstufas = listarEstufas ?? _estufasDoCelular;

  final Future<List<({String nome, ApiService api})>> Function() _listarEstufas;

  static Future<List<({String nome, ApiService api})>>
  _estufasDoCelular() async {
    final estufas = await IsarService.instance.listarEstufas();
    return [
      for (final e in estufas)
        (
          nome: e.nome,
          api: ApiService(e.ip, token: e.tokenAcesso, idHardware: e.idHardware),
        ),
    ];
  }

  List<({String nome, ApiService api})> _estufas = const [];

  /// Pergunta a cada estufa o que está valendo. Em paralelo: com o aparelho
  /// fora do ar a pergunta demora, e uma não deve segurar as outras.
  Future<List<EstadoVentoinhaEstufa>> consultar() async {
    _estufas = await _listarEstufas();
    return Future.wait([
      for (final e in _estufas)
        e.api.buscarStatus().then((dados) {
          final config = dados?['config'];
          return EstadoVentoinhaEstufa(
            nome: e.nome,
            atual: config is Map
                ? ConfigVentoinha.daConfig(config['ventoinhaConfig'])
                : null,
            padrao: config is Map
                ? ConfigVentoinha.daConfig(config['ventoinhaConfigPadrao'])
                : null,
            respondeu: dados != null,
          );
        }),
    ]);
  }

  /// Manda [escolha] para todas as estufas que têm a opção. `null` = cada uma
  /// volta ao padrão de fábrica da versão dela. Precisa de [consultar] antes:
  /// é dali que sai quem tem a opção e o padrão de cada uma.
  Future<ResultadoVentoinhaGlobal> aplicar(
    ConfigVentoinha? escolha,
    List<EstadoVentoinhaEstufa> estados,
  ) async {
    final agora = DateTime.now().millisecondsSinceEpoch;
    var enviadas = 0, semOpcao = 0, falharam = 0;
    for (var i = 0; i < _estufas.length && i < estados.length; i++) {
      final estado = estados[i];
      if (estado.semOpcao) {
        semOpcao++;
        continue;
      }
      // Sem resposta não dá para saber o padrão dela, nem se ela tem a opção.
      if (!estado.respondeu) {
        falharam++;
        continue;
      }
      final valor = escolha ?? estado.padrao ?? ConfigVentoinha.fabrica;
      final ok = await _estufas[i].api.enviarSincronizacao(
        valor.comoComando(agora),
        enfileirarSeOffline: false,
      );
      if (ok) {
        enviadas++;
      } else {
        falharam++;
      }
    }
    return ResultadoVentoinhaGlobal(
      total: estados.length,
      enviadas: enviadas,
      semOpcao: semOpcao,
      falharam: falharam,
    );
  }
}
