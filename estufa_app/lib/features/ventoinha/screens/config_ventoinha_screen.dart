import 'package:flutter/material.dart';

import '../../../tema/cores.dart';
import '../models/config_ventoinha.dart';

/// Quando a ventoinha liga e desliga, e a recuperação após resfriamento forte.
///
/// Abre a partir do menu da estufa. Não fala com o aparelho sozinha: quem manda
/// é a tela de monitoramento (`aoSalvar`), pelo mesmo caminho dos outros
/// comandos (direto, Hub não, nuvem), com a mesma mensagem no topo.
class ConfigVentoinhaScreen extends StatefulWidget {
  final String nomeEstufa;
  final ConfigVentoinha atual;
  final ConfigVentoinha padrao;

  /// Só para o exemplo "liga em 109,5 e desliga em 110,5".
  final double temperaturaAjuste;

  /// Devolve `true` quando o comando saiu; aí a tela fecha.
  final Future<bool> Function(ConfigVentoinha nova) aoSalvar;

  const ConfigVentoinhaScreen({
    super.key,
    required this.nomeEstufa,
    required this.atual,
    required this.padrao,
    required this.temperaturaAjuste,
    required this.aoSalvar,
  });

  @override
  State<ConfigVentoinhaScreen> createState() => _ConfigVentoinhaScreenState();
}

class _ConfigVentoinhaScreenState extends State<ConfigVentoinhaScreen> {
  late ConfigVentoinha _escolha = widget.atual;
  bool _enviando = false;

  bool get _mudou => _escolha != widget.atual;
  bool get _ehPadrao => _escolha == widget.padrao;

  Future<void> _salvar() async {
    setState(() => _enviando = true);
    final ok = await widget.aoSalvar(_escolha);
    if (!mounted) return;
    setState(() => _enviando = false);
    if (ok) Navigator.of(context).pop();
  }

