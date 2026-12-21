import 'dart:async';

import 'package:flutter/material.dart';

import '../../monitoramento/limites_ajuste.dart';
import 'package:intl/intl.dart';

import '../../../widgets/painel_controle.dart';
import '../models/agendamento_ajuste.dart';
import '../services/agendamento_service.dart';
import '../../../tema/cores.dart';
import '../../../widgets/aviso_topo.dart';

/// Agenda um ajuste para mais tarde e lista o que ja esta marcado.
///
/// O caso que originou a tela: o produtor quer o ajuste em 120 °F daqui duas
/// horas, e nessa hora nao vai estar por perto. Desde 21/12/2026 da tambem
/// para marcar o horario no relogio ("as 6 da manha"), alem dos atalhos.
class AgendamentosScreen extends StatefulWidget {
  final int idEstufa;
  final String nomeEstufa;
  final String? idHardware;
  final String? tokenAcesso;

  /// Ajustes vigentes: a tela abre com eles, e o produtor so anda a diferenca.
  final double temperaturaAtual;
  final double umidadeAtual;

  const AgendamentosScreen({
    super.key,
    required this.idEstufa,
    required this.nomeEstufa,
    required this.idHardware,
    required this.tokenAcesso,
    required this.temperaturaAtual,
    required this.umidadeAtual,
  });

  @override
  State<AgendamentosScreen> createState() => _AgendamentosScreenState();
}

class _AgendamentosScreenState extends State<AgendamentosScreen> {
  final _servico = AgendamentoService.instance;
  final _formato = DateFormat('dd/MM HH:mm');

  // Quanto tempo a partir de agora. Os atalhos continuam na frente: o produtor
  // costuma pensar em "daqui duas horas". Para "as 6 da manha" ha o horario
  // escolhido no relogio (_horario), que vence os atalhos enquanto estiver
  // marcado.
  static const List<int> _minutosAtalho = [30, 60, 120, 180, 360, 720];
  // Comeca sempre no primeiro atalho: a tela abre no mesmo estado toda vez, e o
  // menor prazo e o que menos surpreende se o produtor tocar em "Agendar" sem
  // reparar. Ligado a lista para nao desencontrar se os atalhos mudarem.
  int _minutos = _minutosAtalho.first;
  TimeOfDay? _horario;

  // So valor absoluto: "deixe em 120 F". A variacao relativa existiu aqui e saiu
  // por ser um segundo jeito de dizer a mesma coisa, com a desvantagem de o
  // produtor ter de fazer a conta de cabeca para saber onde vai parar.
  double _tempAbsoluta = 120;
  bool _mexerUmidade = false;
  double _umidAbsoluta = 40;

  bool _salvando = false;

  @override
  void initState() {
    super.initState();
    unawaited(_servico.carregar());
    // Abrir a tela e uma boa hora para tentar de novo: quem agendou sem sinal
    // costuma voltar aqui para conferir.
    unawaited(_servico.reenviarPendentes());
    // Comeca no ajuste que ja esta valendo: o produtor quase sempre quer mexer
    // a partir dali, entao ele so anda a diferenca em vez de montar o numero do
    // zero. Zero significa que a leitura ainda nao chegou - ai vale o padrao.
    if (widget.temperaturaAtual > 0) _tempAbsoluta = widget.temperaturaAtual;
    if (widget.umidadeAtual > 0) _umidAbsoluta = widget.umidadeAtual;
  }

  DateTime get _quando {
    final agora = DateTime.now();
    final horario = _horario;
    return horario == null
        ? agora.add(Duration(minutes: _minutos))
        : proximaOcorrencia(horario, agora);
  }

  Future<void> _escolherHorario() async {
    final sugestao = TimeOfDay.fromDateTime(
      DateTime.now().add(const Duration(hours: 1)),
    );
    final escolhido = await showTimePicker(
      context: context,
      initialTime: _horario ?? sugestao,
      helpText: 'Horário do ajuste',
      cancelText: 'Cancelar',
      confirmText: 'OK',
      // 24 h: "18:00" nao deixa duvida entre manha e tarde.
      builder: (context, filho) => MediaQuery(
        data: MediaQuery.of(context).copyWith(alwaysUse24HourFormat: true),
        child: filho!,
      ),
    );
    if (escolhido != null && mounted) setState(() => _horario = escolhido);
  }

  Future<void> _salvar() async {
    final idHw = widget.idHardware;
    setState(() => _salvando = true);
    final agendamento = await _servico.criar(
      idEstufa: widget.idEstufa,
      nomeEstufa: widget.nomeEstufa,
      idHardware: idHw,
      tokenAcesso: widget.tokenAcesso,
      quando: _quando,
      temperaturaMeta: _tempAbsoluta,
      umidadeMeta: _mexerUmidade ? _umidAbsoluta : null,
    );
    if (!mounted) return;
    setState(() => _salvando = false);

    // Honesto sobre o alcance: sem registro na nuvem o aviso sai na hora, mas o
    // ajuste nao muda sozinho com o app fechado.
    mostrarAvisoTopo(
      context,
      agendamento.registradoNaNuvem
          ? 'Agendado para ${_formato.format(agendamento.quando)}.'
          : 'Aviso agendado. Sem internet agora, o ajuste será registrado '
                'assim que o celular reconectar.',
      duracao: Duration(seconds: 4),
    );
  }

