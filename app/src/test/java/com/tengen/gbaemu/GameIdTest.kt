package com.tengen.gbaemu

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class GameIdTest {
    @Test
    fun isTheStandardCrc32InLowercaseHex() {
        assertEquals("cbf43926", GameId.of("123456789".toByteArray())) // the CRC-32 check value
        assertEquals("00000000", GameId.of(ByteArray(0)))
    }

    @Test
    fun bareIsTheCrcAfterTheHeader() {
        val body = ByteArray(32) { (it * 5 + 1).toByte() }
        val header = byteArrayOf(0x4E, 0x45, 0x53, 0x1A, 2, 1, 0x10, 0, 0, 0, 0, 0, 0, 0, 0, 0) // made up
        assertEquals(GameId.of(body), GameId.bare(header + body))
    }

    @Test
    fun bareIsNullWithoutTheMagic() {
        assertNull(GameId.bare(ByteArray(64) { 1 }))
        assertNull(GameId.bare(ByteArray(0)))
    }

    @Test
    fun aTinyNesFileIsNotHeaderless() {
        assertNull(GameId.bare(byteArrayOf(0x4E, 0x45, 0x53, 0x1A) + ByteArray(12)))
    }

    @Test
    fun differentRomsGetDifferentIds() {
        val rom = ByteArray(1024) { it.toByte() }
        val patched = rom.copyOf().also { it[500] = 99 }
        assertEquals(8, GameId.of(rom).length)
        assert(GameId.of(rom) != GameId.of(patched))
    }
}
