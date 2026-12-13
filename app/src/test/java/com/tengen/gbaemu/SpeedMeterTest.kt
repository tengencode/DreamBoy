package com.tengen.gbaemu

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class SpeedMeterTest {
    private val second = 1_000_000_000L

    private val gba = 59.7275

    @Test
    fun nothingUntilASecondHasBeenMeasured() {
        val m = SpeedMeter()
        assertNull(m.sample(0, 100, gba))
        assertNull(m.sample(second / 2, 130, gba))
        assertEquals("60 fps · 1.0×", m.sample(second, 160, gba))
    }

    @Test
    fun theRatioIsAgainstTheGamesOwnRate() {
        val ntsc = SpeedMeter()
        ntsc.sample(0, 0, 60.0988)
        assertEquals("60 fps · 1.0×", ntsc.sample(10 * second, 601, 60.0988))
        val pal = SpeedMeter()
        pal.sample(0, 0, 50.007)
        assertEquals("50 fps · 1.0×", pal.sample(10 * second, 500, 50.007))
        assertEquals("100 fps · 2.0×", pal.sample(11 * second, 600, 50.007))
    }

    @Test
    fun fastForwardShowsMoreFramesAndASpeedUp() {
        val m = SpeedMeter()
        m.sample(0, 0, gba)
        assertEquals("239 fps · 4.0×", m.sample(second, 239, gba))
        assertEquals("239 fps · 4.0×", m.sample(second + second / 3, 300, gba)) // under a second since: unchanged
        assertEquals("30 fps · 0.5×", m.sample(2 * second, 269, gba))
    }

    @Test
    fun aNewGameStartsTheMeasureAgain() {
        val m = SpeedMeter()
        m.sample(0, 5000, gba)
        assertEquals("60 fps · 1.0×", m.sample(second, 5060, gba))
        assertEquals("60 fps · 1.0×", m.sample(2 * second, 10, gba)) // the count restarted: the old label stays
        assertEquals("120 fps · 2.0×", m.sample(3 * second, 130, gba))
    }
}
