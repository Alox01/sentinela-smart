/// Quando a ventoinha liga e desliga, e se a recuperação após resfriamento
/// forte está ligada. Mora no aparelho (gravado na memória dele); o app só lê
/// o que ele relata e manda a escolha do produtor.
///
/// As regras são as mesmas do firmware (`logica_controle.h`) e do servidor
/// (`sync.js`): passos de 0,5 °F, ligar de 0,5 a 5 abaixo do ajuste, desligar
/// de 0 a 5 acima. O sensor lê de 0,45 em 0,45 °F, então passo menor seria
/// precisão de enfeite.
class ConfigVentoinha {
  static const double passo = 0.5;
  static const double ligaMinimo = 0.5;
  static const double maximo = 5.0;

  /// Abaixo disto de folga entre ligar e desligar, o relé bate mais e gasta.
  static const double folgaConfortavel = 1.0;

  final double ligaAbaixo;
  final double desligaAcima;
  final bool recuperacao;

  const ConfigVentoinha({
    required this.ligaAbaixo,
    required this.desligaAcima,
    required this.recuperacao,
  });

  /// Padrão de fábrica das versões atuais, para quando o aparelho não manda o
  /// dele.
  static const fabrica = ConfigVentoinha(
    ligaAbaixo: 0.5,
    desligaAcima: 0.5,
    recuperacao: true,
  );

  /// `null` quando o aparelho não relata (firmware anterior à opção).
  static ConfigVentoinha? daConfig(Object? valor) {
    if (valor is! Map) return null;
    final liga = valor['ligaAbaixo'];
    final desliga = valor['desligaAcima'];
    final recuperacao = valor['recuperacao'];
    if (liga is! num || desliga is! num || recuperacao is! bool) return null;
    return ConfigVentoinha(
      ligaAbaixo: liga.toDouble(),
      desligaAcima: desliga.toDouble(),
      recuperacao: recuperacao,
    );
  }

  double get folga => ligaAbaixo + desligaAcima;

  ConfigVentoinha copiar({
    double? ligaAbaixo,
    double? desligaAcima,
    bool? recuperacao,
  }) {
    return ConfigVentoinha(
      ligaAbaixo: ligaAbaixo ?? this.ligaAbaixo,
      desligaAcima: desligaAcima ?? this.desligaAcima,
      recuperacao: recuperacao ?? this.recuperacao,
    );
  }

  /// O comando que o aparelho e a nuvem entendem: as três opções juntas, com
  /// um carimbo só, para o "mais novo vence" decidir o conjunto.
  Map<String, dynamic> comoComando(int timestampMs) => {
    'ventoinhaConfig': {
      'ligaAbaixo': ligaAbaixo,
      'desligaAcima': desligaAcima,
      'recuperacao': recuperacao,
    },
    'ventoinhaConfigTimestamp': timestampMs,
  };

  @override
  bool operator ==(Object other) =>
      other is ConfigVentoinha &&
      other.ligaAbaixo == ligaAbaixo &&
      other.desligaAcima == desligaAcima &&
      other.recuperacao == recuperacao;

  @override
  int get hashCode => Object.hash(ligaAbaixo, desligaAcima, recuperacao);
}

/// "0,5" em vez de "0.5": é como o produtor escreve.
String formatarGraus(double valor) {
  final texto = valor == valor.roundToDouble()
      ? valor.toStringAsFixed(0)
      : valor.toStringAsFixed(1);
  return texto.replaceAll('.', ',');
}
