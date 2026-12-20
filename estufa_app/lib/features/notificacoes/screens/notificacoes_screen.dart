import '../../../escopo.dart';
import 'dart:async';

import 'package:flutter/foundation.dart';
import 'package:flutter/material.dart';

import '../models/preferencias_notificacao.dart';
import '../services/controle_buzzer_global.dart';
import '../services/preferencias_notificacao_service.dart';
import '../services/push_notification_service.dart';
import '../services/monitor_local_service.dart';
import '../../../tema/cores.dart';
import '../../../widgets/aviso_topo.dart';

/// Preferencias de notificacao (o que avisar / tocar) — globais, valem para
/// todas as estufas. O alarme fisico (buzzer de temperatura) tambem e global:
/// um so interruptor para todos os aparelhos. Para desligar so um, o produtor
/// segura o botao do buzzer no proprio aparelho.
class NotificacoesScreen extends StatefulWidget {
  const NotificacoesScreen({super.key});

  @override
  State<NotificacoesScreen> createState() => _NotificacoesScreenState();
}

class _NotificacoesScreenState extends State<NotificacoesScreen> {
  final _servico = PreferenciasNotificacaoService.instance;
  final _buzzer = ControleBuzzerGlobal.instance;
  final _monitorLocal = MonitorLocalService.instance;

  // O "Nao perturbe" so existe no Android; nas outras plataformas o cartao nem
  // aparece, em vez de mostrar um botao que nao faz nada.
  bool get _ehAndroid => defaultTargetPlatform == TargetPlatform.android;

  String _modoDeSom = 'normal';

  @override
  void initState() {
    super.initState();
    unawaited(_buzzer.carregar());
    if (_ehAndroid) {
      unawaited(_conferirModoDeSom());
      unawaited(_monitorLocal.atualizarBateria());
    }
  }

  Future<void> _conferirModoDeSom() async {
    final modo = await PushNotificationService.instance.modoDeSom();
    if (mounted) setState(() => _modoDeSom = modo);
  }

