import 'package:estufa_app/widgets/aviso_topo.dart';
import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';

/// O aviso do topo substituiu o SnackBar branco do Material em todas as telas.
void main() {
  Future<BuildContext> montar(WidgetTester tester) async {
    late BuildContext contexto;
    await tester.pumpWidget(
      MaterialApp(
        home: Builder(
          builder: (context) {
            contexto = context;
            return const Scaffold(body: SizedBox.shrink());
          },
        ),
      ),
    );
    return contexto;
  }

  testWidgets('aparece no topo e some sozinho', (tester) async {
    final contexto = await montar(tester);

    mostrarAvisoTopo(contexto, 'Monitoramento local ativado.');
    await tester.pump();
    expect(find.text('Monitoramento local ativado.'), findsOneWidget);
    expect(find.byType(SnackBar), findsNothing);
    // No topo, e nao embaixo como o SnackBar.
    expect(
      tester.getTopLeft(find.text('Monitoramento local ativado.')).dy,
      lessThan(100),
    );

    await tester.pump(const Duration(seconds: 3));
    await tester.pump();
    expect(find.text('Monitoramento local ativado.'), findsNothing);
  });

  testWidgets('um aviso novo troca o anterior em vez de empilhar', (
    tester,
  ) async {
    final contexto = await montar(tester);

    mostrarAvisoTopo(contexto, 'Primeiro');
    await tester.pump();
    mostrarAvisoTopo(contexto, 'Segundo');
    await tester.pump();

    expect(find.text('Primeiro'), findsNothing);
    expect(find.text('Segundo'), findsOneWidget);

    // O prazo e o do segundo: o timer do primeiro nao pode apaga-lo antes.
    await tester.pump(const Duration(seconds: 2));
    expect(find.text('Segundo'), findsOneWidget);
    await tester.pump(const Duration(seconds: 2));
    await tester.pump();
    expect(find.text('Segundo'), findsNothing);
  });

  testWidgets('esconder tira o aviso que espera algo terminar', (tester) async {
    final contexto = await montar(tester);

    mostrarAvisoTopo(
      contexto,
      'Buscando as leituras da nuvem...',
      duracao: const Duration(minutes: 1),
    );
    await tester.pump();
    expect(find.text('Buscando as leituras da nuvem...'), findsOneWidget);

    esconderAvisoTopo();
    await tester.pump();
    expect(find.text('Buscando as leituras da nuvem...'), findsNothing);
  });
}
