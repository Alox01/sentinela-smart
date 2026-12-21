import 'package:flutter/material.dart';

import '../../../tema/cores.dart';
import '../models/config_ventoinha.dart';

/// Quando a ventoinha liga e desliga, e a recuperação após resfriamento forte.
///
/// Vale para todas as estufas do celular (abre pelas Configurações). Não fala
/// com os aparelhos sozinha: quem manda é `aoSalvar`.
class ConfigVentoinhaScreen extends StatefulWidget {
  /// Abaixo do título: para quem vai, e o que fica de fora.
  final String descricao;
  final ConfigVentoinha atual;

  /// Só para mostrar ao lado do botão Padrão. Quem decide o padrão de verdade
  /// é cada aparelho (ver [aoSalvar]).
  final ConfigVentoinha padrao;

  /// Só para o exemplo "liga em 109,5 e desliga em 110,5".
  final double temperaturaAjuste;

  /// `null` = o produtor tocou em Padrão e não mexeu mais: cada aparelho volta
  /// ao padrão da versão dele. Devolve `true` para a tela fechar.
  final Future<bool> Function(ConfigVentoinha? escolha) aoSalvar;

  const ConfigVentoinhaScreen({
    super.key,
    required this.descricao,
    required this.atual,
    required this.padrao,
    this.temperaturaAjuste = 110,
    required this.aoSalvar,
  });

  @override
  State<ConfigVentoinhaScreen> createState() => _ConfigVentoinhaScreenState();
}

class _ConfigVentoinhaScreenState extends State<ConfigVentoinhaScreen> {
  late ConfigVentoinha _escolha = widget.atual;
  bool _usarPadrao = false;
  bool _enviando = false;

  bool get _mudou => _usarPadrao || _escolha != widget.atual;

  void _mudar(ConfigVentoinha nova) => setState(() {
    _escolha = nova;
    _usarPadrao = false;
  });

  Future<void> _salvar() async {
    setState(() => _enviando = true);
    final ok = await widget.aoSalvar(_usarPadrao ? null : _escolha);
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
          // Vazia no caso comum: so aparece quando ha excecao a avisar.
          if (widget.descricao.isNotEmpty) ...[
            Text(
              widget.descricao,
              key: const Key('descricao-ventoinha'),
              style: TextStyle(color: Cores.texto54, fontSize: 13),
            ),
            const SizedBox(height: 12),
          ],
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
                    'Exemplo: com o ajuste em ${formatarGraus(ajuste)} °F, liga em '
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
                    aoMudar: (v) => _mudar(_escolha.copiar(ligaAbaixo: v)),
                  ),
                  const SizedBox(height: 8),
                  _SeletorGraus(
                    rotulo: 'Desliga quando passar',
                    sufixo: 'acima do ajuste',
                    valor: _escolha.desligaAcima,
                    minimo: 0,
                    maximo: ConfigVentoinha.maximo,
                    chave: 'desliga',
                    aoMudar: (v) => _mudar(_escolha.copiar(desligaAcima: v)),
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
              onChanged: (v) => _mudar(_escolha.copiar(recuperacao: v)),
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
            'Fica gravado em cada aparelho e vale também sem internet. Quem '
            'tiver acesso compartilhado a uma dessas estufas vê a mesma '
            'configuração. Pelo Hub essa opção não é enviada: use o Wi-Fi da '
            'estufa ou a nuvem.',
            style: TextStyle(color: Cores.texto38, fontSize: 12),
          ),
          const SizedBox(height: 20),
          Row(
            children: [
              Expanded(
                child: OutlinedButton.icon(
                  key: const Key('botao-padrao'),
                  onPressed: _usarPadrao || _enviando
                      ? null
                      : () => setState(() {
                          _escolha = widget.padrao;
                          _usarPadrao = true;
                        }),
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
            'Padrão: cada aparelho volta ao de fábrica da versão dele '
            '(normalmente liga 0,5 °F abaixo e desliga 0,5 °F acima, com '
            'recuperação ligada).',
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