  /// Avisa que o celular esta mudo. E o estado mais perigoso para este app e o
  /// que se entra sem querer - baixando o volume, sobrando de uma reuniao -,
  /// entao dizer isso aqui vale mais do que uma legenda lida uma vez na
  /// instalacao.
  Widget _cartaoModoDeSom() {
    final silencioso = _modoDeSom == 'silencioso';
    return Container(
      margin: const EdgeInsets.only(bottom: 12),
      padding: const EdgeInsets.all(14),
      decoration: BoxDecoration(
        color: Colors.amber.withValues(alpha: 0.10),
        borderRadius: BorderRadius.circular(14),
        border: Border.all(color: Colors.amberAccent.withValues(alpha: 0.5)),
      ),
      child: Row(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          const Icon(
            Icons.volume_off_rounded,
            color: Colors.amberAccent,
            size: 20,
          ),
          const SizedBox(width: 10),
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text(
                  silencioso
                      ? 'Seu celular está no silencioso'
                      : 'Seu celular está no modo vibrar',
                  style: TextStyle(
                    color: Cores.texto,
                    fontWeight: FontWeight.bold,
                    fontSize: 14,
                  ),
                ),
                const SizedBox(height: 4),
                Text(
                  // Desde que os alarmes saem como categoria ALARME, o
                  // silencioso/vibrar nao os cala; so o volume de alarme.
                  'Os avisos com "Tocar" ligado tocam mesmo assim, no volume '
                  'de alarme do celular. Os outros chegam sem som.',
                  style: TextStyle(color: Cores.texto70, fontSize: 12),
                ),
              ],
            ),
          ),
        ],
      ),
    );
  }

  Future<void> _mudarBuzzer(bool ativo) async {
    // So confirma ao DESLIGAR: religar nao tem risco.
    if (!ativo) {
      final ok = await _confirmarDesligarBuzzer();
      if (ok != true) return;
    }
    // O proprio servico ja move o interruptor na hora (notifyListeners) e envia
    // em segundo plano. A intencao fica salva mesmo se nenhuma estufa estiver
    // alcancavel: as offline recebem ao reconectar.
    final alcancou = await _buzzer.definir(ativo);
    if (!mounted || alcancou || ativo) return;
    // Desligou e nenhuma respondeu agora: avisa que vale quando reconectarem
    // (sem desfazer — a intencao global continua valendo).
    mostrarAvisoTopo(
      context,
      'Aplicado. As estufas offline recebem ao reconectar.',
    );
  }

  Future<bool?> _confirmarDesligarBuzzer() {
    return showDialog<bool>(
      context: context,
      builder: (context) => AlertDialog(
        backgroundColor: Cores.cartao,
        title: Text(
          'Desligar o alarme dos aparelhos?',
          style: TextStyle(color: Cores.texto),
        ),
        content: Text(
          'Os aparelhos vão parar de tocar a sirene de temperatura nas estufas. '
          'O aviso de incêndio continua tocando sempre, e as notificações no '
          'celular também. Só a sirene de temperatura fica muda.',
          style: TextStyle(color: Cores.texto70),
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(context, false),
            child: const Text('Cancelar'),
          ),
          TextButton(
            onPressed: () => Navigator.pop(context, true),
            child: const Text(
              'Desligar',
              style: TextStyle(color: Colors.redAccent),
            ),
          ),
        ],
      ),
    );
  }

  Future<void> _mudar(
    EventoNotificacao evento,
    OpcaoEvento nova,
    bool desligandoNotificarIncendio,
  ) async {
    if (desligandoNotificarIncendio) {
      final confirma = await _confirmarDesligarIncendio();
      if (confirma != true) return;
    }
    await _servico.atualizar(_servico.preferencias.comEvento(evento, nova));
    if (_monitorLocal.ativo) await _monitorLocal.sincronizarEstufas();
  }

  Future<void> _mudarModo(ModoAvisos modo) async {
    if (modo == ModoAvisos.desligado) {
      final confirma = await showDialog<bool>(
        context: context,
        builder: (context) => AlertDialog(
          backgroundColor: Cores.cartao,
          title: Text(
            'Desligar todos os avisos?',
            style: TextStyle(color: Cores.texto),
          ),
          content: Text(
            'Nenhum aviso vai chegar no celular, nem o de incêndio, até você '
            'voltar para Normal. A sirene da estufa continua tocando.',
            style: TextStyle(color: Cores.texto70),
          ),
          actions: [
            TextButton(
              onPressed: () => Navigator.of(context).pop(false),
              child: const Text('Cancelar'),
            ),
            TextButton(
              onPressed: () => Navigator.of(context).pop(true),
              child: const Text(
                'Desligar',
                style: TextStyle(color: Colors.redAccent),
              ),
            ),
          ],
        ),
      );
      if (confirma != true) return;
    }
    await _servico.definirModo(modo);
    if (_monitorLocal.ativo) await _monitorLocal.sincronizarEstufas();
  }

  /// Chave geral, por cima das escolhas de cada aviso abaixo: um toque cala
  /// tudo sem desfazer o que o produtor escolheu evento por evento.
  Widget _cartaoModoAvisos() {
    final modo = _servico.modo;
    return Card(
      color: Cores.cartao,
      margin: const EdgeInsets.only(bottom: 12),
      child: Padding(
        padding: const EdgeInsets.all(14),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            Text(
              'Todos os avisos',
              style: TextStyle(
                color: Cores.texto,
                fontWeight: FontWeight.bold,
                fontSize: 15,
              ),
            ),
            const SizedBox(height: 10),
            // Icone EM CIMA do texto. Lado a lado, numa tela de celular comum
            // cada segmento ficava com ~110 px e as palavras quebravam no meio
            // ("Norma / l", "Silenci / oso").
            SegmentedButton<ModoAvisos>(
              showSelectedIcon: false,
              style: const ButtonStyle(
                padding: WidgetStatePropertyAll(
                  EdgeInsets.symmetric(horizontal: 4, vertical: 10),
                ),
              ),
              segments: const [
                ButtonSegment(
                  value: ModoAvisos.normal,
                  label: _RotuloModo(
                    Icons.notifications_active_outlined,
                    'Normal',
                  ),
                ),
                ButtonSegment(
                  value: ModoAvisos.silencioso,
                  label: _RotuloModo(
                    Icons.notifications_paused_outlined,
                    'Silencioso',
                  ),
                ),
                ButtonSegment(
                  value: ModoAvisos.desligado,
                  label: _RotuloModo(
                    Icons.notifications_off_outlined,
                    'Desligado',
                  ),
                ),
              ],
              selected: {modo},
              onSelectionChanged: (escolha) => _mudarModo(escolha.first),
            ),
            const SizedBox(height: 10),
            Text(
              switch (modo) {
                ModoAvisos.normal =>
                  'Para lugares onde o celular não pode tocar, como reunião, '
                      'igreja ou consulta. Silencioso: chega só a mensagem, '
                      'sem toque de alarme e sem som (vibra se o celular '
                      'estiver para vibrar). Desligado: não chega nada.',
                ModoAvisos.silencioso =>
                  'Os avisos chegam só com a mensagem, sem toque e sem som. '
                      'Lembre de voltar para Normal depois.',
                ModoAvisos.desligado =>
                  'Nenhum aviso chega no celular, nem o de incêndio. Lembre '
                      'de voltar para Normal depois.',
              },
              style: TextStyle(
                color: modo == ModoAvisos.normal
                    ? Cores.texto54
                    : Colors.amberAccent,
                fontSize: 12,
                height: 1.3,
              ),
            ),
          ],
        ),
      ),
    );
  }

  Future<bool?> _confirmarDesligarIncendio() {
    return showDialog<bool>(
      context: context,
      builder: (context) => AlertDialog(
        backgroundColor: Cores.cartao,
        title: Text(
          'Desligar aviso de incêndio?',
          style: TextStyle(color: Cores.texto),
        ),
        content: Text(
          'Você não será avisado no celular sobre princípios de incêndio. '
          'A sirene do próprio aparelho continua funcionando, mas o alerta '
          'remoto é importante — principalmente à noite. Tem certeza?',
          style: TextStyle(color: Cores.texto70),
        ),
        actions: [
          // Rotulos curtos de proposito: o AlertDialog empilha os botoes quando
          // eles nao cabem lado a lado. "Manter ligado" + "Desligar mesmo
          // assim" estouravam a linha e quebravam o padrao das outras telas.
          TextButton(
            onPressed: () => Navigator.pop(context, false),
            child: const Text('Cancelar'),
          ),
          TextButton(
            onPressed: () => Navigator.pop(context, true),
            child: const Text(
              'Desligar',
              style: TextStyle(color: Colors.redAccent),
            ),
          ),
        ],
      ),
    );
  }

  // Alarme fisico (buzzer de temperatura), global: vale para todas as estufas.
  // Fogo nunca e afetado. Para desligar so uma, o produtor segura o botao do
  // buzzer naquele aparelho.
  Widget _cartaoAlarmeAparelho() {
    return AnimatedBuilder(
      animation: _buzzer,
      builder: (context, _) => Container(
        margin: const EdgeInsets.only(bottom: 12),
        padding: const EdgeInsets.all(14),
        decoration: BoxDecoration(
          color: Cores.cartao,
          borderRadius: BorderRadius.circular(14),
          border: Border.all(color: Cores.texto10),
        ),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Row(
              children: [
                Icon(Icons.campaign_outlined, color: Cores.texto70, size: 20),
                SizedBox(width: 8),
                Expanded(
                  child: Text(
                    'Alarme dos aparelhos',
                    style: TextStyle(
                      color: Cores.texto,
                      fontWeight: FontWeight.bold,
                      fontSize: 15,
                    ),
                  ),
                ),
              ],
            ),
            const SizedBox(height: 2),
            Text(
              'Liga e desliga a sirene do alarme de temperatura em todos os '
              'aparelhos cadastrados no app. A sirene de aviso de incêndio '
              'ainda continua ligada.',
              style: TextStyle(color: Cores.texto38, fontSize: 12),
            ),
            SwitchListTile(
              contentPadding: EdgeInsets.zero,
              dense: true,
              title: Text(
                'Tocar nas estufas',
                style: TextStyle(color: Cores.texto, fontSize: 14),
              ),
              value: _buzzer.ativo,
              onChanged: _mudarBuzzer,
            ),
          ],
        ),
      ),
    );
  }

  Widget _cartaoMonitorLocal() {
    return AnimatedBuilder(
      animation: _monitorLocal,
      builder: (context, _) => Container(
        margin: const EdgeInsets.only(bottom: 12),
        padding: const EdgeInsets.all(14),
        decoration: BoxDecoration(
          color: Cores.cartao,
          borderRadius: BorderRadius.circular(14),
          border: Border.all(
            color: Colors.lightGreenAccent.withValues(alpha: 0.3),
          ),
        ),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            SwitchListTile(
              contentPadding: EdgeInsets.zero,
              secondary: const Icon(
                Icons.shield_outlined,
                color: Colors.lightGreenAccent,
              ),
              title: Text(
                'Monitoramento local em segundo plano',
                style: TextStyle(
                  color: Cores.texto,
                  fontWeight: FontWeight.bold,
                ),
              ),
              subtitle: Text(
                'Avisa incêndio, temperatura e perda de contato com a estufa, '
                'com a tela apagada e sem internet, direto do aparelho ou pelo '
                'Hub. Se você sair da propriedade, toque em "Estou fora da '
                'propriedade" no aviso de sem comunicação. Gasta mais bateria '
                'e o Android mantém uma notificação fixa enquanto estiver ativo.',
                style: TextStyle(color: Cores.texto54, fontSize: 12),
              ),
              value: _monitorLocal.ativo,
              onChanged: (valor) async {
                await _monitorLocal.definir(valor);
                if (!context.mounted) return;
                mostrarAvisoTopo(
                  context,
                  valor
                      ? 'Monitoramento local ativado.'
                      : 'Monitoramento local desativado.',
                );
              },
            ),
            if (_monitorLocal.ativo && !_monitorLocal.semOtimizacaoBateria)
              TextButton.icon(
                onPressed: () async {
                  await _monitorLocal.pedirSemOtimizacaoBateria();
                },
                icon: const Icon(
                  Icons.battery_alert,
                  color: Colors.orangeAccent,
                ),
                label: const Text(
                  'O Android pode desligar o monitor com a tela apagada. '
                  'Toque para liberar o Sentinela da economia de bateria.',
                  style: TextStyle(color: Colors.orangeAccent, fontSize: 12),
                ),
              ),
          ],
        ),
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      backgroundColor: Cores.fundo,
      appBar: AppBar(
        backgroundColor: Cores.barra,
        foregroundColor: Cores.texto,
        title: const Text('Notificações'),
      ),
      body: SafeArea(
        child: AnimatedBuilder(
          animation: _servico,
          builder: (context, _) {
            final prefs = _servico.preferencias;
            return ListView(
              padding: const EdgeInsets.fromLTRB(16, 16, 16, 28),
              children: [
                // Uma frase por linha: sao tres ideias independentes (o que
                // escolher, o alcance e a ressalva da internet), e emendadas
                // viravam um paragrafo que ninguem le ate o fim.
                Text(
                  'Escolha que tipo de notificação deseja no seu celular.\n\n'
                  'As notificações são para todas as estufas cadastradas.\n\n'
                  'Sem internet no celular, os avisos só chegam com o '
                  'monitoramento local ligado.',
                  style: TextStyle(
                    color: Cores.texto54,
                    fontSize: 13,
                    height: 1.3,
                  ),
                ),
                const SizedBox(height: 16),
                _cartaoModoAvisos(),
                if (_ehAndroid && _modoDeSom != 'normal') _cartaoModoDeSom(),
                if (_ehAndroid) _cartaoMonitorLocal(),
                // Sem o agendamento no escopo do TCC, o lembrete dele nunca
                // toca — e um interruptor para um aviso que nao existe so
                // confunde. Ver `escopo.dart`.
                for (final evento in EventoNotificacao.values.where(
                  (e) => !escopoTcc || e != EventoNotificacao.ajusteAgendado,
                ))
                  _CartaoEvento(
                    evento: evento,
                    opcao: prefs.opcao(evento),
                    aoMudar: (nova, desligandoIncendio) =>
                        _mudar(evento, nova, desligandoIncendio),
                  ),
                _cartaoAlarmeAparelho(),
                const SizedBox(height: 8),
                Container(
                  padding: const EdgeInsets.all(12),
                  decoration: BoxDecoration(
                    color: Cores.texto.withValues(alpha: 0.03),
                    borderRadius: BorderRadius.circular(12),
                    border: Border.all(color: Cores.texto10),
                  ),
                  child: Text(
                    'Com "Tocar" ligado, o aviso toca no volume de alarme do '
                    'celular, mesmo no silencioso ou no vibrar. Confira se o '
                    'volume de alarme não está no zero.\n\n'
                    'A sirene da estufa toca de qualquer jeito, independente '
                    'do celular.',
                    style: TextStyle(color: Cores.texto38, fontSize: 12),
                  ),
                ),
              ],
            );
          },
        ),
      ),
    );
  }
}

