import 'package:estufa_app/features/notificacoes/services/push_notification_service.dart';
import 'package:estufa_app/models/estufa_entity.dart';
import 'package:flutter_test/flutter_test.dart';

/// A limpeza de inscricoes push precisa levar a chave JUNTO do aparelho dono.
///
/// Ate 18/12/2026 o pedido de `/push/dispositivos/sincronizar` levava a chave
/// de uma estufa mas nenhum `idHardware` no corpo. A nuvem confere a chave
/// contra o aparelho citado no pedido; sem aparelho, respondia 401 a todos, e
/// o log do Render mostrava dias seguidos de recusa enquanto inscricoes de
/// agosto continuavam no banco.
void main() {
  EstufaEntity estufa({String? id, String? chave}) => EstufaEntity()
    ..chave = 'k-${id ?? 'x'}'
    ..nome = 'Estufa'
    ..ip = '192.168.0.10'
    ..idHardware = id
    ..tokenAcesso = chave
    ..criadaEm = DateTime(2026, 12, 18);

  test('a chave vai com o idHardware da mesma estufa', () {
    final pedido = PushNotificationService.pedidoDeSincronizacao('fcm', [
      estufa(id: 'ESP32_AAAAAAAAAAAA'),
      estufa(id: 'ESP32_BBBBBBBBBBBB', chave: 'chave-b'),
    ]);

    expect(pedido.chave, 'chave-b');
    expect(pedido.corpo['idHardware'], 'ESP32_BBBBBBBBBBBB');
    expect(pedido.corpo['idHardwares'], [
      'ESP32_AAAAAAAAAAAA',
      'ESP32_BBBBBBBBBBBB',
    ]);
  });

  test('chave de estufa sem id nao e usada: nao ha com o que conferir', () {
    final pedido = PushNotificationService.pedidoDeSincronizacao('fcm', [
      estufa(chave: 'chave-solta'),
      estufa(id: 'ESP32_CCCCCCCCCCCC', chave: 'chave-c'),
    ]);

    expect(pedido.chave, 'chave-c');
    expect(pedido.corpo['idHardware'], 'ESP32_CCCCCCCCCCCC');
  });

  test('sem nenhuma estufa a lista vazia ainda vai', () {
    final pedido = PushNotificationService.pedidoDeSincronizacao('fcm', []);

    expect(pedido.chave, isNull);
    expect(pedido.corpo.containsKey('idHardware'), isFalse);
    expect(pedido.corpo['idHardwares'], isEmpty);
  });
}
