package com.example.estufa_app

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.media.AudioAttributes
import android.net.Uri
import android.net.wifi.WifiManager
import android.os.Build
import android.os.IBinder
import android.util.Log
import android.os.PowerManager
import androidx.core.app.NotificationCompat
import androidx.core.content.ContextCompat
import org.json.JSONArray
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URLEncoder
import java.net.URL
import java.util.concurrent.atomic.AtomicBoolean

class LocalAlarmMonitorService : Service() {
    companion object {
        private const val PREFS = "sentinela_monitor_local"
        private const val CHAVE_ATIVO = "ativo"
        private const val CHAVE_ESTUFAS = "estufas"
        private const val CANAL_MONITOR = "sentinela_monitor_local_v1"
        private const val CANAL_INCENDIO = "sentinela_critico_v3"
        private const val CANAL_TEMP_ALTA = "sentinela_temp_muito_alta_v2"
        // v2: toque de 1 min (`alarme_estufa_1min`). Canal criado nao troca de som,
        // entao som novo pede id novo.
        private const val CANAL_TEMPERATURA = "sentinela_temperatura_v2"
        private const val CANAL_SILENCIOSO = "sentinela_local_silencioso_v1"
        // Chave geral em "Silencioso" (app, tela Notificacoes): so a mensagem,
        // vibrando se o celular vibrar. Mesmo id do app e da nuvem.
        private const val CANAL_QUIETO = "sentinela_quieto_v1"
        // Mesmo canal do push de "sem comunicacao" (PushNotificationService).
        private const val CANAL_SEM_COMUNICACAO = "sentinela_sem_comunicacao_v1"
        private const val PREFIXO_CONTATO = "contato:"
        private const val ID_SERVICO = 7400
        private const val PREFIXO_RECONHECIDO = "reconhecido:"

        fun estaAtivo(context: Context): Boolean =
            context.getSharedPreferences(PREFS, MODE_PRIVATE)
                .getBoolean(CHAVE_ATIVO, false)

        /** O produtor abriu esta estufa no app: para de repetir o alarme em curso. */
        fun reconhecer(context: Context, idHardware: String) {
            if (idHardware.isBlank()) return
            context.getSharedPreferences(PREFS, MODE_PRIVATE).edit()
                .putLong(PREFIXO_RECONHECIDO + idHardware.trim(), System.currentTimeMillis())
                .apply()
        }

        fun configurar(context: Context, ativo: Boolean, estufas: String) {
            context.getSharedPreferences(PREFS, MODE_PRIVATE).edit()
                .putBoolean(CHAVE_ATIVO, ativo)
                .putString(CHAVE_ESTUFAS, estufas)
                .apply()
            val intent = Intent(context, LocalAlarmMonitorService::class.java)
            if (ativo) ContextCompat.startForegroundService(context, intent)
            else context.stopService(intent)
        }
    }

    private val rodando = AtomicBoolean(false)
    private var thread: Thread? = null

    /** Alarme em curso, por estufa e evento. */
    private val episodios = mutableMapOf<String, RegrasAlarmeLocal.Episodio>()

    /** Canal do aviso com "Tocar" desligado; quieto com a chave geral em Silencioso. */
    private var canalSemToque = CANAL_SILENCIOSO

    /** Ultima consulta a nuvem por estufa sem contato local: (quando, leitura la). */
    private val consultasNuvem = mutableMapOf<String, Pair<Long, Long?>>()

    // Com a tela apagada o Android suspende o processador e deixa o Wi-Fi em
    // economia: o servico em primeiro plano continua "vivo", mas o laco de 8 s
    // para de rodar e as consultas nao saem. Sem estas duas travas o monitor so
    // funcionava com a tela acesa - justamente quando o produtor menos precisa.
    // Custo de bateria: e o preco do opt-in, e a tela de Notificacoes avisa.
    private var travaCpu: PowerManager.WakeLock? = null
    private var travaWifi: WifiManager.WifiLock? = null

    override fun onCreate() {
        super.onCreate()
        criarCanais()
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (!estaAtivo(this)) {
            stopSelf()
            return START_NOT_STICKY
        }
        startForeground(ID_SERVICO, notificacaoMonitor("Procurando estufas na rede local"))
        segurarAcordado()
        iniciarLaco()
        return START_STICKY
    }

