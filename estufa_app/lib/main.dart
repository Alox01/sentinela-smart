import 'dart:async';

import 'package:flutter/material.dart';
import 'package:flutter_localizations/flutter_localizations.dart';

import 'escopo.dart';
import 'features/agendamento/services/agendamento_service.dart';
import 'features/hub/services/modo_conexao_local.dart';
import 'features/notificacoes/services/preferencias_notificacao_service.dart';
import 'features/notificacoes/services/push_notification_service.dart';
import 'features/notificacoes/services/monitor_local_service.dart';
import 'screens/home_screen.dart';
import 'services/isar_service.dart';
import 'tema/cores.dart';

Future<void> main() async {
  WidgetsFlutterBinding.ensureInitialized();
  registrarTratamentoPushEmSegundoPlano();
  // Antes do primeiro quadro: senao o app abriria escuro e piscaria para o
  // claro.
  await ControleTema.instance.carregar();
  runApp(const EstufaApp());
}

class EstufaApp extends StatelessWidget {
  const EstufaApp({super.key});

  @override
  Widget build(BuildContext context) {
    return ListenableBuilder(
      listenable: ControleTema.instance,
      builder: (context, _) => _app(),
    );
  }

  Widget _app() {
    return MaterialApp(
      title: 'Sentinela',
      locale: const Locale('pt', 'BR'),
      supportedLocales: const [Locale('pt', 'BR')],
      localizationsDelegates: const [
        GlobalMaterialLocalizations.delegate,
        GlobalWidgetsLocalizations.delegate,
        GlobalCupertinoLocalizations.delegate,
      ],
      // Reconstruido quando o produtor troca o tema em Configuracoes. O tema
      // do Material cobre dialogos, menus e interruptores; o resto das cores
      // vem de `Cores`.
      theme: ThemeData(
        scaffoldBackgroundColor: Cores.fundo,
        primarySwatch: Colors.green,
        useMaterial3: true,
        brightness: Cores.escuro ? Brightness.dark : Brightness.light,
        // So sobrou um SnackBar no app, o que tem botao ("Detalhes" na falha do
        // cadastro); os outros recados usam o aviso do topo. Este fica com a
        // mesma cara dele, e nao o branco padrao do Material no tema escuro.
        snackBarTheme: SnackBarThemeData(
          backgroundColor: Cores.aviso,
          contentTextStyle: TextStyle(color: Cores.textoAviso, fontSize: 14),
          actionTextColor: Colors.lightGreenAccent,
          behavior: SnackBarBehavior.floating,
          shape: RoundedRectangleBorder(
            borderRadius: BorderRadius.circular(10),
          ),
        ),
      ),
      home: const _BootstrapScreen(),
      debugShowCheckedModeBanner: false,
    );
  }
}

class _BootstrapScreen extends StatefulWidget {
  const _BootstrapScreen();

  @override
  State<_BootstrapScreen> createState() => _BootstrapScreenState();
}

class _BootstrapScreenState extends State<_BootstrapScreen>
    with WidgetsBindingObserver {
  late Future<void> _initFuture;

  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addObserver(this);
    _initFuture = _inicializar();
  }

  @override
  void dispose() {
    WidgetsBinding.instance.removeObserver(this);
    super.dispose();
  }

  /// Voltar ao app cala a sirene dos avisos: quem abriu ja viu o problema.
  /// Fica aqui, na raiz, para valer em qualquer tela — o produtor pode ter
  /// tocado na notificacao e caido direto no monitoramento.
  @override
  void didChangeAppLifecycleState(AppLifecycleState state) {
    if (state == AppLifecycleState.resumed) {
      unawaited(PushNotificationService.instance.calarAvisosSonoros());
    }
  }

  Future<void> _inicializar() async {
    // Preferencias de notificacao: carrega cedo para o app ja respeitar os
    // interruptores; nao bloqueia o boot se falhar.
    await PreferenciasNotificacaoService.instance.carregar();
    // Antes do monitor local: ele recebe o modo junto com as estufas.
    await PreferenciaConexaoLocal.instance.carregar();
    await IsarService.instance.init().timeout(const Duration(seconds: 20));
    await MonitorLocalService.instance.carregarESincronizar();
    await PushNotificationService.instance.inicializar();
    // Reagenda os avisos de ajuste: reiniciar o celular apaga os alarmes do
    // sistema, e nem todo fabricante entrega o BOOT_COMPLETED que o plugin
    // usa para se reerguer sozinho.
    //
    // Fora do escopo reduzido: la o agendamento nao existe, e deixar o servico
    // rodando fazia a build apresentada notificar sobre uma funcao que ela nao
    // tem. Apareceu em campo — "Ajuste nao aplicado" na abertura do app, de um
    // agendamento antigo que venceu com o aparelho desligado.
    if (!escopoTcc) unawaited(AgendamentoService.instance.carregar());
    // O app pode ter sido aberto pela propria notificacao, com a sirene ainda
    // tocando: o ciclo de vida nao passa por "resumed" nesse caminho.
    unawaited(PushNotificationService.instance.calarAvisosSonoros());
  }

  void _tentarNovamente() {
    setState(() {
      _initFuture = _inicializar();
    });
  }

  @override
  Widget build(BuildContext context) {
    return FutureBuilder<void>(
      future: _initFuture,
      builder: (context, snapshot) {
        if (snapshot.connectionState == ConnectionState.waiting) {
          return const Scaffold(
            body: Center(child: CircularProgressIndicator()),
          );
        }

        if (snapshot.hasError) {
          return Scaffold(
            backgroundColor: Cores.fundo,
            body: Center(
              child: ConstrainedBox(
                constraints: const BoxConstraints(maxWidth: 560),
                child: Padding(
                  padding: const EdgeInsets.all(20),
                  child: Column(
                    mainAxisSize: MainAxisSize.min,
                    children: [
                      const Icon(
                        Icons.error_outline,
                        color: Colors.orangeAccent,
                        size: 40,
                      ),
                      const SizedBox(height: 12),
                      Text(
                        'Falha ao iniciar o banco local.',
                        style: TextStyle(
                          color: Cores.texto,
                          fontSize: 18,
                          fontWeight: FontWeight.bold,
                        ),
                        textAlign: TextAlign.center,
                      ),
                      const SizedBox(height: 10),
                      Text(
                        '${snapshot.error}',
                        style: TextStyle(color: Cores.texto70),
                        textAlign: TextAlign.center,
                      ),
                      const SizedBox(height: 18),
                      ElevatedButton.icon(
                        onPressed: _tentarNovamente,
                        icon: const Icon(Icons.refresh),
                        label: const Text('Tentar novamente'),
                      ),
                    ],
                  ),
                ),
              ),
            ),
          );
        }

        return const HomeScreen();
      },
    );
  }
}
