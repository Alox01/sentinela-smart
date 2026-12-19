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

    @Test
    fun `fogo repete a cada minuto e desvio a cada 30`() {
        // O mesmo ritmo da nuvem (REPETICAO_MS em alertas_push.js).
        assertEquals(60_000L, RegrasAlarmeLocal.repeticaoMs("incendio"))
        assertEquals(60_000L, RegrasAlarmeLocal.repeticaoMs("temperaturaMuitoAlta"))
        assertEquals(30 * 60_000L, RegrasAlarmeLocal.repeticaoMs("alarmeProcesso"))
    }

    @Test
    fun `alarme em curso repete passado o intervalo`() {
        val inicio = 1_000_000L
        assertFalse(RegrasAlarmeLocal.deveRepetir("incendio", inicio + 59_000, inicio, inicio, 0L))
        assertTrue(RegrasAlarmeLocal.deveRepetir("incendio", inicio + 60_000, inicio, inicio, 0L))
    }

    @Test
    fun `abrir a estufa depois do inicio para a repeticao`() {
        val inicio = 1_000_000L
        assertFalse(
            RegrasAlarmeLocal.deveRepetir("incendio", inicio + 120_000, inicio, inicio, inicio + 5_000),
        )
    }

    @Test
    fun `ter aberto a estufa antes do alarme nao cala o alarme novo`() {
        val inicio = 1_000_000L
        assertTrue(
            RegrasAlarmeLocal.deveRepetir("incendio", inicio + 120_000, inicio, inicio, inicio - 5_000),
        )
    }
}
