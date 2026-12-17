import 'package:estufa_app/features/monitoramento/screens/tabelas_cura_screen.dart';
import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  testWidgets('lista as três referências e abre a visualização ampliável', (
    tester,
  ) async {
    tester.view.physicalSize = const Size(900, 2200);
    tester.view.devicePixelRatio = 1;
    addTearDown(tester.view.reset);

    await tester.pumpWidget(const MaterialApp(home: TabelasCuraScreen()));

    expect(find.text('Tabelas de cura'), findsOneWidget);
    expect(find.text('Folha solta e grampo'), findsNWidgets(2));
    expect(find.text('Ar forçado recirculador'), findsOneWidget);
    expect(find.textContaining('Não siga a tabela'), findsOneWidget);
    expect(find.byType(Image), findsNWidgets(3));

    await tester.tap(find.text('Ar forçado recirculador'));
    await tester.pumpAndSettle();

    expect(find.byType(InteractiveViewer), findsOneWidget);
    expect(find.textContaining('amplie com dois dedos'), findsOneWidget);
  });
}
