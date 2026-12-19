import 'package:flutter/material.dart';
import '../../../tema/cores.dart';

class AdicionarEstufaCard extends StatelessWidget {
  final VoidCallback onTap;

  const AdicionarEstufaCard({super.key, required this.onTap});

  @override
  Widget build(BuildContext context) {
    return MouseRegion(
      cursor: SystemMouseCursors.click,
      child: GestureDetector(
        onTap: onTap,
        child: Container(
          decoration: BoxDecoration(
            color: Cores.rebaixado,
            borderRadius: BorderRadius.circular(16),
            border: Border.all(color: Cores.texto12, style: BorderStyle.solid),
          ),
          child: Column(
            mainAxisAlignment: MainAxisAlignment.center,
            children: [
              Container(
                padding: const EdgeInsets.all(12),
                decoration: BoxDecoration(
                  shape: BoxShape.circle,
                  color: Cores.texto.withValues(alpha: 0.05),
                ),
                child: Icon(Icons.add, color: Cores.texto54, size: 24),
              ),
              const SizedBox(height: 8),
              Text(
                'Nova Estufa',
                style: TextStyle(color: Cores.texto38, fontSize: 11),
              ),
            ],
          ),
        ),
      ),
    );
  }
}
