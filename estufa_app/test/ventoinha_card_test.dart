import 'package:estufa_app/features/monitoramento/widgets/leitura_aparelho_card.dart';
import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';

Widget _card({
  EstadoVentoinha? ventoinha,
  VoidCallback? onTocar,
  VoidCallback? onAlternar,
  bool sireneLigada = false,
  bool alarmePausado = false,
  bool alarmeAtivo = true,
  int segundosAlarme = 0,
}) {
  return MaterialApp(
    home: Scaffold(
      body: SingleChildScrollView(
        child: LeituraAparelhoCard(
          temperatura: 90,
          umidade: 60,
          temperaturaAjuste: 90,
          umidadeAjuste: 60,
          sireneLigada: sireneLigada,
          alarmePausado: alarmePausado,
          alarmeAtivo: alarmeAtivo,
          segundosAteReativarAlarme: segundosAlarme,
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
    expect(find.text('Armada'), findsOneWidget);

    await tester.pumpWidget(
      _card(
        ventoinha: const EstadoVentoinha(
          ligada: false,
          ativa: false,
          travada: false,
        ),
      ),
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

  testWidgets('mostra recuperacao ligada e a pausa de dois minutos', (
    tester,
  ) async {
    _telaDeCelular(tester);
    await tester.pumpWidget(
      _card(
        ventoinha: const EstadoVentoinha(
          ligada: true,
          travada: false,
          emRecuperacao: true,
          segundosAteAlternarRecuperacao: 241,
        ),
      ),
    );
    expect(find.text('Recuperação · 5 min'), findsOneWidget);

    await tester.pumpWidget(
      _card(
        ventoinha: const EstadoVentoinha(
          ligada: false,
          travada: false,
          emRecuperacao: true,
          pausaRecuperacao: true,
          segundosAteAlternarRecuperacao: 119,
        ),
      ),
    );
    expect(find.text('Pausa recuperação · 2 min'), findsOneWidget);
  });

  testWidgets('legenda do alarme distingue ligado armado travado e desligado', (
    tester,
  ) async {
    _telaDeCelular(tester);
    await tester.pumpWidget(_card(sireneLigada: true));
    expect(find.text('Ligado'), findsOneWidget);

    await tester.pumpWidget(_card());
    expect(find.text('Armado'), findsOneWidget);

    await tester.pumpWidget(_card(alarmePausado: true, segundosAlarme: 541));
    expect(find.text('Travado · 10 min'), findsOneWidget);

    await tester.pumpWidget(_card(alarmeAtivo: false));
    expect(find.text('Desligado'), findsOneWidget);
  });

  testWidgets('alarme e ventoinha ficam abaixo dos leds, lado a lado', (
    tester,
  ) async {
    _telaDeCelular(tester);
    await tester.pumpWidget(
      _card(ventoinha: const EstadoVentoinha(ligada: true, travada: false)),
    );
    final alarme = tester.getCenter(find.text('ALARME'));
    final ventoinha = tester.getCenter(find.text('VENTOINHA'));
    final temperatura = tester.getCenter(find.text('TEMPERATURA'));
    final umidade = tester.getCenter(find.text('UMIDADE'));
    expect(alarme.dy, greaterThan(temperatura.dy));
    expect(ventoinha.dy, greaterThan(umidade.dy));
    expect(ventoinha.dy, moreOrLessEquals(alarme.dy, epsilon: 1));
    expect(alarme.dx, lessThan(ventoinha.dx));
    expect(find.textContaining('1 toque: travar ou destravar'), findsOneWidget);
    expect(
      find.textContaining('Segure 3 s: ligar ou desligar'),
      findsOneWidget,
    );
  });

  testWidgets('cada faixa tem apenas a sua divisoria central', (tester) async {
    _telaDeCelular(tester);
    await tester.pumpWidget(
      _card(ventoinha: const EstadoVentoinha(ligada: true, travada: false)),
    );

    expect(find.byType(VerticalDivider), findsNWidgets(2));
    expect(find.byType(Divider), findsNWidgets(2));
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

  testWidgets('arrastar sobre o botao para rolar nao envia comando', (
    tester,
  ) async {
    _telaDeCelular(tester);
    var tocou = 0;
    var alternou = 0;
    await tester.pumpWidget(
      _card(
        ventoinha: const EstadoVentoinha(ligada: false, travada: false),
        onTocar: () => tocou++,
        onAlternar: () => alternou++,
      ),
    );

    await tester.drag(
      find.byTooltip('Travar ventoinha'),
      const Offset(0, -100),
    );
    await tester.pump(const Duration(seconds: 3));
    expect(tocou, 0);
    expect(alternou, 0);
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
