package com.example.estufa_app

/**
 * Regras do monitor local de alarmes, sem nada de Android, para poderem ser
 * testadas na JVM (android/app/src/test).
 *
 * Cada regra repete uma que ja existia em outro lugar do sistema. Divergir
 * delas e o defeito: o monitor avisando o que a nuvem nao avisaria, ou
 * deixando de avisar o que ela avisaria.
 */
object RegrasAlarmeLocal {
    /** Onde o Sentinela Hub atende (mesmos de ApiService.enderecosDoHub). */
    val ENDERECOS_DO_HUB = listOf("http://sentinela-hub.local", "http://192.168.4.1")

    private val NOME_DE_SENTINELA = Regex("sentinela-([0-9a-fA-F]{12}|[0-9a-fA-F]{6})")
    private val ID_LEGADO = Regex("^ESP32_([0-9A-F]{6})$")
    private val ID_COMPLETO = Regex("^ESP32_([0-9A-F]{12})$")

    /**
     * Qual aparelho deve responder: o id cadastrado ou, sem ele, o que o nome
     * `sentinela-XXXX` do endereco declara (igual a ApiService._idEsperado).
     */
    fun idEsperado(idCadastrado: String, endereco: String): String? {
        val id = idCadastrado.trim()
        if (id.isNotEmpty()) return id
        val achado = NOME_DE_SENTINELA.find(endereco) ?: return null
        return "ESP32_${achado.groupValues[1].uppercase()}"
    }

    /**
     * Igual a ApiService.leituraVelhaDoHub: o Hub continua servindo a ultima
     * leitura de uma estufa que calou, so com a cor cinza. Contar isso como
     * contato calava o "sem comunicacao" justamente na falta de luz.
     */
    fun leituraVelhaDoHub(viaHub: Boolean, corStatus: String): Boolean =
        viaHub && corStatus == "gray"

    /** Igual a idsDoMesmoAparelho (identidade_aparelho.dart). */
    fun mesmoAparelho(esperado: String, recebido: String): Boolean {
        val a = esperado.trim().uppercase()
        val b = recebido.trim().uppercase()
        if (a == b) return true
        val legado = ID_LEGADO.find(a) ?: return false
        val completo = ID_COMPLETO.find(b) ?: return false
        return completo.groupValues[1].endsWith(legado.groupValues[1])
    }

    /**
     * Endereco cadastrado primeiro; o Hub so como reserva e so com o id
     * conhecido, porque sem id o Hub nao sabe de qual estufa se fala e nao ha
     * com o que conferir a resposta.
     *
     * [modo] e a escolha da tela Conexao local do app (ModoConexaoLocal.chave):
     * `hubPrimeiro` poe o Hub na frente, `semHub` tira o Hub da lista.
     */
    fun enderecos(endereco: String, idEsperado: String?, modo: String = "automatico"): List<String> {
        val lista = mutableListOf<String>()
        var base = endereco.trim().trimEnd('/')
        if (base.isNotEmpty()) {
            if (!base.startsWith("http://") && !base.startsWith("https://")) {
                base = "http://$base"
            }
            if (base.lowercase().startsWith("http://sentinela-") &&
                !base.substringAfter("://").substringBefore(':').contains('.')
            ) {
                // sentinela-xxxx sem .local: completa como ApiService.completarNomeMdns.
                val resto = base.substringAfter("://")
                val host = resto.substringBefore(':').substringBefore('/')
                base = "http://$host.local" + resto.removePrefix(host)
            }
            lista += base
        }
        if (idEsperado != null && modo != "semHub") {
            val hubs = ENDERECOS_DO_HUB.filter { it !in lista }
            if (modo == "hubPrimeiro") lista.addAll(0, hubs) else lista += hubs
        }
        return lista
    }

    /** Igual a logica.js e a logica::limiteFogoF do firmware. */
    fun limiteFogoF(ajusteF: Double?): Double =
        if (ajusteF != null && ajusteF.isFinite() && ajusteF > 170.0) ajusteF + 5.0 else 175.0

    /**
     * Eventos ativos, com os nomes de evento da nuvem (alertas_push.js):
     * - `incendio`: o sensor de chama (perigoChama);
     * - `temperaturaMuitoAlta`: passou do limite de fogo (riscoIncendio). O
     *   aparelho e o Hub ja mandam esse campo calculado com o ajuste dele, o
     *   que vale tambem para a versao de ajuste ate 200 F;
     * - `alarmeProcesso`: fora da faixa do ajuste (alertaTemperatura).
     *
     * Os campos nulos sao de firmware antigo: so `alertaIncendio`, que junta as
     * duas causas de fogo. Ai a temperatura e comparada com o limite do
     * proprio ajuste, nunca com 175 F fixo.
     */
    fun eventos(
        perigoChama: Boolean?,
        riscoIncendio: Boolean?,
        alertaIncendio: Boolean,
        alertaTemperatura: Boolean,
        temperaturaF: Double,
        ajusteF: Double?,
    ): Set<String> {
        val muitoAlta = riscoIncendio
            ?: (temperaturaF.isFinite() && temperaturaF > limiteFogoF(ajusteF))
        val chama = perigoChama ?: (alertaIncendio && !muitoAlta)
        return buildSet {
            if (chama) add("incendio")
            if (muitoAlta) add("temperaturaMuitoAlta")
            if (alertaTemperatura && !chama && !muitoAlta) add("alarmeProcesso")
        }
    }