    override fun onDestroy() {
        rodando.set(false)
        thread?.interrupt()
        soltarTravas()
        super.onDestroy()
    }

    private fun segurarAcordado() {
        if (travaCpu == null) {
            val power = getSystemService(PowerManager::class.java)
            travaCpu = power.newWakeLock(
                PowerManager.PARTIAL_WAKE_LOCK, "sentinela:monitor_local",
            ).apply { setReferenceCounted(false); acquire() }
        }
        if (travaWifi == null) {
            val wifi = applicationContext.getSystemService(WifiManager::class.java)
            val modo = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                WifiManager.WIFI_MODE_FULL_LOW_LATENCY
            } else {
                @Suppress("DEPRECATION")
                WifiManager.WIFI_MODE_FULL_HIGH_PERF
            }
            travaWifi = wifi.createWifiLock(modo, "sentinela:monitor_local")
                .apply { setReferenceCounted(false); acquire() }
        }
    }

    private fun soltarTravas() {
        travaCpu?.let { if (it.isHeld) it.release() }
        travaWifi?.let { if (it.isHeld) it.release() }
        travaCpu = null
        travaWifi = null
    }

    override fun onBind(intent: Intent?): IBinder? = null

    private fun iniciarLaco() {
        if (!rodando.compareAndSet(false, true)) return
        thread = Thread {
            try {
                while (rodando.get() && estaAtivo(this)) {
                    // Uma volta que falha (resposta estranha, notificacao
                    // recusada) nao pode matar o laco: a notificacao fixa
                    // seguiria dizendo "monitorando" sem ninguem vigiar.
                    try {
                        val alcancadas = consultarTodas()
                        val texto = if (alcancadas > 0) {
                            "$alcancadas estufa(s) monitorada(s) localmente"
                        } else {
                            "Fora da rede local — alarmes locais pausados"
                        }
                        val manager = getSystemService(NotificationManager::class.java)
                        manager.notify(ID_SERVICO, notificacaoMonitor(texto))
                    } catch (erro: Exception) {
                        Log.w("SentinelaMonitor", "Volta do monitor falhou", erro)
                    }
                    try {
                        Thread.sleep(8_000)
                    } catch (_: InterruptedException) {
                        break
                    }
                }
            } finally {
                // Sempre: com a trava presa, iniciarLaco recusaria religar.
                rodando.set(false)
            }
        }.apply { name = "sentinela-monitor-local"; start() }
    }

    private fun consultarTodas(): Int {
        val texto = getSharedPreferences(PREFS, MODE_PRIVATE)
            .getString(CHAVE_ESTUFAS, "[]") ?: "[]"
        val raiz = try { JSONObject(texto) } catch (_: Exception) { JSONObject() }
        val lista = raiz.optJSONArray("estufas") ?: JSONArray()
        val preferencias = raiz.optJSONObject("preferencias") ?: JSONObject()
        canalSemToque = if (raiz.optString("modoAvisos") == "silencioso") CANAL_QUIETO else CANAL_SILENCIOSO
        var alcancadas = 0
        for (i in 0 until lista.length()) {
            val estufa = lista.optJSONObject(i) ?: continue
            val chave = estufa.optString("chave", estufa.optString("nome"))
            val resposta = consultar(estufa, raiz.optString("modoConexao", "automatico"))
            if (resposta == null) {
                verificarSilencio(estufa, chave, preferencias, raiz)
                continue
            }
            contatoRetomado(estufa, chave)
            alcancadas++
            avaliar(estufa, resposta, preferencias, raiz)
        }
        return alcancadas
    }

    /**
     * Pergunta no endereco cadastrado e, se ele nao responder, no Hub - so com
     * o id conhecido. Vale a primeira resposta que for DESTA estufa: outro
     * aparelho que pegou o IP, ou um Hub que so conhece outra estufa, nao
     * conta (mesma regra de ApiService._respondeuOutroAparelho).
     */
    private fun consultar(estufa: JSONObject, modo: String): JSONObject? {
        val esperado = RegrasAlarmeLocal.idEsperado(
            estufa.optString("idHardware"), estufa.optString("endereco"),
        )
        val sufixo = if (esperado == null) "" else
            "?idHardware=${URLEncoder.encode(esperado, Charsets.UTF_8.name())}"
        val token = estufa.optString("token").trim()
        for (base in RegrasAlarmeLocal.enderecos(estufa.optString("endereco"), esperado, modo)) {
            val corpo = pedir("$base/status$sufixo", token) ?: continue
            val status = corpo.optJSONObject("status") ?: continue
            val lido = status.optString("idHardware").trim()
            if (esperado != null && lido.isNotEmpty() &&
                !RegrasAlarmeLocal.mesmoAparelho(esperado, lido)
            ) continue
            // Leitura que o Hub so repete: a estufa nao respondeu de verdade.
            if (RegrasAlarmeLocal.leituraVelhaDoHub(
                    status.optBoolean("viaHub", false), status.optString("corStatus"),
                )
            ) continue
            return corpo
        }
        return null
    }

    private fun pedir(url: String, token: String, tempoMs: Int = 2_500): JSONObject? = try {
        val conexao = URL(url).openConnection() as HttpURLConnection
        conexao.connectTimeout = tempoMs
        conexao.readTimeout = tempoMs
        conexao.requestMethod = "GET"
        if (token.isNotEmpty()) conexao.setRequestProperty("Authorization", "Bearer $token")
        try {
            if (conexao.responseCode !in 200..299) null
            else JSONObject(conexao.inputStream.bufferedReader().use { it.readText() })
        } finally {
            conexao.disconnect()
        }
    } catch (_: Exception) {
        null
    }

    /**
     * "Ja mostrei este alarme aqui": a nuvem pula este celular no proximo push
     * do mesmo alarme, para o Firebase nao chegar depois e tocar de novo.
     * Melhor esforco - sem internet, sem token ou sem chave, o push sai normal
     * e o pior que acontece e tocar duas vezes.
     */
    private fun avisarNuvem(raiz: JSONObject, estufa: JSONObject, idAparelho: String, evento: String) {
        val nuvem = raiz.optString("nuvem").trim().trimEnd('/')
        val tokenPush = raiz.optString("tokenPush").trim()
        val chave = estufa.optString("token").trim()
        if (nuvem.isEmpty() || tokenPush.isEmpty() || chave.isEmpty()) return
        val corpo = JSONObject()
            .put("tokenPush", tokenPush)
            .put("idHardware", idAparelho)
            .put("evento", evento)
            .toString()
        try {
            val conexao = URL("$nuvem/push/avisado-localmente").openConnection() as HttpURLConnection
            try {
                conexao.connectTimeout = 5_000
                conexao.readTimeout = 5_000
                conexao.requestMethod = "POST"
                conexao.doOutput = true
                conexao.setRequestProperty("Content-Type", "application/json")
                conexao.setRequestProperty("Authorization", "Bearer $chave")
                conexao.outputStream.use { it.write(corpo.toByteArray(Charsets.UTF_8)) }
                conexao.responseCode
            } finally {
                conexao.disconnect()
            }
        } catch (_: Exception) {
            // Sem internet: o push, se vier, vem normal.
        }
    }

    private fun booleanoOuNulo(obj: JSONObject, campo: String): Boolean? =
        if (obj.has(campo) && !obj.isNull(campo)) obj.optBoolean(campo) else null

    private fun avaliar(
        estufa: JSONObject,
        corpo: JSONObject,
        preferencias: JSONObject,
        raiz: JSONObject,
    ) {
        val status = corpo.optJSONObject("status") ?: corpo
        val config = corpo.optJSONObject("config")
        val nome = estufa.optString("nome", "Estufa")
        val chave = estufa.optString("chave", nome)
        val idAparelho = status.optString("idHardware").trim().ifEmpty {
            estufa.optString("idHardware").trim().ifEmpty { chave }
        }
        val temperatura = status.optDouble("temperaturaAtual", Double.NaN)
        val ajuste = config?.optDouble("temperaturaMeta", Double.NaN)
            ?.takeIf { it.isFinite() }
        val atuais = RegrasAlarmeLocal.eventos(
            perigoChama = booleanoOuNulo(status, "perigoChama"),
            riscoIncendio = booleanoOuNulo(status, "riscoIncendio"),
            alertaIncendio = status.optBoolean("alertaIncendio"),
            alertaTemperatura = status.optBoolean("alertaTemperatura"),
            temperaturaF = temperatura,
            ajusteF = ajuste,
        )
        val agora = System.currentTimeMillis()
        val idCadastrado = estufa.optString("idHardware").trim().ifEmpty { idAparelho }
        val reconhecidoMs = getSharedPreferences(PREFS, MODE_PRIVATE)
            .getLong(PREFIXO_RECONHECIDO + idCadastrado, 0L)
        // Buzzer silenciado no aparelho ou pelo app, e ventoinha travada ou
        // desligada: e o produtor reagindo ao alarme (ver deveTocar).
        val silenciado = config?.optBoolean("modoSilencioso") == true ||
            status.optBoolean("buzzerSilenciado")
        val ventoinhaParada = status.optBoolean("ventoinhaBloqueada") ||
            (status.has("ventoinhaAtiva") && !status.optBoolean("ventoinhaAtiva", true))
        // Episodio que acabou (o evento saiu) esquece: se voltar, e alarme novo.
        episodios.keys.removeAll { it.startsWith("$chave|") && it.removePrefix("$chave|") !in atuais }
        for (evento in atuais) {
            val opcao = preferencias.optJSONObject(evento)
            if (opcao?.optBoolean("notificar", true) == false) continue
            val tocar = opcao?.optBoolean("tocarVibrar", true) != false
            val marca = RegrasAlarmeLocal.marca(idAparelho, evento)
            val chaveEpisodio = "$chave|$evento"
            // O Firebase pode ter tocado este mesmo alarme (mesma marca) ha pouco:
            // conta como toque, senao os dois tocariam um em cima do outro.
            val doFirebase = postadoEm(marca)
            val episodio = episodios[chaveEpisodio]
            if (episodio == null) {
                if (agora - doFirebase < RegrasAlarmeLocal.repeticaoMs(evento)) {
                    episodios[chaveEpisodio] =
                        RegrasAlarmeLocal.Episodio(agora, doFirebase, silenciado)
                    continue
                }
            } else if (!RegrasAlarmeLocal.deveTocar(
                    evento, episodio, agora, maxOf(episodio.ultimoToqueMs, doFirebase),
                    reconhecidoMs, silenciado, ventoinhaParada,
                )
            ) {
                continue
            }
            val mostrou = when (evento) {
                "incendio" -> alertar(
                    marca, chave, "$nome · Risco de incêndio",
                    "O sensor de chama de $nome disparou.",
                    if (tocar) CANAL_INCENDIO else canalSemToque,
                )
                "temperaturaMuitoAlta" -> alertar(
                    marca, chave, "$nome · Temperatura muito elevada",
                    "$nome está com ${temperatura.toInt()}°F.",
                    if (tocar) CANAL_TEMP_ALTA else canalSemToque,
                )
                else -> alertar(
                    marca, chave, "$nome · Alarme de temperatura",
                    "A temperatura de $nome saiu da faixa do ajuste.",
                    if (tocar) CANAL_TEMPERATURA else canalSemToque,
                )
            }
            if (mostrou) {
                if (episodio == null) {
                    episodios[chaveEpisodio] =
                        RegrasAlarmeLocal.Episodio(agora, agora, silenciado)
                } else {
                    episodio.ultimoToqueMs = agora
                }
                avisarNuvem(raiz, estufa, idAparelho, evento)
            }
        }
    }

    private fun marcaSilencio(estufa: JSONObject, chave: String): String =
        RegrasAlarmeLocal.marca(
            estufa.optString("idHardware").trim().ifEmpty { chave }, "semComunicacao",
        )

    /** A estufa respondeu: anota o contato e encerra um alarme de silencio. */
    private fun contatoRetomado(estufa: JSONObject, chave: String) {
        getSharedPreferences(PREFS, MODE_PRIVATE).edit()
            .putLong(PREFIXO_CONTATO + chave, System.currentTimeMillis()).apply()
        consultasNuvem.remove(chave)
        if (episodios.remove("$chave|semComunicacao") != null) {
            getSystemService(NotificationManager::class.java).cancel(marcaSilencio(estufa, chave), 0)
        }
    }

    /**
     * A estufa nao respondeu nesta volta. Passado o prazo, toca "sem
     * comunicacao" a cada minuto, como a nuvem, ate o produtor abrir a estufa no
     * app, apertar "Estou fora" ou o contato voltar.
     */
    private fun verificarSilencio(
        estufa: JSONObject,
        chave: String,
        preferencias: JSONObject,
        raiz: JSONObject,
    ) {
        val opcao = preferencias.optJSONObject("semComunicacao")
        if (opcao?.optBoolean("notificar", true) == false) return
        val agora = System.currentTimeMillis()
        val ultimoContato = getSharedPreferences(PREFS, MODE_PRIVATE)
            .getLong(PREFIXO_CONTATO + chave, 0L)
        if (ultimoContato == 0L || agora - ultimoContato < RegrasAlarmeLocal.SILENCIO_LOCAL_MS) return
        if (!RegrasAlarmeLocal.silencioLocalAlarma(agora, ultimoContato, leituraNaNuvem(estufa, chave, raiz, agora))) {
            return
        }

        val idCadastrado = estufa.optString("idHardware").trim().ifEmpty { chave }
        val marca = marcaSilencio(estufa, chave)
        val chaveEpisodio = "$chave|semComunicacao"
        val reconhecidoMs = getSharedPreferences(PREFS, MODE_PRIVATE)
            .getLong(PREFIXO_RECONHECIDO + idCadastrado, 0L)
        val doFirebase = postadoEm(marca)
        val episodio = episodios[chaveEpisodio]
        if (episodio == null) {
            if (agora - doFirebase < RegrasAlarmeLocal.repeticaoMs("semComunicacao")) {
                episodios[chaveEpisodio] = RegrasAlarmeLocal.Episodio(agora, doFirebase)
                return
            }
        } else if (!RegrasAlarmeLocal.deveTocar(
                "semComunicacao", episodio, agora, maxOf(episodio.ultimoToqueMs, doFirebase),
                reconhecidoMs, silenciado = false, ventoinhaParada = false,
            )
        ) {
            return
        }

        val nome = estufa.optString("nome", "Estufa")
        val minutos = (agora - ultimoContato) / 60_000L
        val tocar = opcao?.optBoolean("tocarVibrar", true) != false
        alertar(
            marca, chave, "$nome · Sem comunicação",
            "O celular perdeu contato com $nome há $minutos min. Pode ser falta de " +
                "energia na propriedade, o roteador desligado ou você longe do Wi-Fi.",
            if (tocar) CANAL_SEM_COMUNICACAO else canalSemToque,
            estouForaId = idCadastrado,
        )
        if (episodio == null) {
            episodios[chaveEpisodio] = RegrasAlarmeLocal.Episodio(agora, agora)
        } else {
            episodio.ultimoToqueMs = agora
        }
    }

    /**
     * Quando a estufa mandou a ultima leitura para a nuvem, se o celular tiver
     * internet por outro caminho. Uma consulta por minuto por estufa; nulo sem
     * internet, sem chave ou se a nuvem nao souber.
     */
    private fun leituraNaNuvem(estufa: JSONObject, chave: String, raiz: JSONObject, agora: Long): Long? {
        consultasNuvem[chave]?.let { (quando, leitura) ->
            if (agora - quando < 60_000L) return leitura
        }
        val nuvem = raiz.optString("nuvem").trim().trimEnd('/')
        val token = estufa.optString("token").trim()
        val id = estufa.optString("idHardware").trim()
        val leitura = if (nuvem.isEmpty() || token.isEmpty() || id.isEmpty()) null else {
            val corpo = pedir(
                "$nuvem/status?idHardware=${URLEncoder.encode(id, Charsets.UTF_8.name())}", token,
                tempoMs = 6_000,
            )
            corpo?.optJSONObject("status")?.optLong("timestampLeitura", 0L)?.takeIf { it > 0 }
        }
        consultasNuvem[chave] = agora to leitura
        return leitura
    }

    /** Quando a notificacao com esta marca foi publicada; 0 se nao ha nenhuma. */
    private fun postadoEm(marca: String): Long =
        getSystemService(NotificationManager::class.java).activeNotifications
            .filter { it.tag == marca }
            .maxOfOrNull { it.postTime } ?: 0L

    private fun alertar(
        marca: String,
        chave: String,
        titulo: String,
        mensagem: String,
        canal: String,
        estouForaId: String? = null,
    ): Boolean {
        val manager = getSystemService(NotificationManager::class.java)
        // Quem decide se toca (primeiro aviso ou repeticao) e `avaliar`. Aqui a
        // mesma marca do Firebase faz o Android trocar uma notificacao pela outra
        // - e tocar de novo - em vez de empilhar duas.
        val abrir = packageManager.getLaunchIntentForPackage(packageName)
        val pending = PendingIntent.getActivity(
            this, chave.hashCode(), abrir, PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
        )
        val notificacao = NotificationCompat.Builder(this, canal)
            .setSmallIcon(R.mipmap.ic_launcher)
            .setContentTitle(titulo)
            .setContentText(mensagem)
            .setStyle(NotificationCompat.BigTextStyle().bigText(mensagem))
            .setContentIntent(pending)
            .setAutoCancel(true)
            .setPriority(NotificationCompat.PRIORITY_MAX)
            .setCategory(NotificationCompat.CATEGORY_ALARM)
            .apply {
                if (estouForaId != null) {
                    val intent = Intent(this@LocalAlarmMonitorService, EstouForaReceiver::class.java)
                        .setAction(EstouForaReceiver.ACAO)
                        .putExtra(EstouForaReceiver.EXTRA_ID, estouForaId)
                        .putExtra(EstouForaReceiver.EXTRA_MARCA, marca)
                    val acao = PendingIntent.getBroadcast(
                        this@LocalAlarmMonitorService, marca.hashCode(), intent,
                        PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
                    )
                    addAction(0, "Estou fora da propriedade", acao)
                }
            }
            .build()
        // id 0 + marca: e o par que o Android usa para a notificacao do FCM.
        manager.notify(marca, 0, notificacao)
        return true
    }

    private fun notificacaoMonitor(texto: String): Notification {
        val abrir = packageManager.getLaunchIntentForPackage(packageName)
        val pending = PendingIntent.getActivity(
            this, ID_SERVICO, abrir, PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
        )
        return NotificationCompat.Builder(this, CANAL_MONITOR)
            .setSmallIcon(R.mipmap.ic_launcher)
            .setContentTitle("Monitoramento local ativo")
            .setContentText(texto)
            .setContentIntent(pending)
            .setOngoing(true)
            .setSilent(true)
            .setPriority(NotificationCompat.PRIORITY_LOW)
            .setCategory(NotificationCompat.CATEGORY_SERVICE)
            .build()
    }

    private fun criarCanais() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O) return
        val manager = getSystemService(NotificationManager::class.java)
        manager.createNotificationChannel(NotificationChannel(
            CANAL_MONITOR, "Monitoramento local", NotificationManager.IMPORTANCE_LOW,
        ).apply { description = "Mantém somente os alarmes locais ativos em segundo plano." })
        manager.createNotificationChannel(NotificationChannel(
            CANAL_SILENCIOSO, "Avisos locais sem alarme", NotificationManager.IMPORTANCE_DEFAULT,
        ).apply { setSound(null, null); enableVibration(false) })
        manager.createNotificationChannel(NotificationChannel(
            CANAL_QUIETO, "Avisos em silêncio", NotificationManager.IMPORTANCE_HIGH,
        ).apply { setSound(null, null); enableVibration(true) })
        criarCanalAlarme(manager, CANAL_INCENDIO, "Incêndio", "sirene_incendio")
        criarCanalAlarme(manager, CANAL_TEMP_ALTA, "Temperatura muito elevada", "sirene_incendio")
        criarCanalAlarme(manager, CANAL_TEMPERATURA, "Temperatura fora da faixa", "alarme_estufa_1min")
        // Ja criado pelo app (PushNotificationService) na maioria dos celulares;
        // criar de novo com o mesmo id nao muda nada. Garante o canal mesmo se o
        // monitor rodar antes de o app abrir o Firebase.
        criarCanalAlarme(manager, CANAL_SEM_COMUNICACAO, "Sem comunicação", "alarme_estufa")
    }

    private fun criarCanalAlarme(
        manager: NotificationManager,
        id: String,
        nome: String,
        som: String,
    ) {
        val recurso = resources.getIdentifier(som, "raw", packageName)
        val uri = Uri.parse("android.resource://$packageName/$recurso")
        manager.createNotificationChannel(NotificationChannel(
            id, nome, NotificationManager.IMPORTANCE_HIGH,
        ).apply {
            setSound(uri, AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_ALARM).build())
            enableVibration(true)
            vibrationPattern = longArrayOf(0, 900, 400, 900, 400, 900)
        })
    }
}
