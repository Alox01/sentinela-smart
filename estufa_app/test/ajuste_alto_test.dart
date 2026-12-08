import 'package:estufa_app/features/monitoramento/dialogs/ajuste_alto_dialog.dart';
import 'package:estufa_app/features/monitoramento/limites_ajuste.dart';
import 'package:estufa_app/widgets/painel_controle.dart';
import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';

/// Teto do ajuste nas duas versoes do app (decisao de 07/12/2026):
/// - padrao, 165 °F: `flutter test`;
/// - fogo alto, 200 °F, com confirmacao acima de 165:
///   `flutter test test/ajuste_alto_test.dart --dart-define=TETO_AJUSTE_F=200`.
/// O CI roda os dois. Cada grupo se pula na versao que nao e a dele.
void main() {
  const fogoAlto = ajusteTemperaturaMaximoF > ajusteRecomendadoMaximoF;

  Widget painel(double ajuste, List<double> pedidos) => MaterialApp(
    home: Scaffold(
      body: SingleChildScrollView(
        child: PainelControle(
          tempAjuste: ajuste,
          umidAjuste: 60,
          onMudarTemperatura: pedidos.add,
          onMudarUmidade: (_) {},
        ),
      ),
    ),
  );

  Future<void> tocarMais(WidgetTester tester) async {
    await tester.tap(find.byIcon(Icons.add).first);
    await tester.pumpAndSettle();
  }

  test('so a travessia de 165 para cima pede confirmacao', () {
    expect(passaDoRecomendado(165, 166), isTrue);
    expect(passaDoRecomendado(164, 165), isFalse);
    expect(passaDoRecomendado(166, 167), isFalse);
    expect(passaDoRecomendado(166, 165), isFalse);
  });

  testWidgets('o aviso conta onde o alarme de incendio passa a tocar', (
    tester,
  ) async {
    late BuildContext contexto;
    await tester.pumpWidget(
      MaterialApp(
        home: Builder(
          builder: (c) {
            contexto = c;
            return const SizedBox();
          },
        ),
      ),
    );
    confirmarAjusteAcimaDoRecomendado(contexto, alvo: 190);
    await tester.pumpAndSettle();
    expect(find.textContaining('toca acima de 195 °F'), findsOneWidget);
    expect(find.text('Subir para 190 °F'), findsOneWidget);
  });

  group('versao padrao (165 °F)', () {
    testWidgets('para em 165, sem aviso', (tester) async {
      final pedidos = <double>[];
      await tester.pumpWidget(painel(165, pedidos));
      await tocarMais(tester);
      expect(pedidos, isEmpty);
      expect(find.byType(AlertDialog), findsNothing);
    });
  }, skip: fogoAlto);

  group('versao fogo alto (200 °F)', () {
    testWidgets('de 165 para 166 pergunta; cancelar nao manda nada', (
      tester,
    ) async {
      final pedidos = <double>[];
      await tester.pumpWidget(painel(165, pedidos));
      await tocarMais(tester);
      expect(find.byType(AlertDialog), findsOneWidget);
      await tester.tap(find.text('Cancelar'));
      await tester.pumpAndSettle();
      expect(pedidos, isEmpty);
    });

    testWidgets('confirmar manda 166', (tester) async {
      final pedidos = <double>[];
      await tester.pumpWidget(painel(165, pedidos));
      await tocarMais(tester);
      await tester.tap(find.text('Subir para 166 °F'));
      await tester.pumpAndSettle();
      expect(pedidos, [166]);
    });

    testWidgets('ja acima de 165 sobe direto, ate 200', (tester) async {
      final pedidos = <double>[];
      await tester.pumpWidget(painel(180, pedidos));
      await tocarMais(tester);
      expect(find.byType(AlertDialog), findsNothing);
      expect(pedidos, [181]);

      pedidos.clear();
      await tester.pumpWidget(painel(200, pedidos));
      await tocarMais(tester);
      expect(pedidos, isEmpty);
    });

    testWidgets('abaixo de 165 nao pergunta', (tester) async {
      final pedidos = <double>[];
      await tester.pumpWidget(painel(150, pedidos));
      await tocarMais(tester);
      expect(find.byType(AlertDialog), findsNothing);
      expect(pedidos, [151]);
    });
  }, skip: !fogoAlto);
}
