import 'package:estufa_app/features/monitoramento/margem_ajuste.dart';
import 'package:flutter_test/flutter_test.dart';

// A mesma fronteira do aparelho (06/12/2026): acima, mais de 8; abaixo, 5 ou
// mais. A umidade segue mais de 8 dos dois lados.
void main() {
  test('temperatura: 8 acima e normal, 9 nao', () {
    expect(temperaturaForaDaFaixa(8), isFalse);
    expect(temperaturaForaDaFaixa(9), isTrue);
  });

  test('temperatura: 4 abaixo e normal, 5 abaixo ja e desvio', () {
    expect(temperaturaForaDaFaixa(-4), isFalse);
    expect(temperaturaForaDaFaixa(-5), isTrue);
  });

  test('a folga da acomodacao soma dos dois lados', () {
    expect(temperaturaForaDaFaixa(-7, folga: 3), isFalse);
    expect(temperaturaForaDaFaixa(-8, folga: 3), isTrue);
    expect(temperaturaForaDaFaixa(11, folga: 3), isFalse);
    expect(temperaturaForaDaFaixa(12, folga: 3), isTrue);
  });

  test('umidade: mais de 8 dos dois lados', () {
    expect(umidadeForaDaFaixa(-8), isFalse);
    expect(umidadeForaDaFaixa(-9), isTrue);
    expect(umidadeForaDaFaixa(8), isFalse);
    expect(umidadeForaDaFaixa(9), isTrue);
  });
}
