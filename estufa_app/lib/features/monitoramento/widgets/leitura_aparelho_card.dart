import 'package:flutter/material.dart';

import '../../../widgets/card_sensor.dart';
import '../../../widgets/painel_controle.dart';
import '../margem_ajuste.dart';
import 'icone_ventoinha.dart';

class LeituraAparelhoCard extends StatelessWidget {
  final double temperatura;
  final double umidade;
  final double temperaturaAjuste;
  final double umidadeAjuste;
  final bool sireneLigada;

  /// Veredito do APARELHO sobre a temperatura: 'alta', 'baixa' ou 'ok'. O app
  /// nao recalcula - a borda e a fonte da verdade, e assim a sirene e o LED
  /// nunca aparecem em desacordo na tela.
  final String estadoTemperaturaAparelho;
  // A umidade segue calculada aqui: o aparelho nao opina sobre ela (e ela nao
  // aciona a sirene), entao nao ha veredito para espelhar.
  final double folgaUmidade;
  final VoidCallback onSilenciarAlarme;

  /// Estado da ventoinha como o APARELHO reporta. Nulo quando o firmware nao
  /// informa a trava (simulador, firmware antigo): a coluna nem aparece, em
  /// vez de oferecer um botao que o aparelho ignoraria.
  final EstadoVentoinha? ventoinha;
  final VoidCallback? onTocarVentoinha;

  const LeituraAparelhoCard({
    super.key,
    required this.temperatura,
    required this.umidade,
    required this.temperaturaAjuste,
    required this.umidadeAjuste,
    required this.sireneLigada,
    this.estadoTemperaturaAparelho = 'ok',
    this.folgaUmidade = 0,
    required this.onSilenciarAlarme,
    this.ventoinha,
    this.onTocarVentoinha,
  });

  // Acende com 8 de diferenca do ajuste, mais a folga da acomodacao (que e
  // proporcional ao tanto que o ajuste andou), para nao confundir a estufa
  // "perseguindo" o novo ajuste com uma oscilacao de clima.
  /// Margem do LED de umidade. Mesma [margemAjuste] do grafico e do aparelho: a
  /// umidade acendia o LED com 6% de desvio enquanto o grafico desenhava o ponto
  /// como normal — duas telas discordando sobre a mesma leitura.
  static double _limiarLed(double folga) => margemAjuste + folga;

  @override
  Widget build(BuildContext context) {
    final telaEstreita = MediaQuery.sizeOf(context).width < 430;
    final alturaCardsLeitura = telaEstreita ? 170.0 : 150.0;
    final fonteValorLeitura = telaEstreita ? 40.0 : null;

    return Container(
      padding: const EdgeInsets.all(16),
      decoration: BoxDecoration(
        color: const Color(0xFF1E2129),
        borderRadius: BorderRadius.circular(16),
        border: Border.all(color: Colors.white12),
        boxShadow: const [
          BoxShadow(color: Colors.black45, offset: Offset(0, 4), blurRadius: 4),
        ],
      ),
      child: Column(
        children: [
          const _TituloLeitura(),
          const SizedBox(height: 18),
          SizedBox(
            height: alturaCardsLeitura,
            child: Row(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                Expanded(
                  child: CardSensor(
                    titulo: 'TEMPERATURA\nATUAL',
                    valor: '${temperatura.toStringAsFixed(0)}\u00B0F',
                    icone: Icons.thermostat,
                    cor: Colors.orange,
                    valorFontSize: fonteValorLeitura,
                  ),
                ),
                const SizedBox(width: 15),
                Expanded(
                  child: CardSensor(
                    titulo: 'UMIDADE\nATUAL',
                    valor: '${umidade.toStringAsFixed(0)}%',
                    icone: Icons.water_drop,
                    cor: Colors.blueAccent,
                    valorFontSize: fonteValorLeitura,
                  ),
                ),
              ],
            ),
          ),
          const SizedBox(height: 20),
          const Divider(color: Colors.white10, thickness: 1),
          const SizedBox(height: 20),
          Padding(
            padding: const EdgeInsets.only(top: 8.0),
            child: Column(
              children: [
                IntrinsicHeight(
                  child: Row(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Expanded(
                        child: _AlarmeStatus(
                          sireneLigada: sireneLigada,
                          onSilenciar: onSilenciarAlarme,
                        ),
                      ),
                      const VerticalDivider(
                        color: Colors.white10,
                        thickness: 1,
                      ),
                      Expanded(
                        child: _IndicadoresGrandeza(
                          titulo: 'TEMPERATURA',
                          icone: Icons.thermostat,
                          corIcone: Colors.orangeAccent,
                          alta: estadoTemperaturaAparelho == 'alta',
                          baixa: estadoTemperaturaAparelho == 'baixa',
                        ),
                      ),
                      const VerticalDivider(
                        color: Colors.white10,
                        thickness: 1,
                      ),
                      Expanded(
                        child: _IndicadoresGrandeza(
                          titulo: 'UMIDADE',
                          icone: Icons.water_drop,
                          corIcone: Colors.lightBlueAccent,
                          alta:
                              umidade >
                              umidadeAjuste + _limiarLed(folgaUmidade),
                          baixa:
                              umidade <
                              umidadeAjuste - _limiarLed(folgaUmidade),
                        ),
                      ),
                    ],
                  ),
                ),
                if (ventoinha != null) ...[
                  const SizedBox(height: 16),
                  const Divider(color: Colors.white10, thickness: 1),
                  const SizedBox(height: 16),
                  Row(
                    children: [
                      Expanded(
                        child: _VentoinhaStatus(
                          estado: ventoinha!,
                          onTocar: onTocarVentoinha,
                        ),
                      ),
                      // Reserva o mesmo espaço das divisórias da faixa acima,
                      // sem fazê-las descer ao lado da ventoinha.
                      const SizedBox(width: 16),
                      const Expanded(child: SizedBox.shrink()),
                      const SizedBox(width: 16),
                      const Expanded(child: SizedBox.shrink()),
                    ],
                  ),
                ],
              ],
            ),
          ),
        ],
      ),
    );
  }
}

