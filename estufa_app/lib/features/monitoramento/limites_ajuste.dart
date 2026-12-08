/// Até onde o ajuste de temperatura pode ir, pedido pelo aplicativo.
///
/// O máximo corresponde ao limite operacional do firmware (`ALVO_MAXIMO_F`).
/// O servidor aceita até 200 °F.
///
/// Há duas versões, escolhidas no build e sempre em par com o firmware:
/// - padrão: 165 °F;
/// - fogo alto: `--dart-define=TETO_AJUSTE_F=200`, para o produtor que sobe
///   o ajuste até lá (decisão de 07/12/2026). Acima de 165 o app pede
///   confirmação (`ajuste_alto_dialog.dart`).
/// Os agendamentos da versão completa seguem o mesmo teto do build.
const double ajusteTemperaturaMinimoF = 50;
const int _tetoDoBuild = int.fromEnvironment(
  'TETO_AJUSTE_F',
  defaultValue: 165,
);
const double ajusteTemperaturaMaximoF = _tetoDoBuild * 1.0;

/// Topo recomendado para a cura. Na versão padrão é também o teto; na de fogo
/// alto, subir além dele pede confirmação.
const double ajusteRecomendadoMaximoF = 165;