  Future<void> _cancelar(AgendamentoAjuste agendamento) async {
    await _servico.cancelar(agendamento, tokenAcesso: widget.tokenAcesso);
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      backgroundColor: Cores.fundo,
      appBar: AppBar(
        backgroundColor: Cores.barra,
        foregroundColor: Cores.texto,
        title: const Text('Agendar ajuste'),
      ),
      body: SafeArea(
        child: AnimatedBuilder(
          animation: _servico,
          builder: (context, _) {
            final marcados = _servico.daEstufa(widget.idEstufa);
            return ListView(
              padding: const EdgeInsets.fromLTRB(16, 16, 16, 28),
              children: [
                // Duas metades com exigencias diferentes, e o produtor precisa
                // saber qual e qual: o aviso e um alarme do proprio Android
                // (nao depende de rede), a troca do ajuste passa pela nuvem.
                Text(
                  'O aviso no celular chega na hora marcada mesmo sem '
                  'internet.\n\n'
                  'Já a troca do ajuste passa pela nuvem: se o celular não '
                  'conseguir registrar até a hora marcada, ou o aparelho ficar '
                  'sem internet, o ajuste pode não ser aplicado.',
                  style: TextStyle(
                    color: Cores.texto54,
                    fontSize: 13,
                    height: 1.3,
                  ),
                ),
                const SizedBox(height: 18),
                _cartaoQuando(),
                const SizedBox(height: 12),
                _cartaoOQue(),
                const SizedBox(height: 18),
                SizedBox(
                  width: double.infinity,
                  child: FilledButton.icon(
                    onPressed: _salvando ? null : () => unawaited(_salvar()),
                    icon: const Icon(Icons.alarm_add_rounded, size: 18),
                    label: Text(_salvando ? 'Agendando...' : 'Agendar'),
                    style: FilledButton.styleFrom(
                      padding: const EdgeInsets.symmetric(vertical: 12),
                    ),
                  ),
                ),
                if (marcados.isNotEmpty) ...[
                  const SizedBox(height: 26),
                  Text(
                    'JÁ AGENDADOS',
                    style: TextStyle(
                      color: Cores.texto54,
                      fontSize: 11,
                      fontWeight: FontWeight.bold,
                      letterSpacing: 0.8,
                    ),
                  ),
                  const SizedBox(height: 8),
                  for (final agendamento in marcados)
                    _linhaAgendado(agendamento),
                ],
              ],
            );
          },
        ),
      ),
    );
  }

  Widget _cartao({required String titulo, required Widget filho}) => Container(
    padding: const EdgeInsets.all(14),
    decoration: BoxDecoration(
      color: Cores.cartao,
      borderRadius: BorderRadius.circular(14),
      border: Border.all(color: Cores.texto10),
    ),
    child: Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Text(
          titulo,
          style: TextStyle(
            color: Cores.texto,
            fontWeight: FontWeight.bold,
            fontSize: 15,
          ),
        ),
        const SizedBox(height: 10),
        filho,
      ],
    ),
  );

  Widget _cartaoQuando() => _cartao(
    titulo: 'Quando',
    filho: Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Wrap(
          spacing: 8,
          runSpacing: 8,
          children: [
            for (final minutos in _minutosAtalho)
              ChoiceChip(
                label: Text(_rotuloMinutos(minutos)),
                selected: _horario == null && _minutos == minutos,
                onSelected: (_) => setState(() {
                  _minutos = minutos;
                  _horario = null;
                }),
              ),
            ChoiceChip(
              key: const Key('escolher-horario'),
              avatar: const Icon(Icons.schedule, size: 18),
              label: Text(
                _horario == null
                    ? 'Escolher horário'
                    : 'Às ${_horaMinuto(_horario!)}',
              ),
              selected: _horario != null,
              onSelected: (_) => unawaited(_escolherHorario()),
            ),
          ],
        ),
        const SizedBox(height: 10),
        Text(
          'Vai avisar ${descreverQuando(_quando, DateTime.now())}.',
          key: const Key('quando-agendamento'),
          style: TextStyle(color: Cores.texto38, fontSize: 12),
        ),
      ],
    ),
  );

  static String _horaMinuto(TimeOfDay h) =>
      '${h.hour.toString().padLeft(2, '0')}:${h.minute.toString().padLeft(2, '0')}';

  static String _rotuloMinutos(int minutos) {
    if (minutos < 60) return '$minutos min';
    final horas = minutos ~/ 60;
    return horas == 1 ? '1 hora' : '$horas horas';
  }

  Widget _cartaoOQue() => _cartao(
    titulo: 'O que ajustar',
    filho: Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Text(
          'O ajuste vai ficar exatamente neste valor abaixo.',
          style: TextStyle(color: Cores.texto38, fontSize: 12),
        ),
        const SizedBox(height: 8),
        _seletorNumero(
          rotulo: 'Temperatura (°F)',
          valor: _tempAbsoluta,
          // Mesmo teto do ajuste manual: agendar 180 seria agendar um valor
          // que o aparelho corta para 165 na hora de aplicar.
          minimo: ajusteTemperaturaMinimoF,
          maximo: ajusteTemperaturaMaximoF,
          aoMudar: (v) => setState(() => _tempAbsoluta = v),
        ),
        SwitchListTile(
          contentPadding: EdgeInsets.zero,
          dense: true,
          title: Text(
            'Ajustar umidade também',
            style: TextStyle(color: Cores.texto, fontSize: 14),
          ),
          value: _mexerUmidade,
          onChanged: (v) => setState(() => _mexerUmidade = v),
        ),
        if (_mexerUmidade)
          _seletorNumero(
            rotulo: 'Umidade (%)',
            valor: _umidAbsoluta,
            minimo: 0,
            maximo: 100,
            aoMudar: (v) => setState(() => _umidAbsoluta = v),
          ),
      ],
    ),
  );

  /// Mesmos botoes do painel de ajuste: seguram para andar depressa, um passo a
  /// cada 200 ms. O produtor ja conhece o gesto de la.
  Widget _seletorNumero({
    required String rotulo,
    required double valor,
    required double minimo,
    required double maximo,
    required ValueChanged<double> aoMudar,
  }) {
    return Padding(
      padding: const EdgeInsets.symmetric(vertical: 6),
      child: Row(
        children: [
          Expanded(
            child: Text(
              rotulo,
              style: TextStyle(color: Cores.texto70, fontSize: 13),
            ),
          ),
          // O limite e aplicado aqui, e nao desabilitando o botao: segurando, o
          // valor simplesmente para na borda em vez de o toque morrer no meio.
          BotaoContinuo(
            icon: Icons.remove,
            onAction: () => aoMudar((valor - 1).clamp(minimo, maximo)),
          ),
          SizedBox(
            width: 64,
            child: Text(
              valor.toStringAsFixed(0),
              textAlign: TextAlign.center,
              style: TextStyle(
                color: Cores.texto,
                fontSize: 20,
                fontWeight: FontWeight.bold,
              ),
            ),
          ),
          BotaoContinuo(
            icon: Icons.add,
            onAction: () => aoMudar((valor + 1).clamp(minimo, maximo)),
          ),
        ],
      ),
    );
  }

  Widget _linhaAgendado(AgendamentoAjuste agendamento) => Container(
    margin: const EdgeInsets.only(bottom: 8),
    padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 10),
    decoration: BoxDecoration(
      color: Cores.cartao,
      borderRadius: BorderRadius.circular(12),
      border: Border.all(color: Cores.texto10),
    ),
    child: Row(
      children: [
        Icon(Icons.schedule_rounded, color: Cores.texto38, size: 18),
        const SizedBox(width: 10),
        Expanded(
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Text(
                _formato.format(agendamento.quando),
                style: TextStyle(
                  color: Cores.texto,
                  fontSize: 14,
                  fontWeight: FontWeight.w600,
                ),
              ),
              Text(
                agendamento.descricao,
                style: TextStyle(color: Cores.texto54, fontSize: 12),
              ),
              if (!agendamento.registradoNaNuvem)
                const Text(
                  'Aguardando internet para registrar o ajuste.',
                  style: TextStyle(color: Colors.amberAccent, fontSize: 11),
                ),
            ],
          ),
        ),
        IconButton(
          onPressed: () => unawaited(_cancelar(agendamento)),
          icon: const Icon(Icons.close_rounded, color: Colors.redAccent),
          tooltip: 'Cancelar agendamento',
        ),
      ],
    ),
  );
}

