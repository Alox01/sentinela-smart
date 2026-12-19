import 'dart:async';
import 'package:flutter/material.dart';

import '../features/monitoramento/dialogs/ajuste_alto_dialog.dart';
import '../features/monitoramento/limites_ajuste.dart';
import '../tema/cores.dart';

class PainelControle extends StatefulWidget {
  // O teto de verdade e do aparelho (ALVO_MAXIMO_F no firmware); aqui ele
  // existe para a tela nao oferecer o que o aparelho vai recusar. Ver
  // limites_ajuste.dart.
  static const double temperaturaMinima = ajusteTemperaturaMinimoF;
  static const double temperaturaMaxima = ajusteTemperaturaMaximoF;

  final Function(double) onMudarTemperatura;
  final Function(double) onMudarUmidade;
  final double tempAjuste;
  final double umidAjuste;

  /// Falso enquanto o app nao sabe em que ajuste a estufa esta: nunca leu este
  /// aparelho, e nao ha leitura guardada de sessao nenhuma.
  ///
  /// Nesse estado os botoes mostravam 0 e aceitavam toque. Um toque em + nao
  /// pedia "um grau acima do que esta la": pedia ajuste de 1 degF, a partir do
  /// zero de partida da tela - e o pedido ia para a fila e era aplicado na volta
  /// da internet. Ajustar sem conexao continua valendo e e proposital; o que
  /// nao pode e ajustar a partir de um numero que o app inventou.
  final bool baseConhecida;

  const PainelControle({
    super.key,
    required this.onMudarTemperatura,
    required this.onMudarUmidade,
    required this.tempAjuste,
    required this.umidAjuste,
    this.baseConhecida = true,
  });

  @override
  State<PainelControle> createState() => _PainelControleState();
}

class _PainelControleState extends State<PainelControle> {
  static const double temperaturaMinima = PainelControle.temperaturaMinima;
  static const double temperaturaMaxima = PainelControle.temperaturaMaxima;

  // Segurando o +, o botao repete a cada 200 ms. Sem isto, cada repeticao
  // abriria outro aviso de ajuste alto por cima do primeiro.
  bool _confirmando = false;

  double get tempAjuste => widget.tempAjuste;
  double get umidAjuste => widget.umidAjuste;
  bool get baseConhecida => widget.baseConhecida;

  Future<void> _subirTemperatura() async {
    if (tempAjuste >= temperaturaMaxima) return;
    final proximo = (tempAjuste + 1)
        .clamp(temperaturaMinima, temperaturaMaxima)
        .toDouble();
    // So na versao de fogo alto o teto passa de 165; na padrao isto nunca e
    // verdade. Ver limites_ajuste.dart.
    if (passaDoRecomendado(tempAjuste, proximo)) {
      if (_confirmando) return;
      _confirmando = true;
      final confirmou = await confirmarAjusteAcimaDoRecomendado(
        context,
        alvo: proximo,
      );
      _confirmando = false;
      if (!confirmou || !mounted) return;
    }
    widget.onMudarTemperatura(proximo);
  }

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.all(16),
      decoration: BoxDecoration(
        color: Cores.cartaoEstufa,
        borderRadius: BorderRadius.circular(16),
        border: Border.all(color: Cores.texto12),
        boxShadow: const [
          BoxShadow(color: Colors.black45, offset: Offset(0, 4), blurRadius: 4),
        ],
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Center(
            child: Text(
              'AJUSTE DE TEMPERATURA\nE UMIDADE',
              textAlign: TextAlign.center,
              style: TextStyle(
                color: Cores.texto70,
                fontSize: 12,
                fontWeight: FontWeight.bold,
                letterSpacing: 1.2,
                height: 1.2,
              ),
            ),
          ),
          const SizedBox(height: 16),

          if (!baseConhecida)
            Padding(
              padding: EdgeInsets.only(bottom: 12),
              child: Text(
                'Sem leitura deste aparelho ainda: o ajuste aparece quando '
                'ele responder.',
                textAlign: TextAlign.center,
                style: TextStyle(color: Cores.texto38, fontSize: 11),
              ),
            ),

          IntrinsicHeight(
            child: Row(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                Expanded(
                  child: _buildControleCard(
                    "TEMPERATURA\n(${String.fromCharCode(176)}F)",
                    tempAjuste,
                    () => unawaited(_subirTemperatura()),
                    () {
                      if (tempAjuste > temperaturaMinima) {
                        widget.onMudarTemperatura(
                          (tempAjuste - 1)
                              .clamp(temperaturaMinima, temperaturaMaxima)
                              .toDouble(),
                        );
                      }
                    },
                    Colors.orangeAccent,
                  ),
                ),
                const SizedBox(width: 12),
                Expanded(
                  child: _buildControleCard(
                    "UMIDADE\n(%)",
                    umidAjuste,
                    () {
                      if (umidAjuste < 100) {
                        widget.onMudarUmidade(umidAjuste + 1);
                      }
                    },
                    () {
                      if (umidAjuste > 0) widget.onMudarUmidade(umidAjuste - 1);
                    },
                    Colors.blueAccent,
                  ),
                ),
              ],
            ),
          ),
          const SizedBox(height: 8),
        ],
      ),
    );
  }

  Widget _buildControleCard(
    String titulo,
    double valor,
    VoidCallback onMais,
    VoidCallback onMenos,
    Color corDestaque,
  ) {
    return Container(
      padding: const EdgeInsets.all(12),
      decoration: BoxDecoration(
        color: Cores.rebaixado,
        borderRadius: BorderRadius.circular(12),
        border: Border.all(color: Cores.texto10),
      ),
      child: Column(
        mainAxisSize: MainAxisSize.min,
        children: [
          Text(
            titulo,
            style: TextStyle(
              color: corDestaque,
              fontSize: 11,
              fontWeight: FontWeight.bold,
              letterSpacing: 1,
            ),
            textAlign: TextAlign.center,
          ),
          const SizedBox(height: 8),
          FittedBox(
            fit: BoxFit.scaleDown,
            child: Text(
              // Traco, nao zero: zero e um ajuste possivel de umidade, e como
              // temperatura era um numero que o produtor podia acreditar.
              baseConhecida ? valor.toStringAsFixed(0) : '--',
              style: TextStyle(
                color: baseConhecida ? Cores.texto : Cores.texto24,
                fontSize: 34,
                fontWeight: FontWeight.w300,
              ),
            ),
          ),
          const SizedBox(height: 12),
          Divider(color: Cores.texto10, height: 1),
          const SizedBox(height: 12),
          Row(
            mainAxisAlignment: MainAxisAlignment.spaceEvenly,
            children: [
              BotaoContinuo(
                icon: Icons.remove,
                onAction: onMenos,
                habilitado: baseConhecida,
              ),
              const SizedBox(width: 8),
              BotaoContinuo(
                icon: Icons.add,
                onAction: onMais,
                habilitado: baseConhecida,
              ),
            ],
          ),
        ],
      ),
    );
  }
}

