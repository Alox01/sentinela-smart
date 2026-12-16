import 'package:estufa_app/features/monitoramento/widgets/leitura_aparelho_card.dart';
import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';

Widget _card({
  EstadoVentoinha? ventoinha,
  VoidCallback? onTocar,
  VoidCallback? onAlternar,
}) {
  return MaterialApp(
    home: Scaffold(
      body: SingleChildScrollView(
        child: LeituraAparelhoCard(
          temperatura: 90,
          umidade: 60,
          temperaturaAjuste: 90,
          umidadeAjuste: 60,
          sireneLigada: false,
          onSilenciarAlarme: () {},
          ventoinha: ventoinha,
          onTocarVentoinha: onTocar,
          onAlternarVentoinha: onAlternar,
        ),
      ),
    ),
  );
}

// Tela de celular: e onde o card vive. Na largura padrao do teste (800 px) o
// quadro de leitura usa a altura de tela larga, e a fonte de teste nao cabe.
void _telaDeCelular(WidgetTester tester) {
  tester.view.physicalSize = const Size(400, 900);
  tester.view.devicePixelRatio = 1;
  addTearDown(tester.view.reset);
}

void main() {
  testWidgets('firmware sem trava nao mostra a coluna da ventoinha', (
    tester,
  ) async {
    _telaDeCelular(tester);
    await tester.pumpWidget(_card());
    expect(find.text('VENTOINHA'), findsNothing);
  });

  testWidgets('mostra ligada, desligada, travada e espera da chama', (
    tester,
  ) async {
    _telaDeCelular(tester);
    await tester.pumpWidget(
      _card(ventoinha: const EstadoVentoinha(ligada: true, travada: false)),
    );
    expect(find.text('VENTOINHA'), findsOneWidget);
    expect(find.text('Ligada'), findsOneWidget);

    await tester.pumpWidget(
      _card(ventoinha: const EstadoVentoinha(ligada: false, travada: false)),
    );
    expect(find.text('Desligada'), findsOneWidget);

    await tester.pumpWidget(
      _card(
        ventoinha: const EstadoVentoinha(
          ligada: false,
          travada: true,
          segundosAteDestravar: 200,
        ),
      ),
    );
    expect(find.text('Travada · 4 min'), findsOneWidget);

    await tester.pumpWidget(
      _card(
        ventoinha: const EstadoVentoinha(
          ligada: false,
          travada: false,
          segundosEsperaChama: 50,
        ),
      ),
    );
    expect(find.text('Espera · 1 min'), findsOneWidget);
  });

  testWidgets('a ventoinha fica embaixo do alarme, na mesma coluna', (
    tester,
  ) async {
    _telaDeCelular(tester);
    await tester.pumpWidget(
      _card(ventoinha: const EstadoVentoinha(ligada: true, travada: false)),
    );
    final alarme = tester.getCenter(find.text('ALARME'));
    final ventoinha = tester.getCenter(find.text('VENTOINHA'));
    expect(ventoinha.dy, greaterThan(alarme.dy));
    expect(ventoinha.dx, moreOrLessEquals(alarme.dx, epsilon: 1));
  });

  testWidgets('divisorias verticais terminam antes da ventoinha', (
    tester,
  ) async {
    _telaDeCelular(tester);
    await tester.pumpWidget(
      _card(ventoinha: const EstadoVentoinha(ligada: true, travada: false)),
    );

    final topoVentoinha = tester.getTopLeft(find.text('VENTOINHA')).dy;
    expect(find.byType(VerticalDivider), findsNWidgets(2));
    for (final divisor in find.byType(VerticalDivider).evaluate()) {
      final parteBaixa = tester.getBottomLeft(find.byWidget(divisor.widget)).dy;
      expect(parteBaixa, lessThan(topoVentoinha));
    }
  });

  testWidgets('cabe numa tela estreita sem estourar', (tester) async {
    tester.view.physicalSize = const Size(340, 900);
    tester.view.devicePixelRatio = 1;
    addTearDown(tester.view.reset);
    await tester.pumpWidget(
      _card(
        ventoinha: const EstadoVentoinha(
          ligada: false,
          travada: true,
          segundosAteDestravar: 280,
        ),
      ),
    );
    expect(tester.takeException(), isNull);
  });

  testWidgets('tocar no icone chama a acao', (tester) async {
    _telaDeCelular(tester);
    var tocou = 0;
    await tester.pumpWidget(
      _card(
        ventoinha: const EstadoVentoinha(ligada: false, travada: false),
        onTocar: () => tocou++,
      ),
    );
    await tester.tap(find.byTooltip('Travar ventoinha'));
    expect(tocou, 1);
  });

  testWidgets('segurar por 3 segundos alterna a ventoinha sem pausar', (
    tester,
  ) async {
    _telaDeCelular(tester);
    var tocou = 0;
    var alternou = 0;
    await tester.pumpWidget(
      _card(
        ventoinha: const EstadoVentoinha(ligada: true, travada: false),
        onTocar: () => tocou++,
        onAlternar: () => alternou++,
      ),
    );
    final gesto = await tester.startGesture(
      tester.getCenter(find.byTooltip('Travar ventoinha')),
    );
    await tester.pump(const Duration(seconds: 3));
    await gesto.up();
    await tester.pump();
    expect(alternou, 1);
    expect(tocou, 0);
  });
}
