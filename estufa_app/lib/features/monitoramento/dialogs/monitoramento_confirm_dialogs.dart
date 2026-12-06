import 'package:flutter/material.dart';

Future<bool> confirmarFinalizacaoEstufada(BuildContext context) async {
  final confirmar = await showDialog<bool>(
    context: context,
    builder: (context) => AlertDialog(
      backgroundColor: const Color(0xFF1E2129),
      title: const Text(
        'Finalizar estufada?',
        style: TextStyle(color: Colors.white),
      ),
      content: const Text(
        'Use esta op\u00E7\u00E3o quando o fumo j\u00E1 saiu curado da estufa. O relat\u00F3rio ficar\u00E1 fechado com as leituras desse per\u00EDodo.',
        style: TextStyle(color: Colors.white70),
      ),
      actions: [
        TextButton(
          onPressed: () => Navigator.pop(context, false),
          child: const Text('Cancelar'),
        ),
        FilledButton(
          onPressed: () => Navigator.pop(context, true),
          child: const Text('Finalizar'),
        ),
      ],
    ),
  );

  return confirmar == true;
}

Future<bool> confirmarSugestaoFimEstufada(BuildContext context) async {
  final confirmar = await showDialog<bool>(
    context: context,
    builder: (context) => AlertDialog(
      backgroundColor: const Color(0xFF1E2129),
      title: const Text(
        'A estufada terminou?',
        style: TextStyle(color: Colors.white),
      ),
      content: const Text(
        'O ajuste de temperatura caiu para abaixo de 100\u00B0F depois de trabalhar alto. Isso pode indicar o fim da cura. Deseja finalizar esta estufada?',
        style: TextStyle(color: Colors.white70),
      ),
      actions: [
        TextButton(
          onPressed: () => Navigator.pop(context, false),
          child: const Text('Agora n\u00E3o'),
        ),
        FilledButton(
          onPressed: () => Navigator.pop(context, true),
          child: const Text('Finalizar'),
        ),
      ],
    ),
  );

  return confirmar == true;
}

Future<bool> confirmarLimpezaPendencias(BuildContext context) async {
  final confirmar = await showDialog<bool>(
    context: context,
    builder: (context) => AlertDialog(
      backgroundColor: const Color(0xFF1E2129),
      title: const Text(
        'Limpar comandos pendentes?',
        style: TextStyle(color: Colors.white),
      ),
      content: const Text(
        'Use isso quando a fila ficou presa ou quando voc\u00EA quer descartar comandos antigos. Os ajustes atuais do servidor n\u00E3o ser\u00E3o alterados.',
        style: TextStyle(color: Colors.white70),
      ),
      actions: [
        TextButton(
          onPressed: () => Navigator.pop(context, false),
          child: const Text('Cancelar'),
        ),
        FilledButton(
          onPressed: () => Navigator.pop(context, true),
          child: const Text('Limpar'),
        ),
      ],
    ),
  );

  return confirmar == true;
}

/// Destravar pelo app pede confirmacao; travar nao. Travar so para a
/// ventoinha. Destravar pode liga-la na hora, e quem esta no celular pode nao
/// ver que ha alguem com a mao na fornalha pondo lenha - que e justamente o
/// motivo de alguem ter travado.
Future<bool> confirmarDestravarVentoinha(
  BuildContext context, {
  required int segundosAteDestravar,
}) async {
  final minutos = (segundosAteDestravar / 60).ceil();
  final quando = minutos <= 1
      ? 'em menos de 1 minuto'
      : 'em cerca de $minutos minutos';
  final confirmar = await showDialog<bool>(
    context: context,
    builder: (context) => AlertDialog(
      backgroundColor: const Color(0xFF1E2129),
      title: const Text(
        'Destravar a ventoinha?',
        style: TextStyle(color: Colors.white),
      ),
      content: Text(
        'A trava solta sozinha $quando. Se a estufa estiver fria, a ventoinha '
        'liga logo depois de destravar — confira se ninguém está '
        'mexendo na fornalha.',
        style: const TextStyle(color: Colors.white70),
      ),
      actions: [
        TextButton(
          onPressed: () => Navigator.pop(context, false),
          child: const Text('Cancelar'),
        ),
        FilledButton(
          onPressed: () => Navigator.pop(context, true),
          child: const Text('Destravar'),
        ),
      ],
    ),
  );

  return confirmar == true;
}

/// A espera depois da chama nao se encerra pelo app: ela existe para alguem
/// olhar a fornalha antes de o ar voltar. So informa.
Future<void> avisarEsperaAposChama(
  BuildContext context, {
  required int segundosRestantes,
}) async {
  final minutos = (segundosRestantes / 60).ceil();
  final quando = minutos <= 1
      ? 'menos de 1 minuto'
      : 'cerca de $minutos minutos';
  await showDialog<void>(
    context: context,
    builder: (context) => AlertDialog(
      backgroundColor: const Color(0xFF1E2129),
      title: const Text(
        'Ventoinha em espera',
        style: TextStyle(color: Colors.white),
      ),
      content: Text(
        'O sensor de chama disparou e voltou ao normal. A ventoinha fica '
        'parada por mais $quando antes de poder ligar. Para liberar antes, '
        'aperte o botão preto no aparelho, depois de olhar a fornalha.',
        style: const TextStyle(color: Colors.white70),
      ),
      actions: [
        FilledButton(
          onPressed: () => Navigator.pop(context),
          child: const Text('Entendi'),
        ),
      ],
    ),
  );
}
