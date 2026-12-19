import 'package:estufa_app/features/hub/services/modo_conexao_local.dart';
import 'package:estufa_app/features/notificacoes/models/preferencias_notificacao.dart';
import 'package:estufa_app/features/notificacoes/services/preferencias_notificacao_service.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shared_preferences/shared_preferences.dart';

/// O que o produtor escolhe nas Configuracoes tem de sobreviver a fechar o app.
/// O alarme com o app fechado roda num isolate separado e so enxerga o disco:
/// se a chave geral nao for gravada, o "Silencioso" nao vale para ele.
void main() {
  TestWidgetsFlutterBinding.ensureInitialized();

  group('chave geral dos avisos', () {
    final servico = PreferenciasNotificacaoService.instance;

    setUp(() async {
      SharedPreferences.setMockInitialValues({});
      await servico.definirModo(ModoAvisos.normal);
    });

    test('silencioso e gravado e relido do disco', () async {
      await servico.definirModo(ModoAvisos.silencioso);
      final prefs = await SharedPreferences.getInstance();
      expect(prefs.getString('modo_avisos_v1'), 'silencioso');

      await servico.recarregar();
      expect(servico.modo, ModoAvisos.silencioso);
    });

    test(
      'efetivas segue a chave; as escolhas por aviso ficam intactas',
      () async {
        await servico.definirModo(ModoAvisos.desligado);
        expect(
          servico.efetivas.opcao(EventoNotificacao.incendio).notificar,
          isFalse,
        );
        expect(
          servico.preferencias.opcao(EventoNotificacao.incendio).notificar,
          isTrue,
        );
      },
    );
  });

  group('conexao local', () {
    test('a escolha e gravada e relida', () async {
      SharedPreferences.setMockInitialValues({});
      final pref = PreferenciaConexaoLocal.instance;
      await pref.definir(ModoConexaoLocal.semHub);
      pref.modoParaTeste = ModoConexaoLocal.automatico;

      await pref.carregar();
      expect(pref.modo, ModoConexaoLocal.semHub);
    });

    test('valor estranho no disco volta para automatico', () async {
      SharedPreferences.setMockInitialValues({'modo_conexao_local_v1': 'x'});
      await PreferenciaConexaoLocal.instance.carregar();
      expect(
        PreferenciaConexaoLocal.instance.modo,
        ModoConexaoLocal.automatico,
      );
    });
  });
}
