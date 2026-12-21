import 'package:flutter/material.dart';

import '../../../tema/cores.dart';
import '../../../widgets/aviso_topo.dart';
import '../models/config_ventoinha.dart';
import '../services/controle_ventoinha_global.dart';
import 'config_ventoinha_screen.dart';

/// Ventoinha pelas Configurações: pergunta a cada estufa do celular o que está
/// valendo e abre a tela já com isso. Salvar manda para todas.
class VentoinhaGlobalScreen extends StatefulWidget {
  final ControleVentoinhaGlobal? controle;

  const VentoinhaGlobalScreen({super.key, this.controle});

  @override
  State<VentoinhaGlobalScreen> createState() => _VentoinhaGlobalScreenState();
}

class _VentoinhaGlobalScreenState extends State<VentoinhaGlobalScreen> {
  late final ControleVentoinhaGlobal _controle =
      widget.controle ?? ControleVentoinhaGlobal();
  List<EstadoVentoinhaEstufa>? _estados;

  @override
  void initState() {
    super.initState();
    _controle.consultar().then((estados) {
      if (mounted) setState(() => _estados = estados);
    });
  }

  @override
  Widget build(BuildContext context) {
    final estados = _estados;
    if (estados == null) {
      return Scaffold(
        backgroundColor: Cores.fundo,
        appBar: AppBar(
          backgroundColor: Cores.barra,
          foregroundColor: Cores.texto,
          title: const Text('Ventoinha'),
        ),
        body: Center(
          child: Column(
            mainAxisSize: MainAxisSize.min,
            children: [
              const CircularProgressIndicator(),
              const SizedBox(height: 12),
              Text(
                'Conferindo as estufas...',
                style: TextStyle(color: Cores.texto60),
              ),
            ],
          ),
        ),
      );
    }

    // Abre com o que a primeira estufa com a opção relata: na prática todas
    // ficam iguais, porque esta tela manda para todas.
    EstadoVentoinhaEstufa? referencia;
    for (final e in estados) {
      if (e.atual != null) {
        referencia = e;
        break;
      }
    }
    final comOpcao = estados.where((e) => e.atual != null).length;
    final semOpcao = estados.where((e) => e.semOpcao).length;
    final semResposta = estados.where((e) => !e.respondeu).length;
    final diferentes = estados
        .where((e) => e.atual != null && e.atual != referencia?.atual)
        .isNotEmpty;

    final linhas = <String>[
      // "Vale para as N estufas..." saiu em 21/12/2026, a pedido do produtor:
      // a tela abre pelas Configuracoes gerais, que ja dizem isso. Ficam so
      // as linhas que avisam de excecao.
      if (estados.isEmpty) 'Nenhuma estufa cadastrada neste celular.',
      if (semOpcao > 0)
        '$semOpcao com firmware antigo, sem essa opção (ficam de fora).',
      if (semResposta > 0)
        '$semResposta sem resposta agora (ficam de fora desta vez).',
      if (diferentes)
        'Hoje elas estão diferentes; mostrando a de "${referencia!.nome}".',
    ];

    return ConfigVentoinhaScreen(
      descricao: linhas.join('\n'),
      atual: referencia?.atual ?? ConfigVentoinha.fabrica,
      padrao: referencia?.padrao ?? ConfigVentoinha.fabrica,
      aoSalvar: (escolha) async {
        if (comOpcao == 0) {
          mostrarAvisoTopo(
            context,
            'Nenhuma estufa respondeu com essa opção. Confira a conexão ou '
            'grave o firmware novo.',
          );
          return false;
        }
        final resultado = await _controle.aplicar(escolha, estados);
        if (!context.mounted) return false;
        mostrarAvisoTopo(context, resultado.mensagem);
        return resultado.enviadas > 0;
      },
    );
  }
}
