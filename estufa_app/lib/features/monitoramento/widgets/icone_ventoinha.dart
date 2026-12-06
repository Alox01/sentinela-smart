import 'dart:math' as math;

import 'package:flutter/material.dart';

/// Ventoinha desenhada: tres pas e o miolo, com um risco por cima quando ela
/// esta segurada (travada no botao ou pelo app, ou na espera depois da chama).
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
    final tinta = Paint()
      ..color = cor
      ..style = PaintingStyle.fill
      ..isAntiAlias = true;

    // Cada pa e uma gota: estreita no miolo, larga na ponta, um pouco torta
    // para o lado do giro - e o que faz ler "ventoinha" e nao "flor".
    for (var i = 0; i < 3; i++) {
      canvas.save();
      canvas.translate(centro.dx, centro.dy);
      canvas.rotate(i * 2 * math.pi / 3);
      final pa = Path()
        ..moveTo(0, 0)
        ..cubicTo(
          raio * 0.55,
          -raio * 0.10,
          raio * 0.95,
          -raio * 0.45,
          raio * 0.62,
          -raio * 0.86,
        )
        ..cubicTo(raio * 0.30, -raio * 0.70, raio * 0.05, -raio * 0.40, 0, 0)
        ..close();
      canvas.drawPath(pa, tinta);
      canvas.restore();
    }

    // Miolo vazado, como um eixo: um disco cheio com um furo da cor do fundo.
    canvas.drawCircle(centro, raio * 0.22, tinta);
    canvas.drawCircle(centro, raio * 0.09, Paint()..color = corFundo);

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
