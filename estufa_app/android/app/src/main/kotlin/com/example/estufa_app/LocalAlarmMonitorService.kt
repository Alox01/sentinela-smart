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
import android.os.Build
import android.os.IBinder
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
        private const val CANAL_TEMPERATURA = "sentinela_temperatura_v1"
        private const val CANAL_SILENCIOSO = "sentinela_local_silencioso_v1"
        private const val ID_SERVICO = 7400

        fun estaAtivo(context: Context): Boolean =
            context.getSharedPreferences(PREFS, MODE_PRIVATE)
                .getBoolean(CHAVE_ATIVO, false)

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
    private val estados = mutableMapOf<String, Set<String>>()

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
        iniciarLaco()
        return START_STICKY
    }

    override fun onDestroy() {
        rodando.set(false)
        thread?.interrupt()
        super.onDestroy()
    }

    override fun onBind(intent: Intent?): IBinder? = null

    private fun iniciarLaco() {
        if (!rodando.compareAndSet(false, true)) return
        thread = Thread {
            while (rodando.get() && estaAtivo(this)) {
                val alcancadas = consultarTodas()
                val texto = if (alcancadas > 0) {
                    "$alcancadas estufa(s) monitorada(s) localmente"
                } else {
                    "Fora da rede local — alarmes locais pausados"
                }
                val manager = getSystemService(NotificationManager::class.java)
                manager.notify(ID_SERVICO, notificacaoMonitor(texto))
                try {
                    Thread.sleep(8_000)
                } catch (_: InterruptedException) {
                    break
                }
            }
            rodando.set(false)
        }.apply { name = "sentinela-monitor-local"; start() }
    }

    private fun consultarTodas(): Int {
        val texto = getSharedPreferences(PREFS, MODE_PRIVATE)
            .getString(CHAVE_ESTUFAS, "[]") ?: "[]"
        val raiz = try { JSONObject(texto) } catch (_: Exception) { JSONObject() }
        val lista = raiz.optJSONArray("estufas") ?: JSONArray()
        val preferencias = raiz.optJSONObject("preferencias") ?: JSONObject()
        var alcancadas = 0
        for (i in 0 until lista.length()) {
            val estufa = lista.optJSONObject(i) ?: continue
            val resposta = consultar(estufa) ?: continue
            alcancadas++
            avaliar(estufa, resposta, preferencias)
        }
        return alcancadas
    }

    private fun consultar(estufa: JSONObject): JSONObject? {
        var base = estufa.optString("endereco").trim().trimEnd('/')
        if (base.isEmpty()) return null
        if (!base.startsWith("http://") && !base.startsWith("https://")) {
            base = "http://$base"
        }
        val id = estufa.optString("idHardware").trim()
        val sufixo = if (id.isEmpty()) "" else
            "?idHardware=${URLEncoder.encode(id, Charsets.UTF_8.name())}"
        return try {
            val conexao = URL("$base/status$sufixo").openConnection() as HttpURLConnection
            conexao.connectTimeout = 2_500
            conexao.readTimeout = 2_500
            conexao.requestMethod = "GET"
            val token = estufa.optString("token").trim()
            if (token.isNotEmpty()) conexao.setRequestProperty("Authorization", "Bearer $token")
            if (conexao.responseCode !in 200..299) return null
            val corpo = conexao.inputStream.bufferedReader().use { it.readText() }
            JSONObject(corpo)
        } catch (_: Exception) {
            null
        }
    }

    private fun avaliar(estufa: JSONObject, corpo: JSONObject, preferencias: JSONObject) {
        val status = corpo.optJSONObject("status") ?: corpo
        val nome = estufa.optString("nome", "Estufa")
        val chave = estufa.optString("chave", nome)
        val temperatura = status.optDouble("temperaturaAtual", Double.NaN)
        val incendio = status.optBoolean("perigoChama") ||
            status.optBoolean("riscoIncendio") || status.optBoolean("alertaIncendio")
        val muitoAlta = temperatura.isFinite() && temperatura >= 175.0
        val processo = status.optBoolean("alertaTemperatura") && !incendio && !muitoAlta
        val atuais = buildSet {
            if (incendio) add("incendio")
            if (muitoAlta) add("muito_alta")
            if (processo) add("processo")
        }
        val anteriores = estados[chave] ?: emptySet()
        for (evento in atuais - anteriores) {
            val chavePreferencia = when (evento) {
                "incendio" -> "incendio"
                "muito_alta" -> "temperaturaMuitoAlta"
                else -> "alarmeProcesso"
            }
            val opcao = preferencias.optJSONObject(chavePreferencia)
            if (opcao?.optBoolean("notificar", true) == false) continue
            val tocar = opcao?.optBoolean("tocarVibrar", true) != false
            when (evento) {
                "incendio" -> alertar(
                    chave, nome, "Risco de incêndio",
                    "O Hub ou aparelho detectou risco de incêndio em $nome.",
                    if (tocar) CANAL_INCENDIO else CANAL_SILENCIOSO, 1,
                )
                "muito_alta" -> alertar(
                    chave, nome, "Temperatura muito elevada",
                    "$nome está com ${temperatura.toInt()}°F.",
                    if (tocar) CANAL_TEMP_ALTA else CANAL_SILENCIOSO, 2,
                )
                "processo" -> alertar(
                    chave, nome, "Alarme de temperatura",
                    "A temperatura de $nome saiu da faixa do ajuste.",
                    if (tocar) CANAL_TEMPERATURA else CANAL_SILENCIOSO, 3,
                )
            }
        }
        estados[chave] = atuais
    }

    private fun alertar(
        chave: String,
        nome: String,
        titulo: String,
        mensagem: String,
        canal: String,
        tipo: Int,
    ) {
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
            .build()
        val id = 8000 + (chave.hashCode() and 0x3fff) * 4 + tipo
        getSystemService(NotificationManager::class.java).notify(id, notificacao)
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
        criarCanalAlarme(manager, CANAL_INCENDIO, "Incêndio", "sirene_incendio")
        criarCanalAlarme(manager, CANAL_TEMP_ALTA, "Temperatura muito elevada", "sirene_incendio")
        criarCanalAlarme(manager, CANAL_TEMPERATURA, "Temperatura fora da faixa", "alarme_estufa")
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
