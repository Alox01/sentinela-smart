import 'package:flutter/material.dart';

import '../limiar_incendio.dart';
import '../limites_ajuste.dart';
import '../../../tema/cores.dart';

/// Verdadeiro quando ir de [atual] para [proximo] atravessa o topo
/// recomendado (165 °F) para cima. So a travessia pede confirmacao: quem ja
/// confirmou 166 nao responde de novo a cada grau ate 200.
bool passaDoRecomendado(double atual, double proximo) =>
    atual <= ajusteRecomendadoMaximoF && proximo > ajusteRecomendadoMaximoF;

/// So existe na versao "fogo alto" (teto de 200 °F). Na padrao o teto e o
/// proprio 165 e este aviso nunca aparece.
///
/// Confirma, nao proibe: ha produtor que trabalha la em cima, e a decisao e
/// dele (07/12/2026). O aviso conta o que muda - inclusive onde o alarme de
/// incendio passa a tocar, porque ele acompanha o ajuste acima de 170.
Future<bool> confirmarAjusteAcimaDoRecomendado(
  BuildContext context, {
  required double alvo,
}) async {
  final fogo = limiteFogoF(alvo).toStringAsFixed(0);
  final alvoTexto = alvo.toStringAsFixed(0);
  final recomendado = ajusteRecomendadoMaximoF.toStringAsFixed(0);
  final confirmar = await showDialog<bool>(
    context: context,
    builder: (context) => AlertDialog(
      backgroundColor: Cores.cartaoEstufa,
      title: Text(
        'Subir acima de $recomendado °F?',
        style: TextStyle(color: Cores.texto),
      ),
      content: Text(
        '$recomendado °F é o topo recomendado para a cura. Acima disso a '
        'folha pode passar do ponto e o risco de incêndio aumenta.\n\n'
        'Com $alvoTexto °F de ajuste, o alarme de incêndio toca acima de '
        '$fogo °F.',
        style: TextStyle(color: Cores.texto70),
      ),
      actions: [
        TextButton(
          onPressed: () => Navigator.pop(context, false),
          child: const Text('Cancelar'),
        ),
        FilledButton(
          style: FilledButton.styleFrom(backgroundColor: Colors.deepOrange),
          onPressed: () => Navigator.pop(context, true),
          child: Text('Subir para $alvoTexto °F'),
        ),
      ],
    ),
  );

  return confirmar == true;
}
