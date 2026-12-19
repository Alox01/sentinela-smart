package com.example.estufa_app

import android.app.NotificationManager
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent

/**
 * Botao "Estou fora da propriedade" do alarme de perda de contato do monitor
 * local. Pelo celular nao da para distinguir "acabou a luz" de "eu sai de casa"
 * - nos dois o Wi-Fi some -, entao o produtor diz. Vale como abrir a estufa no
 * app: para de repetir ate o contato voltar.
 */
class EstouForaReceiver : BroadcastReceiver() {
    companion object {
        const val ACAO = "br.com.sentinelasmart.estufa.ESTOU_FORA"
        const val EXTRA_ID = "idHardware"
        const val EXTRA_MARCA = "marca"
    }

    override fun onReceive(context: Context, intent: Intent) {
        val id = intent.getStringExtra(EXTRA_ID) ?: return
        LocalAlarmMonitorService.reconhecer(context, id)
        intent.getStringExtra(EXTRA_MARCA)?.let { marca ->
            context.getSystemService(NotificationManager::class.java).cancel(marca, 0)
        }
    }
}
