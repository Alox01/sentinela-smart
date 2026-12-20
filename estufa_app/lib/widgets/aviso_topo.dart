import 'dart:async';

import 'package:flutter/material.dart';

import '../tema/cores.dart';

/// O aviso curto do app ("Comando aplicado.", "Monitoramento local ativado."),
/// sempre no topo e no mesmo cartao escuro.
///
/// Era assim so no monitoramento. As outras telas usavam o SnackBar do
/// Material, que no tema escuro sai BRANCO e embaixo - duas aparencias para o
/// mesmo tipo de recado. No topo, ele fica visivel mesmo com a pagina rolada.
///
/// Vai no Overlay da raiz: sobrevive a tela que o chamou fechar logo em
/// seguida (salvar e voltar), como o SnackBar sobrevivia. Um aviso novo
/// substitui o que estiver na tela, em vez de empilhar.
void mostrarAvisoTopo(
  BuildContext context,
  String mensagem, {
  Duration duracao = const Duration(seconds: 3),
}) {
  final overlay = Overlay.maybeOf(context, rootOverlay: true);
  if (overlay == null) return;
  _AvisoTopoAtual.esconder();
  final entrada = OverlayEntry(
    builder: (_) => _CartaoAvisoTopo(mensagem: mensagem),
  );
  overlay.insert(entrada);
  _AvisoTopoAtual.entrada = entrada;
  _AvisoTopoAtual.timer = Timer(duracao, _AvisoTopoAtual.esconder);
}

/// Tira o aviso que estiver na tela, para os que ficam ate algo terminar.
void esconderAvisoTopo() => _AvisoTopoAtual.esconder();

class _AvisoTopoAtual {
  static OverlayEntry? entrada;
  static Timer? timer;

  static void esconder() {
    timer?.cancel();
    timer = null;
    // A tela inteira pode ter saido (app fechado, teste encerrado) e levado o
    // overlay junto; remover de novo quebraria.
    final atual = entrada;
    if (atual != null && atual.mounted) atual.remove();
    entrada = null;
  }
}

class _CartaoAvisoTopo extends StatelessWidget {
  final String mensagem;

  const _CartaoAvisoTopo({required this.mensagem});

  @override
  Widget build(BuildContext context) {
    return Positioned(
      top: 12,
      left: 20,
      right: 20,
      child: SafeArea(
        child: Material(
          elevation: 8,
          color: Cores.aviso,
          borderRadius: BorderRadius.circular(10),
          child: Padding(
            padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 13),
            child: Text(
              mensagem,
              textAlign: TextAlign.center,
              style: TextStyle(color: Cores.textoAviso, fontSize: 14),
            ),
          ),
        ),
      ),
    );
  }
}
