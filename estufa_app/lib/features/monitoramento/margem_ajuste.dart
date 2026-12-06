/// Quanto a leitura pode se afastar do ajuste antes de contar como desvio.
///
/// Espelha o `margemF` do firmware (**8**). Quem decide alarme e o aparelho; o
/// app nao emite um segundo parecer — ele so precisa desenhar a mesma fronteira.
///
/// Estava em **5**, fixo em dois lugares do grafico, e a diferenca aparecia na
/// tela: um desvio de 6 ou 7 pintava o ponto de vermelho e forcava a bolinha,
/// como se fosse problema, sendo que a sirene nunca tocou e nunca tocaria. O
/// grafico acusava o que o aparelho considerava normal.
///
/// Vale para a umidade dos dois lados e para a temperatura ACIMA do ajuste —
/// no LED, no grafico e nos eventos do relatorio (`detector_oscilacao.dart`).
/// A umidade usa a mesma fronteira, mas nunca toca alarme.
const double margemAjuste = 8;

/// Temperatura ABAIXO do ajuste: 5 OU MAIS, desde 06/12/2026 (decisao do
/// produtor). Espelha o `MARGEM_ABAIXO_F` do firmware. Acima, MAIS DE 8.
const double margemTemperaturaAbaixo = 5;

/// A temperatura esta fora da faixa? A unica conta do app para isso.
///
/// As duas fronteiras sao diferentes de proposito, como no aparelho: acima, 8
/// exato ainda e normal; abaixo, 5 exato ja e desvio. Com ajuste de 90, fora
/// a partir de 99 ou de 85. A [folga] da acomodacao soma dos dois lados.
bool temperaturaForaDaFaixa(double diferenca, {double folga = 0}) =>
    diferenca > margemAjuste + folga ||
    diferenca <= -(margemTemperaturaAbaixo + folga);

/// A umidade esta fora da faixa? Mais de 8 dos dois lados, sem alarme.
bool umidadeForaDaFaixa(double diferenca, {double folga = 0}) =>
    diferenca.abs() > margemAjuste + folga;
