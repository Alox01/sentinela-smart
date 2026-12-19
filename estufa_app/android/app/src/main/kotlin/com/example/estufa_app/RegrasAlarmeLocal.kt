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
     */
    fun enderecos(endereco: String, idEsperado: String?): List<String> {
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
        if (idEsperado != null) {
            for (hub in ENDERECOS_DO_HUB) if (hub !in lista) lista += hub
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
     * De quanto em quanto tempo o alarme em curso toca de novo. O MESMO ritmo da
     * nuvem (`REPETICAO_MS` em alertas_push.js): fogo a cada minuto, desvio de
     * temperatura a cada 30. Antes o monitor tocava uma vez por episodio - sem
     * internet, um incendio era um toque so a noite inteira.
     */
    fun repeticaoMs(evento: String): Long = when (evento) {
        "incendio", "temperaturaMuitoAlta" -> 60_000L
        else -> 30 * 60_000L
    }

    /**
     * O alarme em curso toca de novo? Nao se o produtor ja abriu a estufa no app
     * depois que o episodio comecou (o "eu vi", igual ao da nuvem); senao, quando
     * o ultimo toque - deste monitor ou do Firebase, com a mesma marca - ficou
     * para tras do intervalo.
     */
    fun deveRepetir(
        evento: String,
        agoraMs: Long,
        ultimoToqueMs: Long,
        inicioEpisodioMs: Long,
        reconhecidoMs: Long,
    ): Boolean =
        reconhecidoMs < inicioEpisodioMs &&
            agoraMs - ultimoToqueMs >= repeticaoMs(evento)
}