/// A próxima vez que o relógio marca [horario] a partir de [agora]: hoje, se
/// ainda falta pelo menos um minuto; senão amanhã. "06:00" escolhido às 22h é
/// a manhã seguinte, que é o que o produtor quis dizer.
DateTime proximaOcorrencia(TimeOfDay horario, DateTime agora) {
  final hoje = DateTime(
    agora.year,
    agora.month,
    agora.day,
    horario.hour,
    horario.minute,
  );
  if (hoje.isAfter(agora.add(const Duration(minutes: 1)))) return hoje;
  return DateTime(
    agora.year,
    agora.month,
    agora.day + 1,
    horario.hour,
    horario.minute,
  );
}

/// "hoje às 16:13", "amanhã às 06:00" ou, mais longe, "em 23/12 às 08:00".
/// Dizer o dia evita a surpresa do horário que já passou virar amanhã.
String descreverQuando(DateTime quando, DateTime agora) {
  final hora = DateFormat('HH:mm').format(quando);
  final hoje = DateTime(agora.year, agora.month, agora.day);
  final dia = DateTime(quando.year, quando.month, quando.day);
  final dias = dia.difference(hoje).inDays;
  if (dias == 0) return 'hoje às $hora';
  if (dias == 1) return 'amanhã às $hora';
  return 'em ${DateFormat('dd/MM').format(quando)} às $hora';
}