class _TituloLeitura extends StatelessWidget {
  const _TituloLeitura();

  @override
  Widget build(BuildContext context) {
    return const Center(
      child: Text(
        'LEITURA DO APARELHO',
        textAlign: TextAlign.center,
        style: TextStyle(
          color: Colors.white70,
          fontSize: 12,
          fontWeight: FontWeight.bold,
          letterSpacing: 1.2,
        ),
      ),
    );
  }
}

class _AlarmeStatus extends StatelessWidget {
  final bool sireneLigada;
  final VoidCallback onSilenciar;

  const _AlarmeStatus({required this.sireneLigada, required this.onSilenciar});

  @override
  Widget build(BuildContext context) {
    return Column(
      mainAxisAlignment: MainAxisAlignment.start,
      children: [
        const FittedBox(
          fit: BoxFit.scaleDown,
          child: Row(
            mainAxisAlignment: MainAxisAlignment.center,
            children: [
              Icon(
                Icons.warning_amber_rounded,
                color: Colors.redAccent,
                size: 13,
              ),
              SizedBox(width: 4),
              Text(
                'ALARME',
                style: TextStyle(
                  color: Colors.white70,
                  fontSize: 9,
                  fontWeight: FontWeight.bold,
                  letterSpacing: 0.6,
                ),
              ),
            ],
          ),
        ),
        const SizedBox(height: 12),
        Container(
          decoration: BoxDecoration(
            color: sireneLigada
                ? Colors.red.withValues(alpha: 0.15)
                : const Color(0xFF252830),
            shape: BoxShape.circle,
            border: Border.all(
              color: sireneLigada
                  ? Colors.redAccent.withValues(alpha: 0.5)
                  : Colors.white12,
              width: 1.0,
            ),
          ),
          child: IconButton(
            iconSize: 32,
            padding: const EdgeInsets.all(10),
            constraints: const BoxConstraints(),
            // Alto-falante (nao sino): este botao e da sirene/buzzer fisico. O
            // sino ficou reservado as notificacoes do app.
            icon: Icon(
              sireneLigada ? Icons.campaign : Icons.campaign_outlined,
              color: sireneLigada ? Colors.redAccent : Colors.white38,
            ),
            onPressed: onSilenciar,
          ),
        ),
      ],
    );
  }
}

/// O que o card precisa saber da ventoinha. Tudo vem do aparelho.
class EstadoVentoinha {
  /// O rele, de fato - nao o pedido do termostato.
  final bool ligada;

  /// Travada no botao preto ou pelo app.
  final bool travada;
  final int segundosAteDestravar;

  /// Espera de 5 min depois que o sensor de chama liberou. So o botao preto do
  /// aparelho encerra antes da hora.
  final int segundosEsperaChama;

  const EstadoVentoinha({
    required this.ligada,
    required this.travada,
    this.segundosAteDestravar = 0,
    this.segundosEsperaChama = 0,
  });

  bool get esperandoChama => !travada && segundosEsperaChama > 0;
}

class _VentoinhaStatus extends StatelessWidget {
  final EstadoVentoinha estado;
  final VoidCallback? onTocar;

