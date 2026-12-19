import 'package:flutter/material.dart';

import '../../notificacoes/services/monitor_local_service.dart';
import '../services/modo_conexao_local.dart';

/// Por onde o app procura as estufas na rede local. Fica na tela inicial, ao
/// lado de Notificacoes, porque vale para todas as estufas: o Hub atende a
/// propriedade inteira.
class ConexaoLocalScreen extends StatelessWidget {
  const ConexaoLocalScreen({super.key});

  Future<void> _escolher(ModoConexaoLocal modo) async {
    await PreferenciaConexaoLocal.instance.definir(modo);
    // O monitor local (alarmes com a tela apagada) segue a mesma escolha.
    final monitor = MonitorLocalService.instance;
    if (monitor.ativo) await monitor.sincronizarEstufas();
  }

  @override
  Widget build(BuildContext context) {
    final preferencia = PreferenciaConexaoLocal.instance;
    return Scaffold(
      backgroundColor: const Color(0xFF0E1012),
      appBar: AppBar(
        backgroundColor: const Color(0xFF17191D),
        foregroundColor: Colors.white,
        title: const Text('Conexão local'),
      ),
      body: ListenableBuilder(
        listenable: preferencia,
        builder: (context, _) => ListView(
          padding: const EdgeInsets.all(16),
          children: [
            const Text(
              'Por onde o app procura as estufas quando você está na '
              'propriedade. Vale para todas as estufas.',
              style: TextStyle(color: Colors.white70, fontSize: 14),
            ),
            const SizedBox(height: 16),
            for (final modo in ModoConexaoLocal.values)
              Card(
                color: const Color(0xFF1C1C1E),
                margin: const EdgeInsets.only(bottom: 10),
                child: ListTile(
                  onTap: () => _escolher(modo),
                  leading: Icon(
                    preferencia.modo == modo
                        ? Icons.radio_button_checked
                        : Icons.radio_button_unchecked,
                    color: preferencia.modo == modo
                        ? Colors.greenAccent
                        : Colors.white38,
                  ),
                  title: Text(
                    modo == ModoConexaoLocal.automatico
                        ? '${modo.titulo} (recomendado)'
                        : modo.titulo,
                    style: const TextStyle(
                      color: Colors.white,
                      fontWeight: FontWeight.w600,
                    ),
                  ),
                  subtitle: Text(
                    modo.descricao,
                    style: const TextStyle(color: Colors.white60),
                  ),
                ),
              ),
            const SizedBox(height: 8),
            const Text(
              'Se o caminho escolhido não responder, o app tenta o outro e, '
              'por último, a nuvem. Assim, um Hub desligado não deixa você '
              'sem aviso.',
              style: TextStyle(color: Colors.white54, fontSize: 13),
            ),
          ],
        ),
      ),
    );
  }
}
