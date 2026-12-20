package com.example.estufa_app

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** Rodar com: cd estufa_app/android && gradlew :app:testDebugUnitTest */
class RegrasAlarmeLocalTest {
    private val id = "ESP32_E04FB7215788"

    @Test
    fun `endereco da estufa primeiro, Hub so como reserva`() {
        assertEquals(
            listOf(
                "http://sentinela-e04fb7215788.local",
                "http://sentinela-hub.local",
                "http://192.168.4.1",
            ),
            RegrasAlarmeLocal.enderecos("sentinela-e04fb7215788.local", id),
        )
    }

    @Test
    fun `sem id conhecido o Hub fica de fora`() {
        assertEquals(
            listOf("http://192.168.0.50"),
            RegrasAlarmeLocal.enderecos("192.168.0.50", null),
        )
    }

    @Test
    fun `nome sem ponto local e completado`() {
        assertEquals(
            "http://sentinela-e04fb7215788.local",
            RegrasAlarmeLocal.enderecos("sentinela-e04fb7215788", null).first(),
        )
    }

    @Test
    fun `o nome do endereco diz qual aparelho e o dono`() {
        assertEquals(id, RegrasAlarmeLocal.idEsperado("", "sentinela-e04fb7215788.local"))
        assertNull(RegrasAlarmeLocal.idEsperado("", "192.168.0.50"))
        assertEquals("ESP32_X", RegrasAlarmeLocal.idEsperado(" ESP32_X ", "sentinela-aaaaaa"))
    }

    @Test
    fun `outro aparelho no endereco nao conta como a estufa`() {
        assertTrue(RegrasAlarmeLocal.mesmoAparelho(id, id.lowercase()))
        assertTrue(RegrasAlarmeLocal.mesmoAparelho("ESP32_215788", id))
        assertFalse(RegrasAlarmeLocal.mesmoAparelho(id, "ESP32_AAAAAAAAAAAA"))
        assertFalse(RegrasAlarmeLocal.mesmoAparelho(id, "ESP32_215788"))
    }

    @Test
    fun `leitura velha do Hub nao conta como contato`() {
        assertTrue(RegrasAlarmeLocal.leituraVelhaDoHub(true, "gray"))
        assertFalse(RegrasAlarmeLocal.leituraVelhaDoHub(true, "green"))
        assertFalse(RegrasAlarmeLocal.leituraVelhaDoHub(true, "red"))
        // A estufa direto tambem manda cor; cinza ali nao e leitura repetida.
        assertFalse(RegrasAlarmeLocal.leituraVelhaDoHub(false, "gray"))
    }

    @Test
    fun `versao de 200 F trabalhando a 185 F nao e temperatura muito alta`() {
        // O aparelho manda riscoIncendio=false: o limite dele e ajuste + 5.
        val eventos = RegrasAlarmeLocal.eventos(
            perigoChama = false, riscoIncendio = false, alertaIncendio = false,
            alertaTemperatura = false, temperaturaF = 185.0, ajusteF = 190.0,
        )
        assertTrue(eventos.isEmpty())
    }

    @Test
    fun `firmware antigo sem riscoIncendio usa o limite do ajuste`() {
        val normal = RegrasAlarmeLocal.eventos(
            perigoChama = null, riscoIncendio = null, alertaIncendio = false,
            alertaTemperatura = false, temperaturaF = 185.0, ajusteF = 190.0,
        )
        val passou = RegrasAlarmeLocal.eventos(
            perigoChama = null, riscoIncendio = null, alertaIncendio = true,
            alertaTemperatura = false, temperaturaF = 176.0, ajusteF = 120.0,
        )
        assertTrue(normal.isEmpty())
        assertEquals(setOf("temperaturaMuitoAlta"), passou)
    }

    @Test
    fun `chama e temperatura alta sao eventos separados, como na nuvem`() {
        assertEquals(
            setOf("incendio"),
            RegrasAlarmeLocal.eventos(true, false, true, true, 120.0, 120.0),
        )
        assertEquals(
            setOf("temperaturaMuitoAlta"),
            RegrasAlarmeLocal.eventos(false, true, true, true, 180.0, 120.0),
        )
        assertEquals(
            setOf("alarmeProcesso"),
            RegrasAlarmeLocal.eventos(false, false, false, true, 130.0, 120.0),
        )
    }

    @Test
    fun `limite de fogo igual ao do firmware`() {
        assertEquals(175.0, RegrasAlarmeLocal.limiteFogoF(165.0), 0.0)
        assertEquals(175.0, RegrasAlarmeLocal.limiteFogoF(170.0), 0.0)
        assertEquals(205.0, RegrasAlarmeLocal.limiteFogoF(200.0), 0.0)
        assertEquals(175.0, RegrasAlarmeLocal.limiteFogoF(null), 0.0)
    }

    @Test
    fun `marca igual a do push da nuvem`() {
        assertEquals("sentinela:$id:incendio", RegrasAlarmeLocal.marca(id, "incendio"))
    }

