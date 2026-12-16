import 'dart:math' as math;

import 'package:flutter/material.dart';

/// Soprador centrifugo desenhado como o simbolo do painel fisico: carcaca
/// redonda, rotor interno e saida lateral. Recebe um risco quando esta segurado.
///
/// Desenhada, e nao tirada do Material, porque o Material so tem a ventoinha
/// JA riscada (`mode_fan_off`). Misturar aquela com outro icone para "ligada"
/// trocaria o desenho junto com o estado, e quem olha leria como coisas
/// diferentes. Aqui e sempre a mesma ventoinha: acesa, apagada ou riscada.
class IconeVentoinha extends StatelessWidget {
  final double tamanho;
  final Color cor;
  final bool riscada;

  /// Cor do fundo onde o icone esta. O risco leva uma borda nela, para nao se
  /// confundir com as pas que ele atravessa.
  final Color corFundo;

  const IconeVentoinha({
    super.key,
    required this.cor,
    this.tamanho = 32,
    this.riscada = false,
    this.corFundo = const Color(0xFF252830),
  });

  @override
  Widget build(BuildContext context) {
    return SizedBox.square(
      dimension: tamanho,
      child: CustomPaint(
        painter: _PintorVentoinha(
          cor: cor,
          riscada: riscada,
          corFundo: corFundo,
        ),
      ),
    );
  }
}

class _PintorVentoinha extends CustomPainter {
  final Color cor;
  final bool riscada;
  final Color corFundo;

  _PintorVentoinha({
    required this.cor,
    required this.riscada,
    required this.corFundo,
  });

  @override
  void paint(Canvas canvas, Size size) {
    final centro = size.center(Offset.zero);
    final raio = size.shortestSide / 2;
    final escala = size.shortestSide;
    final tinta = Paint()
      ..color = cor
      ..style = PaintingStyle.stroke
      ..strokeWidth = math.max(1.15, escala * 0.075)
      ..strokeJoin = StrokeJoin.round
      ..strokeCap = StrokeCap.round
      ..isAntiAlias = true;

    // A foto do painel usa o simbolo de um soprador centrifugo: uma voluta
    // redonda a esquerda e uma boca retangular curta a direita. O rotor fica
    // inteiro dentro da parte redonda, sem parecer uma flor solta.
    final centroRotor = Offset(centro.dx - raio * 0.20, centro.dy);
    final raioCarcaca = raio * 0.64;
    final corpo = Rect.fromCircle(center: centroRotor, radius: raioCarcaca);
    canvas.drawArc(corpo, math.pi * 0.16, math.pi * 1.68, false, tinta);
    final duto = Path()
      ..moveTo(centroRotor.dx + raioCarcaca * 0.74, centro.dy - raio * 0.43)
      ..lineTo(centro.dx + raio * 0.88, centro.dy - raio * 0.43)
      ..lineTo(centro.dx + raio * 0.88, centro.dy + raio * 0.13)
      ..lineTo(centroRotor.dx + raioCarcaca * 0.94, centro.dy + raio * 0.13);
    canvas.drawPath(duto, tinta);

    final tintaRotor = Paint()
      ..color = cor
      ..style = PaintingStyle.stroke
      ..strokeWidth = math.max(1.05, escala * 0.085)
      ..strokeCap = StrokeCap.round
      ..isAntiAlias = true;
    final raioRotor = raio * 0.43;
    for (var i = 0; i < 6; i++) {
      final angulo = i * math.pi / 3;
      final inicio = Offset(
        centroRotor.dx + math.cos(angulo) * raioRotor * 0.22,
        centroRotor.dy + math.sin(angulo) * raioRotor * 0.22,
      );
      final fim = Offset(
        centroRotor.dx + math.cos(angulo - 0.18) * raioRotor,
        centroRotor.dy + math.sin(angulo - 0.18) * raioRotor,
      );
      canvas.drawLine(inicio, fim, tintaRotor);
    }
    canvas.drawCircle(
      centroRotor,
      math.max(1.0, raio * 0.10),
      Paint()
        ..color = cor
        ..style = PaintingStyle.fill
        ..isAntiAlias = true,
    );

    if (riscada) {
      final inicio = Offset(centro.dx - raio * 0.85, centro.dy - raio * 0.85);
      final fim = Offset(centro.dx + raio * 0.85, centro.dy + raio * 0.85);
      // Borda da cor do fundo por baixo, depois o risco: ele corta as pas em
      // vez de se fundir com elas.
      canvas.drawLine(
        inicio,
        fim,
        Paint()
          ..color = corFundo
          ..strokeWidth = raio * 0.30
          ..strokeCap = StrokeCap.round,
      );
      canvas.drawLine(
        inicio,
        fim,
        Paint()
          ..color = cor
          ..strokeWidth = raio * 0.13
          ..strokeCap = StrokeCap.round,
      );
    }
  }

  @override
  bool shouldRepaint(_PintorVentoinha antigo) =>
      antigo.cor != cor ||
      antigo.riscada != riscada ||
      antigo.corFundo != corFundo;
}
