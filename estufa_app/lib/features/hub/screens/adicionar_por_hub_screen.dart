import 'dart:convert';

import 'package:flutter/material.dart';
import 'package:http/http.dart' as http;

class EstufaEncontradaNoHub {
  final String nome;
  final String enderecoHub;
  final String idHardware;

  const EstufaEncontradaNoHub({
    required this.nome,
    required this.enderecoHub,
    required this.idHardware,
  });
}

class AdicionarPorHubScreen extends StatefulWidget {
  const AdicionarPorHubScreen({super.key});

  @override
  State<AdicionarPorHubScreen> createState() => _AdicionarPorHubScreenState();
}

class _AdicionarPorHubScreenState extends State<AdicionarPorHubScreen> {
  final _endereco = TextEditingController(text: 'sentinela-hub.local');
  bool _buscando = false;
  String? _erro;
  List<Map<String, dynamic>> _estufas = const [];

  @override
  void dispose() {
    _endereco.dispose();
    super.dispose();
  }

  String _normalizar(String valor) {
    var resultado = valor.trim();
    if (!resultado.startsWith('http://') && !resultado.startsWith('https://')) {
      resultado = 'http://$resultado';
    }
    return resultado.replaceFirst(RegExp(r'/+$'), '');
  }

  Future<void> _procurar() async {
    final base = _normalizar(_endereco.text);
    setState(() {
      _buscando = true;
      _erro = null;
      _estufas = const [];
    });
    try {
      final resposta = await http
          .get(Uri.parse('$base/estufas'))
          .timeout(const Duration(seconds: 6));
      if (resposta.statusCode != 200) {
        throw Exception('O hub respondeu ${resposta.statusCode}.');
      }
      final corpo = jsonDecode(resposta.body);
      final lista = corpo is Map ? corpo['estufas'] : null;
      if (lista is! List) throw const FormatException('Resposta inválida.');
      if (!mounted) return;
      setState(() {
        _estufas = lista.whereType<Map>().map((item) {
          return item.map((chave, valor) => MapEntry('$chave', valor));
        }).toList();
      });
    } catch (_) {
      if (!mounted) return;
      setState(() {
        _erro =
            'Não encontrei o Sentinela Hub. Confirme se o celular está na '
            'mesma rede ou conectado à rede Sentinela-Hub.';
      });
    } finally {
      if (mounted) setState(() => _buscando = false);
    }
  }

  void _selecionar(Map<String, dynamic> item) {
    final id = item['idHardware']?.toString() ?? '';
    if (id.isEmpty) return;
    final base = _normalizar(_endereco.text);
    Navigator.of(context).pop(
      EstufaEncontradaNoHub(
        nome: item['nome']?.toString() ?? 'Estufa pelo hub',
        enderecoHub: base,
        idHardware: id,
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      backgroundColor: const Color(0xFF0E1012),
      appBar: AppBar(
        backgroundColor: const Color(0xFF17191D),
        foregroundColor: Colors.white,
        title: const Text('Adicionar pelo hub'),
      ),
      body: ListView(
        padding: const EdgeInsets.all(20),
        children: [
          const Text(
            'Encontre as estufas que já estão conversando com o LilyGO.',
            style: TextStyle(color: Colors.white70, fontSize: 16),
          ),
          const SizedBox(height: 18),
          TextField(
            controller: _endereco,
            style: const TextStyle(color: Colors.white),
            decoration: const InputDecoration(
              labelText: 'Endereço do Sentinela Hub',
              hintText: 'sentinela-hub.local ou 192.168.4.1',
            ),
          ),
          const SizedBox(height: 12),
          FilledButton.icon(
            onPressed: _buscando ? null : _procurar,
            icon: _buscando
                ? const SizedBox.square(
                    dimension: 18,
                    child: CircularProgressIndicator(strokeWidth: 2),
                  )
                : const Icon(Icons.radar_rounded),
            label: Text(_buscando ? 'Procurando...' : 'Procurar estufas'),
          ),
          if (_erro != null) ...[
            const SizedBox(height: 16),
            Text(_erro!, style: const TextStyle(color: Colors.orangeAccent)),
          ],
          if (!_buscando && _erro == null && _estufas.isEmpty) ...[
            const SizedBox(height: 20),
            const Text(
              'Ligue o modo de pareamento no aparelho e aguarde ele aparecer '
              'no hub. Esta primeira versão lista aparelhos já encontrados.',
              style: TextStyle(color: Colors.white38, height: 1.4),
            ),
          ],
          for (final estufa in _estufas) ...[
            const SizedBox(height: 12),
            Card(
              color: const Color(0xFF1C1C1E),
              child: ListTile(
                leading: Icon(
                  estufa['online'] == true
                      ? Icons.sensors_rounded
                      : Icons.sensors_off_rounded,
                  color: estufa['online'] == true
                      ? Colors.lightGreenAccent
                      : Colors.white38,
                ),
                title: Text(
                  estufa['nome']?.toString() ?? 'Estufa',
                  style: const TextStyle(color: Colors.white),
                ),
                subtitle: Text(
                  '${estufa['idHardware'] ?? ''}\n'
                  '${estufa['online'] == true ? 'Com sinal' : 'Sem sinal'}',
                  style: const TextStyle(color: Colors.white54),
                ),
                isThreeLine: true,
                trailing: const Icon(
                  Icons.chevron_right,
                  color: Colors.white38,
                ),
                onTap: () => _selecionar(estufa),
              ),
            ),
          ],
        ],
      ),
    );
  }
}