    private fun episodio(inicio: Long = 0L) = RegrasAlarmeLocal.Episodio(inicio, inicio)

    private fun tocar(
        evento: String,
        ep: RegrasAlarmeLocal.Episodio,
        agora: Long,
        reconhecido: Long = -1L,
        silenciado: Boolean = false,
        ventoinhaParada: Boolean = false,
    ): Boolean {
        val toca = RegrasAlarmeLocal.deveTocar(
            evento, ep, agora, ep.ultimoToqueMs, reconhecido, silenciado, ventoinhaParada,
        )
        if (toca) ep.ultimoToqueMs = agora
        return toca
    }

    @Test
    fun `todo alarme repete a cada minuto e o fora da faixa a cada 90 s`() {
        assertEquals(60_000L, RegrasAlarmeLocal.repeticaoMs("incendio"))
        assertEquals(60_000L, RegrasAlarmeLocal.repeticaoMs("temperaturaMuitoAlta"))
        assertEquals(90_000L, RegrasAlarmeLocal.repeticaoMs("alarmeProcesso"))
        val ep = episodio()
        assertFalse(tocar("incendio", ep, 59_000))
        assertTrue(tocar("incendio", ep, 60_000))
    }

    @Test
    fun `abrir a estufa no app pausa ate o problema passar`() {
        val ep = episodio()
        assertFalse(tocar("incendio", ep, 120_000, reconhecido = 5_000))
        assertFalse(tocar("incendio", ep, 30 * 60_000L, reconhecido = 5_000))
    }

    @Test
    fun `ter aberto a estufa antes do alarme nao cala o alarme novo`() {
        val ep = episodio(inicio = 100_000)
        assertTrue(tocar("incendio", ep, 160_000, reconhecido = 50_000))
    }

    @Test
    fun `buzzer silenciado pausa o alarme`() {
        val ep = episodio()
        assertFalse(tocar("incendio", ep, 60_000, silenciado = true))
        // O silencio acabou mas o "eu vi" fica.
        assertFalse(tocar("incendio", ep, 20 * 60_000L))
    }

    @Test
    fun `fora da faixa volta com a ventoinha ligada 10 min`() {
        val ep = episodio()
        // Ventoinha travada: pausa e segura enquanto travada.
        for (m in 1..20) assertFalse(tocar("alarmeProcesso", ep, m * 60_000L, ventoinhaParada = true))
        // Destravou aos 21 min: 10 min depois, ainda fora, toca.
        assertFalse(tocar("alarmeProcesso", ep, 21 * 60_000L))
        assertFalse(tocar("alarmeProcesso", ep, 30 * 60_000L))
        assertTrue(tocar("alarmeProcesso", ep, 31 * 60_000L))
        // E volta ao ritmo normal.
        assertFalse(tocar("alarmeProcesso", ep, 31 * 60_000L + 89_000))
        assertTrue(tocar("alarmeProcesso", ep, 31 * 60_000L + 90_000))
    }

    @Test
    fun `fora da faixa pausado pelo app conta 10 min de ventoinha ligada`() {
        val ep = episodio()
        assertFalse(tocar("alarmeProcesso", ep, 60_000, reconhecido = 60_000))
        assertFalse(tocar("alarmeProcesso", ep, 10 * 60_000L))
        assertTrue(tocar("alarmeProcesso", ep, 11 * 60_000L))
    }

    @Test
    fun `hub primeiro poe o hub na frente e sem hub tira`() {
        val id = "ESP32_E04FB7215788"
        val direto = "http://192.168.0.50"
        assertEquals(
            listOf("http://sentinela-hub.local", "http://192.168.4.1", direto),
            RegrasAlarmeLocal.enderecos("192.168.0.50", id, "hubPrimeiro"),
        )
        assertEquals(listOf(direto), RegrasAlarmeLocal.enderecos("192.168.0.50", id, "semHub"))
        assertEquals(direto, RegrasAlarmeLocal.enderecos("192.168.0.50", id).first())
    }

    @Test
    fun `perda de contato toca so depois de 5 min`() {
        val contato = 1_000_000L
        assertFalse(RegrasAlarmeLocal.silencioLocalAlarma(contato + 4 * 60_000L, contato, null))
        assertTrue(RegrasAlarmeLocal.silencioLocalAlarma(contato + 5 * 60_000L, contato, null))
    }

    @Test
    fun `estufa que nunca respondeu nao some`() {
        assertFalse(RegrasAlarmeLocal.silencioLocalAlarma(60 * 60_000L, 0L, null))
    }

    @Test
    fun `com internet a nuvem desempata quem saiu`() {
        val contato = 1_000_000L
        val agora = contato + 20 * 60_000L
        // Estufa mandando leitura para a nuvem: quem saiu foi o celular.
        assertFalse(RegrasAlarmeLocal.silencioLocalAlarma(agora, contato, agora - 30_000L))
        // Nuvem tambem sem leitura recente: acabou a luz mesmo.
        assertTrue(RegrasAlarmeLocal.silencioLocalAlarma(agora, contato, agora - 10 * 60_000L))
    }
}
