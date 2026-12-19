package com.example.estufa_app

import android.content.Context
import android.content.Intent
import android.media.AudioManager
import android.net.Uri
import android.os.PowerManager
import android.provider.Settings
import io.flutter.embedding.android.FlutterActivity
import io.flutter.embedding.engine.FlutterEngine
import io.flutter.plugin.common.MethodChannel

class MainActivity : FlutterActivity() {
    // Consultas ao sistema que o Flutter nao expoe. Hoje so o modo de som: o
    // app precisa saber se o celular esta mudo para avisar que nenhum alerta
    // vai tocar - inclusive o de incendio.
    private val canalSistema = "sentinela/nao_perturbe"
    private val canalMonitorLocal = "sentinela/monitor_local"

    override fun configureFlutterEngine(flutterEngine: FlutterEngine) {
        super.configureFlutterEngine(flutterEngine)
        MethodChannel(
            flutterEngine.dartExecutor.binaryMessenger,
            canalSistema,
        ).setMethodCallHandler { call, resultado ->
            if (call.method == "modoDeSom") {
                // O modo silencioso e o estado que mais cala o app - e o que o
                // produtor entra sem querer (baixando o volume, sobrando de uma
                // reuniao). Saber disso deixa a tela avisar em vez de o alerta
                // simplesmente nao tocar de madrugada.
                try {
                    val audio =
                        getSystemService(Context.AUDIO_SERVICE) as AudioManager
                    val modo = when (audio.ringerMode) {
                        AudioManager.RINGER_MODE_SILENT -> "silencioso"
                        AudioManager.RINGER_MODE_VIBRATE -> "vibrar"
                        else -> "normal"
                    }
                    resultado.success(modo)
                } catch (erro: Exception) {
                    resultado.success("normal")
                }
            } else {
                resultado.notImplemented()
            }
        }
        MethodChannel(
            flutterEngine.dartExecutor.binaryMessenger,
            canalMonitorLocal,
        ).setMethodCallHandler { call, resultado ->
            try {
                when (call.method) {
                    "configurar" -> {
                        val ativo = call.argument<Boolean>("ativo") == true
                        val estufas = call.argument<String>("estufas") ?: "[]"
                        LocalAlarmMonitorService.configurar(this, ativo, estufas)
                        resultado.success(true)
                    }
                    "reconhecer" -> {
                        LocalAlarmMonitorService.reconhecer(
                            this,
                            call.argument<String>("idHardware") ?: "",
                        )
                        resultado.success(true)
                    }
                    "estado" -> resultado.success(
                        LocalAlarmMonitorService.estaAtivo(this),
                    )
                    // A Samsung e outros fabricantes encerram servicos de app
                    // "otimizado" mesmo em primeiro plano. Fora da otimizacao o
                    // monitor sobrevive a tela apagada por horas.
                    "semOtimizacaoBateria" -> {
                        val power = getSystemService(PowerManager::class.java)
                        resultado.success(power.isIgnoringBatteryOptimizations(packageName))
                    }
                    "pedirSemOtimizacaoBateria" -> {
                        startActivity(
                            Intent(Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS)
                                .setData(Uri.parse("package:$packageName")),
                        )
                        resultado.success(true)
                    }
                    else -> resultado.notImplemented()
                }
            } catch (erro: Exception) {
                resultado.error("monitor_local", erro.message, null)
            }
        }
    }
}
