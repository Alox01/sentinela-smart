import '../../models/historico_leitura_entity.dart';
import '../monitoramento/margem_ajuste.dart';

/// As leituras que entram na tabela do PDF: a primeira de cada hora do relogio,
/// mais a ultima da estufada.
///
/// Com o historico da nuvem a estufada tem uma leitura a cada 10 minutos. Uma
/// secagem de uma semana dava mil linhas, e o papel virava uma lista que
/// ninguem le. O que acontece entre uma hora e outra ja esta na tabela de
/// eventos, logo acima, com o horario certo.
///
/// Uma excecao: a leitura em que o alarme liga ou desliga entra sempre, mesmo
/// fora da virada da hora. A coluna "Alarme" da tabela nao pode perder o
/// momento em que ele mudou.
///
/// So a TABELA e afinada. O resumo do PDF continua com todas as
/// leituras.
List<HistoricoLeituraEntity> leiturasPorHora(
  List<HistoricoLeituraEntity> leituras,
) {
  if (leituras.length <= 2) return leituras;

  final ordenadas = [...leituras]
    ..sort((a, b) => a.timestamp.compareTo(b.timestamp));

  final resultado = <HistoricoLeituraEntity>[];
  DateTime? horaDaUltima;
  bool? alarmeAnterior;
  for (final leitura in ordenadas) {
    final t = leitura.timestamp;
    final hora = DateTime(t.year, t.month, t.day, t.hour);
    final alarmeMudou =
        alarmeAnterior != null && leitura.alertaIncendio != alarmeAnterior;
    if (hora != horaDaUltima || alarmeMudou) {
      resultado.add(leitura);
      horaDaUltima = hora;
    }
    alarmeAnterior = leitura.alertaIncendio;
  }

  if (!identical(resultado.last, ordenadas.last)) {
    resultado.add(ordenadas.last);
  }
  return resultado;
}

/// Amostras reais do grafico: a primeira leitura de cada hora, mais o instante
/// em que a grandeza entra em desvio alto/baixo ou um alarme começa. Uma hora
/// sem dado fica sem bolinha. Desvio persistente nao cria uma bolinha a cada
/// 10 minutos; so a entrada no novo estado vira excecao. Linha, tooltip e
/// bolinha usam exatamente esta mesma lista.
List<HistoricoLeituraEntity> leiturasDoGraficoPorHora(
  List<HistoricoLeituraEntity> leituras, {
  required bool temperatura,
}) {
  if (leituras.isEmpty) return const [];

  final ordenadas = [...leituras]
    ..sort((a, b) => a.timestamp.compareTo(b.timestamp));
  final resultado = <HistoricoLeituraEntity>[];
  DateTime? ultimaHora;
  var estadoAnterior = 0;
  var fogoAnterior = false;
  for (final leitura in ordenadas) {
    final t = leitura.timestamp;
    final hora = DateTime(t.year, t.month, t.day, t.hour);
    final diferenca = temperatura
        ? leitura.temperatura - leitura.temperaturaMeta
        : leitura.umidade - leitura.umidadeMeta;
    final fora = temperatura
        ? temperaturaForaDaFaixa(diferenca)
        : umidadeForaDaFaixa(diferenca);
    final estado = fora ? (diferenca > 0 ? 1 : -1) : 0;
    final iniciouDesvio = estado != 0 && estado != estadoAnterior;
    final iniciouFogo = leitura.alertaIncendio && !fogoAnterior;
    if (hora != ultimaHora || iniciouDesvio || iniciouFogo) {
      resultado.add(leitura);
      ultimaHora = hora;
    }
    estadoAnterior = estado;
    fogoAnterior = leitura.alertaIncendio;
  }
  return resultado;
}
