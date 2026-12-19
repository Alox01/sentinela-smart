import 'package:flutter/material.dart';
import '../../../tema/cores.dart';

/// Soprador centrifugo desenhado pelo produtor a partir do simbolo do painel
/// fisico. O PNG preto e branco vira uma mascara, por isso o mesmo desenho pode
/// assumir a cor de ligada, desligada ou travada sem carregar tres arquivos.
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
  final Color? _corFundo;
  Color get corFundo => _corFundo ?? Cores.elevado;

  const IconeVentoinha({
    super.key,
    required this.cor,
    this.tamanho = 32,
    this.riscada = false,
    Color? corFundo,
  }) : _corFundo = corFundo; // sem cor: a do tema, que nao e constante

  @override
  Widget build(BuildContext context) {
    return SizedBox.square(
      dimension: tamanho,
      child: CustomPaint(
        foregroundPainter: riscada
            ? _PintorRiscoVentoinha(cor: cor, corFundo: corFundo)
            : null,
        child: ClipRect(
          child: Transform.scale(
            scale: 1.18,
            child: ColorFiltered(
              colorFilter: ColorFilter.mode(cor, BlendMode.srcIn),
              child: ColorFiltered(
                // Branco vira transparente; preto vira opaco. Os cinzas da
                // suavizacao das bordas viram transparencia proporcional.
                colorFilter: const ColorFilter.matrix(<double>[
                  0,
                  0,
                  0,
                  0,
                  255,
                  0,
                  0,
                  0,
                  0,
                  255,
                  0,
                  0,
                  0,
                  0,
                  255,
                  -1,
                  0,
                  0,
                  0,
                  255,
                ]),
                child: Image.asset(
                  'assets/icons/icone_ventoinha.png',
                  fit: BoxFit.contain,
                  filterQuality: FilterQuality.high,
                ),
              ),
            ),
          ),
        ),
      ),
    );
  }
}

class _PintorRiscoVentoinha extends CustomPainter {
  final Color cor;
  final Color corFundo;

  _PintorRiscoVentoinha({required this.cor, required this.corFundo});

  @override
  void paint(Canvas canvas, Size size) {
    final centro = size.center(Offset.zero);
    final raio = size.shortestSide / 2;
    final inicio = Offset(centro.dx - raio * 0.85, centro.dy - raio * 0.85);
    final fim = Offset(centro.dx + raio * 0.85, centro.dy + raio * 0.85);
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

  @override
  bool shouldRepaint(_PintorRiscoVentoinha antigo) =>
      antigo.cor != cor || antigo.corFundo != corFundo;
}
