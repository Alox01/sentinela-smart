import 'package:flutter/material.dart';

class TabelasCuraScreen extends StatelessWidget {
  const TabelasCuraScreen({super.key});

  static const _tabelas = [
    _TabelaCura(
      titulo: 'Folha solta e grampo',
      medida: 'Bulbo úmido',
      asset: 'assets/tabelas_cura/folha_solta_bulbo_umido.png',
    ),
    _TabelaCura(
      titulo: 'Ar forçado recirculador',
      medida: 'Umidade relativa',
      asset: 'assets/tabelas_cura/ar_forcado_umidade_relativa.png',
    ),
    _TabelaCura(
      titulo: 'Folha solta e grampo',
      medida: 'Umidade relativa',
      asset: 'assets/tabelas_cura/folha_solta_umidade_relativa.png',
    ),
  ];

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      backgroundColor: const Color(0xFF0E1012),
      appBar: AppBar(
        backgroundColor: const Color(0xFF17191D),
        foregroundColor: Colors.white,
        title: const Text('Tabelas de cura'),
      ),
      body: SafeArea(
        child: ListView(
          padding: const EdgeInsets.fromLTRB(16, 18, 16, 28),
          children: [
            const Text(
              'Escolha o tipo de estufa e a forma de medir a umidade.',
              style: TextStyle(color: Colors.white70, fontSize: 14),
            ),
            const SizedBox(height: 6),
            const _AvisoReferencia(),
            const SizedBox(height: 18),
            for (final tabela in _tabelas) ...[
              _CartaoTabelaCura(tabela: tabela),
              const SizedBox(height: 14),
            ],
          ],
        ),
      ),
    );
  }
}

class _CartaoTabelaCura extends StatelessWidget {
  final _TabelaCura tabela;

  const _CartaoTabelaCura({required this.tabela});

  @override
  Widget build(BuildContext context) {
    return Material(
      color: const Color(0xFF1C1C1E),
      borderRadius: BorderRadius.circular(16),
      clipBehavior: Clip.antiAlias,
      child: InkWell(
        onTap: () => Navigator.of(context).push(
          MaterialPageRoute(
            builder: (_) => _VisualizarTabelaCuraScreen(tabela: tabela),
          ),
        ),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            AspectRatio(
              aspectRatio: 4 / 3,
              child: Image.asset(
                tabela.asset,
                fit: BoxFit.cover,
                alignment: Alignment.topCenter,
              ),
            ),
            Padding(
              padding: const EdgeInsets.fromLTRB(16, 14, 12, 14),
              child: Row(
                children: [
                  const Icon(Icons.table_chart_outlined, color: Colors.white70),
                  const SizedBox(width: 12),
                  Expanded(
                    child: Column(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: [
                        Text(
                          tabela.titulo,
                          style: const TextStyle(
                            color: Colors.white,
                            fontSize: 15,
                            fontWeight: FontWeight.w700,
                          ),
                        ),
                        const SizedBox(height: 3),
                        Text(
                          tabela.medida,
                          style: const TextStyle(
                            color: Colors.white54,
                            fontSize: 12,
                          ),
                        ),
                      ],
                    ),
                  ),
                  const Icon(Icons.zoom_in_rounded, color: Colors.white38),
                ],
              ),
            ),
          ],
        ),
      ),
    );
  }
}

class _AvisoReferencia extends StatelessWidget {
  const _AvisoReferencia();

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.all(12),
      decoration: BoxDecoration(
        color: const Color(0xFF242117),
        border: Border.all(color: const Color(0xFF6A5926)),
        borderRadius: BorderRadius.circular(10),
      ),
      child: const Row(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Icon(Icons.info_outline, color: Color(0xFFFFD66B), size: 19),
          SizedBox(width: 9),
          Expanded(
            child: Text(
              'Material de apoio — fonte visual: JTI. Os valores não '
              'substituem a avaliação das folhas, das condições da estufa '
              'e a orientação técnica. Não siga a tabela de forma automática.',
              style: TextStyle(
                color: Color(0xFFFFE6A5),
                fontSize: 12,
                height: 1.4,
              ),
            ),
          ),
        ],
      ),
    );
  }
}

class _VisualizarTabelaCuraScreen extends StatelessWidget {
  final _TabelaCura tabela;

  const _VisualizarTabelaCuraScreen({required this.tabela});

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      backgroundColor: Colors.black,
      appBar: AppBar(
        backgroundColor: const Color(0xFF17191D),
        foregroundColor: Colors.white,
        title: Text(tabela.titulo),
      ),
      body: SafeArea(
        child: Column(
          children: [
            Padding(
              padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 8),
              child: Row(
                mainAxisAlignment: MainAxisAlignment.center,
                children: [
                  const Icon(
                    Icons.pinch_rounded,
                    color: Colors.white54,
                    size: 18,
                  ),
                  const SizedBox(width: 7),
                  Text(
                    '${tabela.medida} · amplie com dois dedos',
                    style: const TextStyle(color: Colors.white54, fontSize: 12),
                  ),
                ],
              ),
            ),
            Expanded(
              child: InteractiveViewer(
                minScale: 0.8,
                maxScale: 6,
                boundaryMargin: const EdgeInsets.all(80),
                child: Center(
                  child: Image.asset(tabela.asset, fit: BoxFit.contain),
                ),
              ),
            ),
          ],
        ),
      ),
    );
  }
}

class _TabelaCura {
  final String titulo;
  final String medida;
  final String asset;

  const _TabelaCura({
    required this.titulo,
    required this.medida,
    required this.asset,
  });
}
