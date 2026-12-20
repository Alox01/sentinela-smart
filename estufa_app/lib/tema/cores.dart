import 'package:flutter/material.dart';
import 'package:shared_preferences/shared_preferences.dart';

/// Cores do app que mudam com o tema. Antes cada tela tinha o escuro escrito
/// direto (Color(0xFF0E1012), Colors.white70...); o modo claro pediu que elas
/// passassem todas por aqui.
///
/// Getters estaticos e nao `Theme.of(context)`: assim a troca coube nas ~400
/// cores sem mexer na assinatura de cada widget. O preco e que nada aqui avisa
/// o widget da mudanca - quem reconstroi a arvore toda e [ControleTema.definir].
///
/// Cores de ESTADO (alarme vermelho, verde de ligado, ambar de aviso) nao
/// passam por aqui: significam a mesma coisa nos dois temas.
class Cores {
  Cores._();

  static bool escuro = true;

  /// Fundo das telas.
  static Color get fundo =>
      escuro ? const Color(0xFF0E1012) : const Color(0xFFF2F3F5);

  /// Barra do topo.
  static Color get barra =>
      escuro ? const Color(0xFF17191D) : const Color(0xFFFFFFFF);

  /// Cartoes e dialogos.
  static Color get cartao =>
      escuro ? const Color(0xFF1C1C1E) : const Color(0xFFFFFFFF);

  /// Cartao das estufas e do aparelho (um tom diferente do cartao comum).
  static Color get cartaoEstufa =>
      escuro ? const Color(0xFF1E2129) : const Color(0xFFFFFFFF);

  /// Area destacada dentro de um cartao (botoes, campos).
  static Color get elevado =>
      escuro ? const Color(0xFF252830) : const Color(0xFFE9EBEF);

  static Color get elevadoForte =>
      escuro ? const Color(0xFF2A2D35) : const Color(0xFFDDE0E6);

  static Color get rebaixado =>
      escuro ? const Color(0xFF101215) : const Color(0xFFE6E8EC);

  static Color get contorno =>
      escuro ? const Color(0xFF3A3E4A) : const Color(0xFFC5CAD3);

  /// Fundo do aviso curto do topo (widgets/aviso_topo.dart). Escuro nos dois
  /// temas, como os avisos do proprio Android: no claro, um cartao branco sobre
  /// a tela branca sumia.
  static Color get aviso =>
      escuro ? const Color(0xFF353039) : const Color(0xFF2E3138);

  /// Texto sobre o [aviso]: branco nos dois temas, porque o fundo e escuro.
  static Color get textoAviso => Colors.white;

  /// Texto e icones. As versoes com numero sao as transparencias que o tema
  /// escuro usava (white70, white54...), aplicadas a cor de texto do tema.
  static Color get texto => escuro ? Colors.white : const Color(0xFF16181C);
  static Color get texto70 => texto.withValues(alpha: 0.70);
  static Color get texto60 => texto.withValues(alpha: 0.60);
  static Color get texto54 => texto.withValues(alpha: 0.54);
  static Color get texto38 => texto.withValues(alpha: 0.38);
  static Color get texto30 => texto.withValues(alpha: 0.30);
  static Color get texto24 => texto.withValues(alpha: 0.24);
  static Color get texto12 => texto.withValues(alpha: 0.12);
  static Color get texto10 => texto.withValues(alpha: 0.10);
}

/// Modo claro ou escuro, escolhido em Configuracoes. Escuro e o padrao: foi o
/// unico tema do app ate aqui.
class ControleTema extends ChangeNotifier {
  ControleTema._();

  static final ControleTema instance = ControleTema._();
  static const String _chave = 'tema_escuro_v1';

  bool get escuro => Cores.escuro;

  Future<void> carregar() async {
    try {
      final prefs = await SharedPreferences.getInstance();
      Cores.escuro = prefs.getBool(_chave) ?? true;
    } catch (_) {
      Cores.escuro = true;
    }
  }

  Future<void> definir(bool escuro) async {
    Cores.escuro = escuro;
    notifyListeners();
    // As cores vem de getters estaticos, que nao avisam ninguem: reconstroi a
    // arvore inteira, inclusive as telas abertas por baixo desta.
    void reconstruir(Element elemento) {
      elemento.markNeedsBuild();
      elemento.visitChildren(reconstruir);
    }

    WidgetsBinding.instance.rootElement?.visitChildren(reconstruir);
    try {
      final prefs = await SharedPreferences.getInstance();
      await prefs.setBool(_chave, escuro);
    } catch (_) {
      // Melhor esforco: ja vale ate o app fechar.
    }
  }
}
