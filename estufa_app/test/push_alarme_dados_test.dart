import 'package:estufa_app/features/notificacoes/services/push_notification_service.dart';
import 'package:firebase_messaging/firebase_messaging.dart';
import 'package:flutter_test/flutter_test.dart';

// Desde o Android 16 so notificacao com categoria alarme toca no volume de
// alarme. O push pronto nao leva categoria, entao a nuvem manda o alarme como
// dados e o app monta. Estes testes travam o reconhecimento dessa mensagem.
void main() {
  test('alarme mandado como dados e reconhecido', () {
    const mensagem = RemoteMessage(
      data: {
        'evento': 'incendio',
        'acorda': 'true',
        'titulo': 'Estufa · Risco de incêndio',
        'corpo': 'Verifique agora.',
        'marca': 'sentinela:ESP32_AAA:incendio',
      },
    );
    expect(PushNotificationService.ehAlarmeEmDados(mensagem), isTrue);
  });

  test('push pronto nao e montado de novo pelo app', () {
    // Com o app fechado o Android ja desenhou este; montar outro duplicaria.
    const mensagem = RemoteMessage(
      notification: RemoteNotification(title: 'Fogo', body: 'x'),
      data: {'evento': 'incendio', 'acorda': 'true'},
    );
    expect(PushNotificationService.ehAlarmeEmDados(mensagem), isFalse);
  });

  test('mensagem de dados sem titulo nao vira aviso vazio', () {
    const mensagem = RemoteMessage(data: {'evento': 'incendio'});
    expect(PushNotificationService.ehAlarmeEmDados(mensagem), isFalse);
  });

  test('o aviso ao servidor tem o nome que ele procura', () {
    expect(PushNotificationService.chaveAlarmeComoDados, 'alarmeComoDados');
  });
}
