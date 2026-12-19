import 'package:estufa_app/features/notificacoes/models/preferencias_notificacao.dart';
import 'package:flutter_test/flutter_test.dart';

/// Chave geral dos avisos (reuniao, igreja): cala tudo de uma vez sem desfazer
/// as escolhas de cada aviso.
void main() {
  final escolhas = PreferenciasNotificacao.padrao().comEvento(
    EventoNotificacao.alarmeProcesso,
    const OpcaoEvento(notificar: false, tocarVibrar: false),
  );

  test('normal: vale o que o produtor escolheu', () {
    expect(escolhas.comModo(ModoAvisos.normal), same(escolhas));
  });

  test('silencioso: tudo chega, nada toca, e o que estava desligado segue', () {
    final efetivas = escolhas.comModo(ModoAvisos.silencioso);
    final incendio = efetivas.opcao(EventoNotificacao.incendio);
    expect(incendio.notificar, isTrue);
    expect(incendio.tocarVibrar, isFalse);
    expect(efetivas.opcao(EventoNotificacao.alarmeProcesso).notificar, isFalse);
  });

  test('desligado: nada chega, nem incendio', () {
    final efetivas = escolhas.comModo(ModoAvisos.desligado);
    for (final evento in EventoNotificacao.values) {
      expect(efetivas.opcao(evento).notificar, isFalse, reason: evento.chave);
    }
  });

  test('chave desconhecida volta para normal', () {
    expect(ModoAvisos.daChave('x'), ModoAvisos.normal);
    expect(ModoAvisos.daChave(null), ModoAvisos.normal);
    expect(ModoAvisos.daChave('silencioso'), ModoAvisos.silencioso);
  });
}