class _CartaoEvento extends StatelessWidget {
  final EventoNotificacao evento;
  final OpcaoEvento opcao;
  // (nova opcao, estaDesligandoNotificarIncendio)
  final void Function(OpcaoEvento, bool) aoMudar;

  const _CartaoEvento({
    required this.evento,
    required this.opcao,
    required this.aoMudar,
  });

  @override
  Widget build(BuildContext context) {
    return Container(
      margin: const EdgeInsets.only(bottom: 12),
      padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 8),
      decoration: BoxDecoration(
        color: Cores.cartao,
        borderRadius: BorderRadius.circular(14),
        border: Border.all(color: Cores.texto10),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          const SizedBox(height: 6),
          Row(
            children: [
              Expanded(
                child: Text(
                  evento.titulo,
                  style: TextStyle(
                    color: Cores.texto,
                    fontWeight: FontWeight.bold,
                    fontSize: 15,
                  ),
                ),
              ),
            ],
          ),
          const SizedBox(height: 2),
          Text(
            evento.descricao,
            style: TextStyle(color: Cores.texto38, fontSize: 12),
          ),
          const SizedBox(height: 4),
          SwitchListTile(
            contentPadding: EdgeInsets.zero,
            dense: true,
            title: Text(
              'Notificar',
              style: TextStyle(color: Cores.texto, fontSize: 14),
            ),
            value: opcao.notificar,
            onChanged: (v) {
              // Desligar "notificar" tambem tira o tocar/vibrar: sem mensagem
              // nao ha o que tocar.
              final nova = v
                  ? opcao.copyWith(notificar: true)
                  : const OpcaoEvento(notificar: false, tocarVibrar: false);
              aoMudar(nova, evento.critico && !v);
            },
          ),
          SwitchListTile(
            contentPadding: EdgeInsets.zero,
            dense: true,
            title: Text(
              'Tocar',
              style: TextStyle(color: Cores.texto, fontSize: 14),
            ),
            // O rotulo era "Tocar / vibrar", o que sugeria mexer no bipe e na
            // vibracao comuns - esses seguem a configuracao do celular. Este
            // interruptor faz outra coisa: decide se o aviso toca como ALARME.
            subtitle: Text(
              'Toca como alarme de aviso',
              style: TextStyle(color: Cores.texto38, fontSize: 12),
            ),
            // So faz sentido tocar se for notificar.
            value: opcao.tocarVibrar && opcao.notificar,
            onChanged: opcao.notificar
                ? (v) => aoMudar(opcao.copyWith(tocarVibrar: v), false)
                : null,
          ),
          const SizedBox(height: 4),
        ],
      ),
    );
  }
}

/// Icone em cima, palavra embaixo e numa linha so: se ainda faltar espaco
/// (fonte do celular aumentada), a palavra encolhe em vez de quebrar.
class _RotuloModo extends StatelessWidget {
  final IconData icone;
  final String texto;

  const _RotuloModo(this.icone, this.texto);

  @override
  Widget build(BuildContext context) {
    return Column(
      mainAxisSize: MainAxisSize.min,
      children: [
        Icon(icone, size: 20),
        const SizedBox(height: 4),
        FittedBox(
          fit: BoxFit.scaleDown,
          child: Text(texto, maxLines: 1, softWrap: false),
        ),
      ],
    );
  }
}