  @override
  Widget build(BuildContext context) {
    final ajuste = widget.temperaturaAjuste;
    final ligaEm = ajuste - _escolha.ligaAbaixo;
    final desligaEm = ajuste + _escolha.desligaAcima;
    return Scaffold(
      backgroundColor: Cores.fundo,
      appBar: AppBar(
        backgroundColor: Cores.barra,
        foregroundColor: Cores.texto,
        title: const Text('Ventoinha'),
      ),
      body: ListView(
        padding: const EdgeInsets.all(16),
        children: [
          Text(
            widget.nomeEstufa,
            style: TextStyle(color: Cores.texto54, fontSize: 13),
          ),
          const SizedBox(height: 12),
          Card(
            color: Cores.cartao,
            margin: const EdgeInsets.only(bottom: 12),
            child: Padding(
              padding: const EdgeInsets.fromLTRB(16, 14, 16, 14),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  Text(
                    'Controle automático',
                    style: TextStyle(
                      color: Cores.texto,
                      fontWeight: FontWeight.w600,
                      fontSize: 16,
                    ),
                  ),
                  const SizedBox(height: 4),
                  Text(
                    'Com o ajuste em ${formatarGraus(ajuste)} °F, liga em '
                    '${formatarGraus(ligaEm)} °F e desliga em '
                    '${formatarGraus(desligaEm)} °F.',
                    key: const Key('exemplo-ventoinha'),
                    style: TextStyle(color: Cores.texto60, fontSize: 13),
                  ),
                  const SizedBox(height: 12),
                  _SeletorGraus(
                    rotulo: 'Liga quando cair',
                    sufixo: 'abaixo do ajuste',
                    valor: _escolha.ligaAbaixo,
                    minimo: ConfigVentoinha.ligaMinimo,
                    maximo: ConfigVentoinha.maximo,
                    chave: 'liga',
                    aoMudar: (v) => setState(
                      () => _escolha = _escolha.copiar(ligaAbaixo: v),
                    ),
                  ),
                  const SizedBox(height: 8),
                  _SeletorGraus(
                    rotulo: 'Desliga quando passar',
                    sufixo: 'acima do ajuste',
                    valor: _escolha.desligaAcima,
                    minimo: 0,
                    maximo: ConfigVentoinha.maximo,
                    chave: 'desliga',
                    aoMudar: (v) => setState(
                      () => _escolha = _escolha.copiar(desligaAcima: v),
                    ),
                  ),
                  if (_escolha.folga < ConfigVentoinha.folgaConfortavel) ...[
                    const SizedBox(height: 10),
                    Row(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: [
                        const Icon(
                          Icons.warning_amber_rounded,
                          color: Colors.orangeAccent,
                          size: 18,
                        ),
                        const SizedBox(width: 6),
                        Expanded(
                          child: Text(
                            'Folga pequena entre ligar e desligar: a ventoinha '
                            'liga e desliga mais vezes, e o relé gasta mais.',
                            key: const Key('aviso-folga'),
                            style: const TextStyle(
                              color: Colors.orangeAccent,
                              fontSize: 12,
                            ),
                          ),
                        ),
                      ],
                    ),
                  ],
                ],
              ),
            ),
          ),
          Card(
            color: Cores.cartao,
            margin: const EdgeInsets.only(bottom: 12),
            child: SwitchListTile(
              key: const Key('chave-recuperacao'),
              isThreeLine: true,
              value: _escolha.recuperacao,
              onChanged: (v) =>
                  setState(() => _escolha = _escolha.copiar(recuperacao: v)),
              title: Text(
                'Recuperação após resfriamento forte',
                style: TextStyle(
                  color: Cores.texto,
                  fontWeight: FontWeight.w600,
                ),
              ),
              subtitle: Text(
                _escolha.recuperacao
                    ? 'Se a estufa cair 20 °F abaixo do ajuste, alterna 5 min '
                          'ligada e 2 min parada até voltar perto do ajuste.'
                    : 'Desligada: mesmo muito fria, a ventoinha segue só o '
                          'controle automático acima.',
                style: TextStyle(color: Cores.texto60, fontSize: 13),
              ),
            ),
          ),
          Text(
            'Fica gravado no aparelho e vale também sem internet. Pelo Hub '
            'essa opção não é enviada: use o Wi-Fi da estufa ou a nuvem.',
            style: TextStyle(color: Cores.texto38, fontSize: 12),
          ),
          const SizedBox(height: 20),
          Row(
            children: [
              Expanded(
                child: OutlinedButton.icon(
                  key: const Key('botao-padrao'),
                  onPressed: _ehPadrao || _enviando
                      ? null
                      : () => setState(() => _escolha = widget.padrao),
                  icon: const Icon(Icons.restart_alt),
                  label: const Text('Padrão'),
                ),
              ),
              const SizedBox(width: 12),
              Expanded(
                child: FilledButton.icon(
                  key: const Key('botao-salvar'),
                  onPressed: !_mudou || _enviando ? null : _salvar,
                  icon: _enviando
                      ? const SizedBox(
                          width: 16,
                          height: 16,
                          child: CircularProgressIndicator(strokeWidth: 2),
                        )
                      : const Icon(Icons.check),
                  label: const Text('Salvar'),
                ),
              ),
            ],
          ),
          const SizedBox(height: 8),
          Text(
            'Padrão: liga ${formatarGraus(widget.padrao.ligaAbaixo)} °F abaixo, '
            'desliga ${formatarGraus(widget.padrao.desligaAcima)} °F acima, '
            'recuperação ${widget.padrao.recuperacao ? 'ligada' : 'desligada'}.',
            style: TextStyle(color: Cores.texto38, fontSize: 12),
          ),
        ],
      ),
    );
  }
}

/// − valor + em passos de 0,5 °F. Botões em vez de campo livre: no celular,
/// com a mão suja, é o que dá para acertar.
class _SeletorGraus extends StatelessWidget {
  final String rotulo;
  final String sufixo;
  final double valor;
  final double minimo;
  final double maximo;
  final String chave;
  final ValueChanged<double> aoMudar;

  const _SeletorGraus({
    required this.rotulo,
    required this.sufixo,
    required this.valor,
    required this.minimo,
    required this.maximo,
    required this.chave,
    required this.aoMudar,
  });

  @override
  Widget build(BuildContext context) {
    return Row(
      children: [
        Expanded(
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Text(rotulo, style: TextStyle(color: Cores.texto)),
              Text(
                sufixo,
                style: TextStyle(color: Cores.texto38, fontSize: 12),
              ),
            ],
          ),
        ),
        IconButton(
          key: Key('menos-$chave'),
          onPressed: valor - ConfigVentoinha.passo < minimo - 0.001
              ? null
              : () => aoMudar(valor - ConfigVentoinha.passo),
          icon: const Icon(Icons.remove_circle_outline),
          color: Cores.texto70,
        ),
        SizedBox(
          width: 64,
          child: Text(
            '${formatarGraus(valor)} °F',
            key: Key('valor-$chave'),
            textAlign: TextAlign.center,
            style: TextStyle(
              color: Cores.texto,
              fontSize: 16,
              fontWeight: FontWeight.w600,
            ),
          ),
        ),
        IconButton(
          key: Key('mais-$chave'),
          onPressed: valor + ConfigVentoinha.passo > maximo + 0.001
              ? null
              : () => aoMudar(valor + ConfigVentoinha.passo),
          icon: const Icon(Icons.add_circle_outline),
          color: Cores.texto70,
        ),
      ],
    );
  }
}