    /**
     * Marca da notificacao, a MESMA que a nuvem poe no push (push.js). Com a
     * mesma marca, o Android troca uma notificacao pela outra em vez de mostrar
     * duas, e o monitor local nao publica se a do Firebase ja esta na tela.
     */
    fun marca(idHardware: String, evento: String): String = "sentinela:$idHardware:$evento"

    /**
     * De quanto em quanto tempo o alarme em curso toca de novo, o MESMO ritmo da
     * nuvem (`REPETICAO_MS` em alertas_push.js): todo alarme a cada minuto, e o
     * "fora da faixa" a cada 1 min 30 s (o toque dele dura 1 min, entao fica 30 s
     * quieto entre um e outro).
     */
    fun repeticaoMs(evento: String): Long = when (evento) {
        "alarmeProcesso" -> 90_000L
        else -> 60_000L
    }

    /**
     * Depois da pausa do "fora da faixa", quanto tempo a ventoinha tem de ficar
     * ligada, com a temperatura ainda fora, para o alarme voltar.
     */
    const val RETOMADA_FORA_DA_FAIXA_MS = 10 * 60_000L

    /**
     * Sem resposta da estufa por este tempo, o monitor local toca "sem
     * comunicacao". O mesmo prazo do vigia da nuvem: um roteador reiniciando leva
     * 1-2 min, e menos que isso viraria alarme falso.
     */
    const val SILENCIO_LOCAL_MS = 5 * 60_000L

    /** Leitura na nuvem mais nova que isto: a estufa esta viva. */
    const val LEITURA_NUVEM_RECENTE_MS = 3 * 60_000L

    /**
     * O celular perdeu a estufa: toca? Para propriedade SEM sinal de celular,
     * onde a nuvem nao consegue avisar a queda de luz. O celular nao sabe se
     * acabou a luz ou se o produtor saiu de casa - nos dois o Wi-Fi some. Se
     * houver internet por outro caminho, a nuvem desempata: estufa mandando
     * leitura la, quem saiu foi o celular, e nao toca.
     *
     * [leituraNaNuvemMs] nulo: sem internet, ou a nuvem nao soube dizer.
     * So conta depois de o monitor ter falado com a estufa ao menos uma vez
     * ([ultimoContatoMs] > 0): estufa que nunca respondeu nao "sumiu".
     */
    fun silencioLocalAlarma(agoraMs: Long, ultimoContatoMs: Long, leituraNaNuvemMs: Long?): Boolean =
        ultimoContatoMs > 0 &&
            agoraMs - ultimoContatoMs >= SILENCIO_LOCAL_MS &&
            (leituraNaNuvemMs == null || agoraMs - leituraNaNuvemMs > LEITURA_NUVEM_RECENTE_MS)

    /** Alarme em curso numa estufa: quando comecou, quando tocou e se esta em pausa. */
    class Episodio(val inicioMs: Long, var ultimoToqueMs: Long, var silenciadoAntes: Boolean = false) {
        var pausado = false
        var reconhecidoVistoMs = 0L
        var ventoinhaLigadaDesdeMs = 0L

        fun pausar() {
            pausado = true
            ventoinhaLigadaDesdeMs = 0L
        }
    }

    /**
     * O alarme em curso toca de novo agora? A mesma regra da nuvem:
     * - o "eu vi" (abrir a estufa no app, ou o buzzer silenciado no aparelho ou
     *   pelo app) pausa o alarme ate o problema passar;
     * - no "fora da faixa", ventoinha travada ou desligada tambem pausa, e a pausa
     *   acaba se a ventoinha ficar ligada [RETOMADA_FORA_DA_FAIXA_MS] com a
     *   temperatura ainda fora;
     * - sem pausa, toca quando o ultimo toque (deste monitor ou do Firebase)
     *   ficou para tras do intervalo.
     * Sair da faixa de novo e episodio novo, e quem cuida disso e quem chama.
     */
    fun deveTocar(
        evento: String,
        episodio: Episodio,
        agoraMs: Long,
        ultimoToqueMs: Long,
        reconhecidoMs: Long,
        silenciado: Boolean,
        ventoinhaParada: Boolean,
    ): Boolean {
        if (reconhecidoMs >= episodio.inicioMs && reconhecidoMs > episodio.reconhecidoVistoMs) {
            episodio.reconhecidoVistoMs = reconhecidoMs
            episodio.pausar()
        }
        // Na borda: o silencio dura 10 min, e repetir o "eu vi" todo esse tempo
        // zeraria o relogio da retomada sem o produtor ter feito nada de novo.
        if (silenciado && !episodio.silenciadoAntes) episodio.pausar()
        episodio.silenciadoAntes = silenciado

        if (evento != "alarmeProcesso") {
            return !episodio.pausado && agoraMs - ultimoToqueMs >= repeticaoMs(evento)
        }
        if (ventoinhaParada) episodio.pausar()
        if (episodio.pausado) {
            if (ventoinhaParada) return false
            if (episodio.ventoinhaLigadaDesdeMs == 0L) episodio.ventoinhaLigadaDesdeMs = agoraMs
            if (agoraMs - episodio.ventoinhaLigadaDesdeMs < RETOMADA_FORA_DA_FAIXA_MS) return false
            episodio.pausado = false
            episodio.ventoinhaLigadaDesdeMs = 0L
            return true
        }
        return agoraMs - ultimoToqueMs >= repeticaoMs(evento)
    }
}
