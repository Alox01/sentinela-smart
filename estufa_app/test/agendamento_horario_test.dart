import 'package:estufa_app/features/agendamento/screens/agendamentos_screen.dart';
import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  final agora = DateTime(2026, 12, 21, 22, 0);

  test('horario que ainda vem hoje fica hoje', () {
    expect(
      proximaOcorrencia(const TimeOfDay(hour: 23, minute: 30), agora),
      DateTime(2026, 12, 21, 23, 30),
    );
  });

  test('horario que ja passou vai para amanha', () {
    expect(
      proximaOcorrencia(const TimeOfDay(hour: 6, minute: 0), agora),
      DateTime(2026, 12, 22, 6, 0),
    );
    // O proprio minuto de agora tambem: nao da tempo de registrar.
    expect(
      proximaOcorrencia(const TimeOfDay(hour: 22, minute: 0), agora),
      DateTime(2026, 12, 22, 22, 0),
    );
  });

  test('virada de mes e de ano', () {
    expect(
      proximaOcorrencia(
        const TimeOfDay(hour: 5, minute: 0),
        DateTime(2026, 12, 31, 20, 0),
      ),
      DateTime(2027, 1, 1, 5, 0),
    );
  });

  test('descreve hoje, amanha e mais longe', () {
    expect(
      descreverQuando(DateTime(2026, 12, 21, 23, 30), agora),
      'hoje às 23:30',
    );
    expect(
      descreverQuando(DateTime(2026, 12, 22, 6, 0), agora),
      'amanhã às 06:00',
    );
    expect(
      descreverQuando(DateTime(2026, 12, 23, 8, 5), agora),
      'em 23/12 às 08:05',
    );
  });
}
