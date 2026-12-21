import 'package:estufa_app/features/ventoinha/models/config_ventoinha.dart';
import 'package:estufa_app/features/ventoinha/screens/config_ventoinha_screen.dart';
import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  group('ConfigVentoinha', () {
    test('le o que o aparelho relata e recusa formato estranho', () {
      final lida = ConfigVentoinha.daConfig({
        'ligaAbaixo': 1,
        'desligaAcima': 0.5,
        'recuperacao': false,
      });
      expect(
        lida,
        const ConfigVentoinha(
          ligaAbaixo: 1,
          desligaAcima: 0.5,
          recuperacao: false,
        ),
      );
      expect(ConfigVentoinha.daConfig(null), isNull);
      expect(ConfigVentoinha.daConfig({'ligaAbaixo': 1}), isNull);
      expect(ConfigVentoinha.daConfig('x'), isNull);
    });

    test('comando leva as tres opcoes com um carimbo so', () {
      final comando = ConfigVentoinha.fabrica.comoComando(1234);
      expect(comando, {
        'ventoinhaConfig': {
          'ligaAbaixo': 0.5,
          'desligaAcima': 0.5,
          'recuperacao': true,
        },
        'ventoinhaConfigTimestamp': 1234,
      });
    });

    test('graus com virgula', () {
      expect(formatarGraus(0.5), '0,5');
      expect(formatarGraus(2), '2');
      expect(formatarGraus(109.5), '109,5');
    });
  });

  group('ConfigVentoinhaScreen', () {
    Future<List<ConfigVentoinha?>> montar(
      WidgetTester tester, {
      ConfigVentoinha atual = ConfigVentoinha.fabrica,
      bool resposta = true,
    }) async {
      final enviados = <ConfigVentoinha?>[];
      await tester.pumpWidget(
        MaterialApp(
          home: ConfigVentoinhaScreen(
            descricao: 'Vale para as 2 estufas cadastradas neste celular.',
            atual: atual,
            padrao: ConfigVentoinha.fabrica,
            aoSalvar: (nova) async {
              enviados.add(nova);
              return resposta;
            },
          ),
        ),
      );
      return enviados;
    }

    String texto(WidgetTester tester, String chave) =>
        tester.widget<Text>(find.byKey(Key(chave))).data!;

    testWidgets('mostra o exemplo com o ajuste e o aviso de folga pequena', (
      tester,
    ) async {
      await montar(tester);
      expect(
        texto(tester, 'exemplo-ventoinha'),
        'Exemplo: com o ajuste em 110 °F, liga em 109,5 °F e desliga em 110,5 °F.',
      );
      // 0,5 + 0,5 = 1,0: confortavel, sem aviso.
      expect(find.byKey(const Key('aviso-folga')), findsNothing);

      await tester.tap(find.byKey(const Key('menos-desliga')));
      await tester.pump();
      expect(texto(tester, 'valor-desliga'), '0 °F');
      expect(find.byKey(const Key('aviso-folga')), findsOneWidget);
      // Ligar nao desce de 0,5.
      final menosLiga = tester.widget<IconButton>(
        find.byKey(const Key('menos-liga')),
      );
      expect(menosLiga.onPressed, isNull);
    });

    testWidgets('salvar manda a escolha e padrao volta ao de fabrica', (
      tester,
    ) async {
      final enviados = await montar(
        tester,
        atual: const ConfigVentoinha(
          ligaAbaixo: 2,
          desligaAcima: 0,
          recuperacao: false,
        ),
      );
      // Sem mudanca, salvar fica apagado.
      expect(
        tester
            .widget<FilledButton>(find.byKey(const Key('botao-salvar')))
            .onPressed,
        isNull,
      );

      await tester.tap(find.byKey(const Key('mais-liga')));
      await tester.pump();
      await tester.tap(find.byKey(const Key('chave-recuperacao')));
      await tester.pump();
      await tester.tap(find.byKey(const Key('botao-salvar')));
      await tester.pumpAndSettle();
      expect(enviados, [
        const ConfigVentoinha(
          ligaAbaixo: 2.5,
          desligaAcima: 0,
          recuperacao: true,
        ),
      ]);
    });

    testWidgets('padrao manda null: cada aparelho volta ao dele', (
      tester,
    ) async {
      final enviados = await montar(
        tester,
        atual: const ConfigVentoinha(
          ligaAbaixo: 3,
          desligaAcima: 2,
          recuperacao: false,
        ),
      );
      await tester.tap(find.byKey(const Key('botao-padrao')));
      await tester.pump();
      expect(texto(tester, 'valor-liga'), '0,5 °F');
      expect(texto(tester, 'valor-desliga'), '0,5 °F');
      await tester.tap(find.byKey(const Key('botao-salvar')));
      await tester.pumpAndSettle();
      expect(enviados, [null]);
    });
  });
}