  const _VentoinhaStatus({required this.estado, required this.onTocar});

  static String _minutos(int segundos) {
    final minutos = (segundos / 60).ceil();
    return minutos <= 1 ? '1 min' : '$minutos min';
  }

  @override
  Widget build(BuildContext context) {
    // Riscada quando esta segurada; acesa quando o rele esta fechado; apagada
    // no resto. A cor de travada e a do alarme comum: pede atencao, nao e fogo.
    final segurada = estado.travada || estado.esperandoChama;
    final Color cor;
    final String rotulo;
    if (estado.travada) {
      cor = Colors.orangeAccent;
      rotulo = 'Travada · ${_minutos(estado.segundosAteDestravar)}';
    } else if (estado.esperandoChama) {
      cor = Colors.orangeAccent;
      rotulo = 'Espera · ${_minutos(estado.segundosEsperaChama)}';
    } else if (estado.ligada) {
      cor = Colors.lightGreenAccent;
      rotulo = 'Ligada';
    } else {
      cor = Colors.white38;
      rotulo = 'Desligada';
    }

    return Column(
      mainAxisAlignment: MainAxisAlignment.start,
      children: [
        const FittedBox(
          fit: BoxFit.scaleDown,
          child: Row(
            mainAxisAlignment: MainAxisAlignment.center,
            children: [
              IconeVentoinha(
                cor: Colors.lightGreenAccent,
                tamanho: 13,
                corFundo: Color(0xFF1E2129),
              ),
              SizedBox(width: 4),
              Text(
                'VENTOINHA',
                style: TextStyle(
                  color: Colors.white70,
                  fontSize: 9,
                  fontWeight: FontWeight.bold,
                  letterSpacing: 0.6,
                ),
              ),
            ],
          ),
        ),
        const SizedBox(height: 12),
        Container(
          decoration: BoxDecoration(
            color: segurada
                ? Colors.orange.withValues(alpha: 0.15)
                : estado.ligada
                ? Colors.lightGreen.withValues(alpha: 0.12)
                : const Color(0xFF252830),
            shape: BoxShape.circle,
            border: Border.all(
              color: segurada
                  ? Colors.orangeAccent.withValues(alpha: 0.5)
                  : estado.ligada
                  ? Colors.lightGreenAccent.withValues(alpha: 0.4)
                  : Colors.white12,
              width: 1.0,
            ),
          ),
          child: IconButton(
            iconSize: 32,
            padding: const EdgeInsets.all(10),
            constraints: const BoxConstraints(),
            tooltip: estado.travada
                ? 'Destravar ventoinha'
                : 'Travar ventoinha',
            icon: IconeVentoinha(cor: cor, riscada: segurada, tamanho: 36),
            onPressed: onTocar,
          ),
        ),
        const SizedBox(height: 6),
        FittedBox(
          fit: BoxFit.scaleDown,
          child: Text(
            rotulo,
            style: TextStyle(
              color: cor,
              fontSize: 10,
              fontWeight: FontWeight.w600,
            ),
          ),
        ),
      ],
    );
  }
}

class _IndicadoresGrandeza extends StatelessWidget {
  final String titulo;
  final IconData icone;
  final Color corIcone;
  final bool alta;
  final bool baixa;

  const _IndicadoresGrandeza({
    required this.titulo,
    required this.icone,
    required this.corIcone,
    required this.alta,
    required this.baixa,
  });

  @override
  Widget build(BuildContext context) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.center,
      mainAxisAlignment: MainAxisAlignment.start,
      children: [
        FittedBox(
          fit: BoxFit.scaleDown,
          child: Row(
            mainAxisSize: MainAxisSize.min,
            children: [
              Icon(icone, color: corIcone, size: 13),
              const SizedBox(width: 4),
              Text(
                titulo,
                style: const TextStyle(
                  color: Colors.white70,
                  fontSize: 9,
                  fontWeight: FontWeight.bold,
                  letterSpacing: 0.6,
                ),
              ),
            ],
          ),
        ),
        const SizedBox(height: 14),
        // Bloco centralizado, mas com os leds alinhados a esquerda entre si:
        // sem isso, "Alta" (mais curta) fica com o led deslocado em relacao
        // ao led de "Baixa".
        Column(
          mainAxisSize: MainAxisSize.min,
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            LedItem(label: 'Alta', isAtivo: alta, cor: Colors.orangeAccent),
            const SizedBox(height: 8),
            LedItem(label: 'Baixa', isAtivo: baixa, cor: Colors.cyanAccent),
          ],
        ),
      ],
    );
  }
}
