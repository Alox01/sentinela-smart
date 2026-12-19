import 'package:estufa_app/widgets/painel_controle.dart';
import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';

/// O botao de segurar (+/-) repete o ajuste a cada 200 ms. O perigo e ele
/// continuar repetindo sem ninguem segurar: o ajuste andaria sozinho.
void main() {
  Widget app(Widget botao) => MaterialApp(
    home: Scaffold(body: Center(child: botao)),
  );

  testWidgets('para de repetir quando a tela fecha com o dedo apertado', (
    tester,
  ) async {
    var acoes = 0;
    await tester.pumpWidget(
      app(BotaoContinuo(icon: Icons.add, onAction: () => acoes++)),
    );
    final gesto = await tester.startGesture(
      tester.getCenter(find.byType(BotaoContinuo)),
    );
    await tester.pump(const Duration(milliseconds: 450));
    expect(acoes, 3); // o toque e duas repeticoes

    // A tela some (outra rota, alarme) com o dedo ainda em cima.
    await tester.pumpWidget(app(const SizedBox()));
    await tester.pump(const Duration(seconds: 2));
    expect(acoes, 3);
    await gesto.up();
  });

  testWidgets('desabilitado com o dedo em cima: para na hora', (tester) async {
    var acoes = 0;
    var habilitado = true;
    late StateSetter mudar;
    await tester.pumpWidget(
      app(
        StatefulBuilder(
          builder: (context, setState) {
            mudar = setState;
            return BotaoContinuo(
              icon: Icons.add,
              habilitado: habilitado,
              onAction: () => acoes++,
            );
          },
        ),
      ),
    );
    final gesto = await tester.startGesture(
      tester.getCenter(find.byType(BotaoContinuo)),
    );
    await tester.pump(const Duration(milliseconds: 250));

    mudar(() => habilitado = false); // chegou ao limite do ajuste
    await tester.pump(); // redesenha ja desabilitado, sem passar tempo
    final antes = acoes;
    await tester.pump(const Duration(seconds: 1));
    expect(acoes, antes);
    await gesto.up();
  });
}