// --- WIDGETS AUXILIARES ---

// Agora LedItem pode ser usado em outras telas.
class LedItem extends StatelessWidget {
  final String label;
  final bool isAtivo;
  final Color cor;

  const LedItem({
    super.key,
    required this.label,
    required this.isAtivo,
    required this.cor,
  });

  @override
  Widget build(BuildContext context) {
    return Row(
      mainAxisSize: MainAxisSize.min,
      children: [
        AnimatedContainer(
          duration: const Duration(milliseconds: 300),
          width: 12,
          height: 12,
          decoration: BoxDecoration(
            color: isAtivo ? cor : Cores.elevadoForte,
            shape: BoxShape.circle,
            border: Border.all(color: Colors.black87, width: 1.0),
            boxShadow: isAtivo
                ? [
                    BoxShadow(
                      color: cor.withValues(alpha: 0.6),
                      blurRadius: 6,
                      spreadRadius: 1,
                    ),
                  ]
                : [],
          ),
        ),
        const SizedBox(width: 6),
        Flexible(
          child: Text(
            label,
            style: TextStyle(
              color: isAtivo ? Cores.texto : Colors.grey,
              fontSize: 11,
              fontWeight: isAtivo ? FontWeight.bold : FontWeight.normal,
            ),
            overflow: TextOverflow.ellipsis,
          ),
        ),
      ],
    );
  }
}

/// Botao de + / - que **repete enquanto segurado**, um passo a cada 200 ms.
///
/// Publico porque a tela de agendamento usa o mesmo: o produtor ja aprendeu a
/// segurar para andar depressa no ajuste, e um seletor que so anda de um em um
/// toque seria um segundo jeito de fazer a mesma coisa.
class BotaoContinuo extends StatefulWidget {
  final IconData icon;
  final VoidCallback onAction;
  final bool habilitado;
  const BotaoContinuo({
    super.key,
    required this.icon,
    required this.onAction,
    this.habilitado = true,
  });
  @override
  State<BotaoContinuo> createState() => _BotaoContinuoState();
}

class _BotaoContinuoState extends State<BotaoContinuo> {
  Timer? _timer;
  bool _isPressed = false;

  void _iniciarLoop() {
    if (!widget.habilitado) return;
    // Um segundo toque sem soltar o primeiro (dois dedos) criava outro timer e
    // perdia a referencia do anterior: o ajuste seguia andando sozinho.
    _timer?.cancel();
    setState(() => _isPressed = true);
    widget.onAction();
    _timer = Timer.periodic(const Duration(milliseconds: 200), (t) {
      widget.onAction();
    });
  }

  void _pararLoop() {
    _timer?.cancel();
    _timer = null;
    if (mounted) setState(() => _isPressed = false);
  }

  @override
  void didUpdateWidget(covariant BotaoContinuo antigo) {
    super.didUpdateWidget(antigo);
    // Desabilitado com o dedo ainda em cima (chegou ao limite, comando em
    // andamento): para de repetir em vez de esperar o dedo sair.
    if (!widget.habilitado && _timer != null) _pararLoop();
  }

  @override
  void dispose() {
    // A tela pode fechar com o dedo ainda apertado (alarme abrindo outra tela,
    // voltar do sistema). Sem isto o timer seguia mudando o ajuste de uma tela
    // que nem existe mais.
    _timer?.cancel();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return MouseRegion(
      cursor: SystemMouseCursors.click,
      child: GestureDetector(
        onTapDown: (_) => _iniciarLoop(),
        onTapUp: (_) => _pararLoop(),
        onTapCancel: () => _pararLoop(),
        child: AnimatedContainer(
          duration: const Duration(milliseconds: 200),
          width: 44,
          height: 44,
          decoration: BoxDecoration(
            color: _isPressed ? Cores.contorno : Cores.elevado,
            borderRadius: BorderRadius.circular(8),
            border: Border.all(
              color: _isPressed ? Cores.texto30 : Cores.texto12,
            ),
            boxShadow: [
              if (!_isPressed)
                const BoxShadow(
                  color: Colors.black38,
                  offset: Offset(2, 2),
                  blurRadius: 3,
                ),
            ],
          ),
          child: Icon(
            widget.icon,
            color: widget.habilitado ? Cores.texto : Cores.texto24,
            size: 24,
          ),
        ),
      ),
    );
  }
}
