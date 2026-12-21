import 'package:estufa_app/features/ventoinha/models/config_ventoinha.dart';
import 'package:estufa_app/features/ventoinha/services/controle_ventoinha_global.dart';
import 'package:estufa_app/services/api_service.dart';
import 'package:flutter_test/flutter_test.dart';

/// Estufa de mentira: responde [status] e guarda o que recebeu.
class _ApiFalsa extends ApiService {
  _ApiFalsa(this.status, {this.aceita = true}) : super('10.0.0.1');

  final Map<String, dynamic>? status;
  final bool aceita;
  final recebidos = <Map<String, dynamic>>[];

  @override
  Future<Map<String, dynamic>?> buscarStatus() async => status;

  @override
  Future<bool> enviarSincronizacao(
    Map<String, dynamic> dadosParaAtualizar, {
    bool enfileirarSeOffline = true,
  }) async {
    recebidos.add(dadosParaAtualizar);
    return aceita;
  }
}

Map<String, dynamic> _relato(
  double liga,
  double desliga,
  double padraoDesliga,
) => {
  'status': <String, dynamic>{},
  'config': {
    'ventoinhaConfig': {
      'ligaAbaixo': liga,
      'desligaAcima': desliga,
      'recuperacao': true,
    },
    'ventoinhaConfigPadrao': {
      'ligaAbaixo': 0.5,
      'desligaAcima': padraoDesliga,
      'recuperacao': true,
    },
  },
};

void main() {
  late _ApiFalsa beta, pessoal, antiga, fora;
  late ControleVentoinhaGlobal controle;

  setUp(() {
    beta = _ApiFalsa(_relato(0.5, 0.5, 0.5));
    pessoal = _ApiFalsa(_relato(0.5, 0, 0));
    antiga = _ApiFalsa({'status': <String, dynamic>{}, 'config': {}});
    fora = _ApiFalsa(null);
    controle = ControleVentoinhaGlobal(
      listarEstufas: () async => [
        (nome: 'Beta', api: beta),
        (nome: 'Pessoal', api: pessoal),
        (nome: 'Antiga', api: antiga),
        (nome: 'Fora', api: fora),
      ],
    );
  });

  test(
    'consulta separa quem tem a opcao, quem e antigo e quem nao respondeu',
    () async {
      final estados = await controle.consultar();
      expect(estados.map((e) => e.atual != null), [true, true, false, false]);
      expect(estados.map((e) => e.semOpcao), [false, false, true, false]);
      expect(estados.map((e) => e.respondeu), [true, true, true, false]);
    },
  );

  test('escolha vai igual para todas que tem a opcao', () async {
    final estados = await controle.consultar();
    const escolha = ConfigVentoinha(
      ligaAbaixo: 2,
      desligaAcima: 1,
      recuperacao: false,
    );
    final r = await controle.aplicar(escolha, estados);
    expect(r.enviadas, 2);
    expect(r.semOpcao, 1);
    expect(r.falharam, 1);
    expect(beta.recebidos.single['ventoinhaConfig']['ligaAbaixo'], 2);
    expect(pessoal.recebidos.single['ventoinhaConfig']['desligaAcima'], 1);
    expect(antiga.recebidos, isEmpty);
    expect(fora.recebidos, isEmpty);
    expect(r.mensagem, contains('2 de 4'));
  });

  test('padrao usa o de fabrica de cada versao', () async {
    final estados = await controle.consultar();
    await controle.aplicar(null, estados);
    expect(beta.recebidos.single['ventoinhaConfig']['desligaAcima'], 0.5);
    // A Pessoal desliga no ajuste: o padrao dela e 0, nao 0,5.
    expect(pessoal.recebidos.single['ventoinhaConfig']['desligaAcima'], 0);
  });

  test('envio recusado conta como falha', () async {
    final recusa = _ApiFalsa(_relato(0.5, 0.5, 0.5), aceita: false);
    final so = ControleVentoinhaGlobal(
      listarEstufas: () async => [(nome: 'Recusa', api: recusa)],
    );
    final r = await so.aplicar(ConfigVentoinha.fabrica, await so.consultar());
    expect(r.enviadas, 0);
    expect(r.falharam, 1);
  });
}
