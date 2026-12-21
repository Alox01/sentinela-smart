import 'package:flutter/material.dart';

import '../features/hub/screens/conexao_local_screen.dart';
import '../features/notificacoes/screens/notificacoes_screen.dart';
import '../features/ventoinha/screens/ventoinha_global_screen.dart';
import '../tema/cores.dart';

/// Ajustes que valem para o app inteiro, e nao para uma estufa so: por isso
/// moram na engrenagem da tela de estufas.
class ConfiguracoesScreen extends StatelessWidget {
  const ConfiguracoesScreen({super.key});

  @override
  Widget build(BuildContext context) {
    final tema = ControleTema.instance;
    return Scaffold(
      backgroundColor: Cores.fundo,
      appBar: AppBar(
        backgroundColor: Cores.barra,
        foregroundColor: Cores.texto,
        title: const Text('Configurações'),
      ),
      body: ListenableBuilder(
        listenable: tema,
        builder: (context, _) => ListView(
          padding: const EdgeInsets.all(16),
          children: [
            // Em ordem alfabetica pelo titulo (pedido de 21/12/2026): o
            // produtor acha a opcao pelo nome, sem decorar a posicao.
            _Item(
              icone: Icons.router_outlined,
              titulo: 'Conexão local',
              subtitulo: 'Direto pelo Wi-Fi ou pelo Hub',
              aoTocar: () => Navigator.of(context).push(
                MaterialPageRoute(builder: (_) => const ConexaoLocalScreen()),
              ),
            ),
            Card(
              color: Cores.cartao,
              margin: const EdgeInsets.only(bottom: 10),
              child: SwitchListTile(
                secondary: Icon(
                  tema.escuro ? Icons.dark_mode_outlined : Icons.light_mode,
                  color: Cores.texto70,
                ),
                title: Text(
                  'Modo escuro',
                  style: TextStyle(
                    color: Cores.texto,
                    fontWeight: FontWeight.w600,
                  ),
                ),
                subtitle: Text(
                  tema.escuro ? 'Ligado' : 'Desligado (modo claro)',
                  style: TextStyle(color: Cores.texto60),
                ),
                value: tema.escuro,
                onChanged: (valor) => tema.definir(valor),
              ),
            ),
            _Item(
              icone: Icons.notifications_active_outlined,
              titulo: 'Notificações',
              subtitulo: 'Quais alarmes chegam e como tocam',
              aoTocar: () => Navigator.of(context).push(
                MaterialPageRoute(builder: (_) => const NotificacoesScreen()),
              ),
            ),
            _Item(
              icone: Icons.air,
              titulo: 'Ventoinha',
              subtitulo:
                  'Quando liga e desliga, e a recuperação, em todas '
                  'as estufas',
              aoTocar: () => Navigator.of(context).push(
                MaterialPageRoute(
                  builder: (_) => const VentoinhaGlobalScreen(),
                ),
              ),
            ),
          ],
        ),
      ),
    );
  }
}

class _Item extends StatelessWidget {
  final IconData icone;
  final String titulo;
  final String subtitulo;
  final VoidCallback aoTocar;

  const _Item({
    required this.icone,
    required this.titulo,
    required this.subtitulo,
    required this.aoTocar,
  });

  @override
  Widget build(BuildContext context) => Card(
    color: Cores.cartao,
    margin: const EdgeInsets.only(bottom: 10),
    child: ListTile(
      onTap: aoTocar,
      leading: Icon(icone, color: Cores.texto70),
      title: Text(
        titulo,
        style: TextStyle(color: Cores.texto, fontWeight: FontWeight.w600),
      ),
      subtitle: Text(subtitulo, style: TextStyle(color: Cores.texto60)),
      trailing: Icon(Icons.chevron_right, color: Cores.texto38),
    ),
  );
}
