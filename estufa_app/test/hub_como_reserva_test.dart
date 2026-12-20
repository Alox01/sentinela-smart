import 'dart:convert';

import 'package:estufa_app/features/hub/services/modo_conexao_local.dart';
import 'package:estufa_app/services/api_service.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:http/http.dart' as http;
import 'package:http/testing.dart';
import 'package:shared_preferences/shared_preferences.dart';

/// O Sentinela Hub como segundo caminho local, sem o produtor editar nada.
///
/// Pedido de campo (18/12/2026): com o hub desligado tudo tem de continuar
/// como antes, e com o roteador da varanda fora do ar o app tem de achar a
/// estufa pelo hub sozinho.
void main() {
  TestWidgetsFlutterBinding.ensureInitialized();
  setUp(() {
    SharedPreferences.setMockInitialValues({});
    PreferenciaConexaoLocal.instance.modoParaTeste =
        ModoConexaoLocal.automatico;
  });

  const id = 'ESP32_E04FB7215788';

  String statusDe(
    String idHardware, {
    bool viaHub = false,
    bool semSinal = false,
  }) => jsonEncode({
    'status': {
      'idHardware': idHardware,
      'temperaturaAtual': 106,
      if (viaHub) 'viaHub': true,
      if (viaHub) 'ipLocal': '192.168.1.12',
      if (viaHub) 'corStatus': semSinal ? 'gray' : 'green',
    },
  });

  bool ehHub(Uri url) =>
      url.host == 'sentinela-hub.local' || url.host == '192.168.4.1';

  // Endereco diferente por teste: a conexao boa e lembrada entre telas pelo
  // endereco, e um teste herdaria o hub escolhido pelo anterior.
  var n = 0;
  ApiService api(
    Future<http.Response> Function(http.Request) responder, {
    String? idHardware = id,
  }) => ApiService(
    '192.168.7.${++n}',
    cloudUrl: 'https://nuvem.exemplo',
    idHardware: idHardware,
    cliente: MockClient(responder),
  );

  test('estufa fora da rede: o hub assume como conexao local', () async {
    final a = api((r) async {
      if (ehHub(r.url)) return http.Response(statusDe(id, viaHub: true), 200);
      throw http.ClientException('fora do ar');
    });

    expect(await a.resolverConexao(), 'http://sentinela-hub.local');
    expect(a.modoConexao, 'LOCAL');
    expect(a.viaHub, isTrue);
  });

  test('estufa respondendo: o hub nem e sondado', () async {
    var sondasNoHub = 0;
    final a = api((r) async {
      if (ehHub(r.url)) {
        sondasNoHub++;
        return http.Response(statusDe(id, viaHub: true), 200);
      }
      return http.Response(statusDe(id), 200);
    });

    expect(await a.resolverConexao(), startsWith('http://192.168.7.$n'));
    expect(a.viaHub, isFalse);
    expect(sondasNoHub, 0);
  });

  test('hub desligado e estufa fora: cai na nuvem como antes', () async {
    final a = api((r) async {
      if (r.url.host == 'nuvem.exemplo') {
        return http.Response(statusDe(id), 200);
      }
      throw http.ClientException('fora do ar');
    });

    expect(await a.resolverConexao(), 'https://nuvem.exemplo');
    expect(a.modoConexao, 'NUVEM');
  });

  test('hub que so conhece outra estufa nao e adotado', () async {
    final a = api((r) async {
      if (ehHub(r.url)) {
        return http.Response(statusDe('ESP32_AAAAAAAAAAAA', viaHub: true), 200);
      }
      throw http.ClientException('fora do ar');
    });

    expect(await a.resolverConexao(), 'https://nuvem.exemplo');
  });

  test('sem id conhecido o hub fica de fora', () async {
    final a = ApiService(
      '192.168.0.50',
      cloudUrl: 'https://nuvem.exemplo',
      cliente: MockClient((r) async {
        if (ehHub(r.url)) return http.Response(statusDe(id, viaHub: true), 200);
        throw http.ClientException('fora do ar');
      }),
    );

    expect(a.viaHub, isFalse);
    expect(
      await a.resolverConexao(),
      isNot(startsWith('http://sentinela-hub')),
    );
  });

  test('"Hub primeiro": com os dois respondendo, fica com o hub', () async {
    PreferenciaConexaoLocal.instance.modoParaTeste =
        ModoConexaoLocal.hubPrimeiro;
    final a = api((r) async {
      if (ehHub(r.url)) return http.Response(statusDe(id, viaHub: true), 200);
      return http.Response(statusDe(id), 200);
    });

    expect(await a.resolverConexao(), 'http://sentinela-hub.local');
    expect(a.viaHub, isTrue);
  });

  test('"Hub primeiro" com o hub desligado: vai direto, nao para', () async {
    PreferenciaConexaoLocal.instance.modoParaTeste =
        ModoConexaoLocal.hubPrimeiro;
    final a = api((r) async {
      if (ehHub(r.url)) throw http.ClientException('hub desligado');
      return http.Response(statusDe(id), 200);
    });

    expect(await a.resolverConexao(), startsWith('http://192.168.7.$n'));
    expect(a.viaHub, isFalse);
  });

  test('"Sem Hub": nunca procura o hub, mesmo com a estufa fora', () async {
    PreferenciaConexaoLocal.instance.modoParaTeste = ModoConexaoLocal.semHub;
    var sondasNoHub = 0;
    final a = api((r) async {
      if (ehHub(r.url)) {
        sondasNoHub++;
        return http.Response(statusDe(id, viaHub: true), 200);
      }
      if (r.url.host == 'nuvem.exemplo') {
        return http.Response(statusDe(id), 200);
      }
      throw http.ClientException('fora do ar');
    });

    expect(await a.resolverConexao(), 'https://nuvem.exemplo');
    expect(sondasNoHub, 0);
  });

  // A estufa calou (sem luz, por exemplo) e o Hub, na bateria, continua
  // servindo a ultima leitura com a cor cinza. Aceitar isso congelava a tela e
  // calava o "sem comunicacao" no celular e na nuvem.
  group('leitura velha do Hub', () {
    test('a sonda nao adota o Hub e cai na nuvem', () async {
      final a = api((r) async {
        if (ehHub(r.url)) {
          return http.Response(statusDe(id, viaHub: true, semSinal: true), 200);
        }
        if (r.url.host == 'nuvem.exemplo') {
          return http.Response(statusDe(id), 200);
        }
        throw http.ClientException('fora do ar');
      });

      expect(await a.resolverConexao(), 'https://nuvem.exemplo');
      expect(a.viaHub, isFalse);
    });

    test('a leitura em curso pelo Hub vira falha e solta o Hub', () async {
      var semSinal = false;
      final a = api((r) async {
        if (ehHub(r.url)) {
          return http.Response(
            statusDe(id, viaHub: true, semSinal: semSinal),
            200,
          );
        }
        throw http.ClientException('fora do ar');
      });

      // Enquanto a estufa fala, o Hub e a conexao. (A leitura completa passa
      // pelo banco do celular, que o teste nao tem; a resolucao basta.)
      expect(await a.resolverConexao(), 'http://sentinela-hub.local');
      expect(a.viaHub, isTrue);

      semSinal = true;
      expect(await a.buscarStatus(), isNull);
      expect(a.viaHub, isFalse);
    });

    test('a regra so vale para o Hub', () {
      expect(
        ApiService.leituraVelhaDoHub({'viaHub': true, 'corStatus': 'gray'}),
        isTrue,
      );
      expect(
        ApiService.leituraVelhaDoHub({'viaHub': true, 'corStatus': 'green'}),
        isFalse,
      );
      // A estufa direto tambem manda cor, e cinza ali nao quer dizer leitura
      // velha.
      expect(ApiService.leituraVelhaDoHub({'corStatus': 'gray'}), isFalse);
    });
  });
}
