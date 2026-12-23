package com.tengen.gbaemu

import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Assert.fail
import org.junit.Test

class RomFileTest {
    private val game = ByteArray(4096) { (it * 7).toByte() }
    private val other = ByteArray(1000) { (it * 3 + 1).toByte() }

    private fun zip(vararg files: Pair<String, ByteArray>): ByteArray {
        val out = ByteArrayOutputStream()
        ZipOutputStream(out).use { z ->
            for ((name, bytes) in files) {
                z.putNextEntry(ZipEntry(name))
                z.write(bytes)
                z.closeEntry()
            }
        }
        return out.toByteArray()
    }

    private fun read(bytes: ByteArray) = RomFile.read(ByteArrayInputStream(bytes))

    private fun assertNotAGame(bytes: ByteArray, why: String) {
        try {
            read(bytes)
            fail("read: $why")
        } catch (e: RomFile.NotAGame) {
        }
    }

    @Test
    fun aPlainGameIsReadAsItIs() = assertArrayEquals(game, read(game))

    @Test
    fun aZippedGameIsTheFirstGbaFileInside() {
        assertArrayEquals(game, read(zip("readme.txt" to other, "dir/" to ByteArray(0), "Game (E).GBA" to game, "b.gba" to other)))
        assertTrue(RomFile.zipHasGame(ByteArrayInputStream(zip("readme.txt" to other, "g.gba" to game))))
    }

    @Test
    fun gameBoyFilesInAZipCountToo() {
        val gb = zip("readme.txt" to other, "Shock (World).GB" to game)
        assertArrayEquals(game, read(gb))
        assertEquals("Shock (World).GB", RomFile.readNamed(ByteArrayInputStream(gb)).zipName)
        assertEquals("Shock (World).GB", RomFile.zipGameName(ByteArrayInputStream(gb)))
        val gbc = zip("a/city.gbc" to game, "later.gba" to other) // the first game of any kind wins
        assertArrayEquals(game, read(gbc))
        assertEquals("a/city.gbc", RomFile.zipGameName(ByteArrayInputStream(gbc)))
        assertEquals(null, RomFile.readNamed(ByteArrayInputStream(game)).zipName) // a plain file has no inner name
        assertEquals(null, RomFile.zipGameName(ByteArrayInputStream(zip("notes.gbx" to other))))
    }

    @Test
    fun aZipHoldingANesGameIsRead() {
        val z = zip("readme.txt" to other, "Demo (Europe).NES" to game)
        assertArrayEquals(game, read(z))
        assertEquals("Demo (Europe).NES", RomFile.zipGameName(ByteArrayInputStream(z)))
    }

    @Test
    fun aZipHoldingAGgGameIsRead() {
        val z = zip("readme.txt" to other, "Gear Demo.GG" to game)
        assertArrayEquals(game, read(z))
        assertEquals("Gear Demo.GG", RomFile.zipGameName(ByteArrayInputStream(z)))
        assertTrue(RomFile.zipHasGame(ByteArrayInputStream(zip("a.sms" to game))))
        assertTrue(RomFile.zipHasGame(ByteArrayInputStream(zip("a.sg" to game))))
    }

    @Test
    fun aZipHoldingAnSfcGameIsRead() {
        val z = zip("readme.txt" to other, "Super Demo.SFC" to game)
        assertArrayEquals(game, read(z))
        assertEquals("Super Demo.SFC", RomFile.zipGameName(ByteArrayInputStream(z)))
        assertTrue(RomFile.zipHasGame(ByteArrayInputStream(zip("a.smc" to game))))
    }

    @Test
    fun aGameNamedAsOneBeatsAnOddlyNamedOneInAZip() { // 20b: the odd one counts only when no file is named as a game
        val sega = ByteArray(0x2000).also { "TMR SEGA".toByteArray().copyInto(it, 0x1FF0); it[0x1FFF] = 0x4C }
        assertEquals("a.bin", RomFile.readNamed(ByteArrayInputStream(zip("readme.txt" to other, "a.bin" to sega, "b.bin" to sega))).zipName)
        assertEquals("b.gba", RomFile.readNamed(ByteArrayInputStream(zip("a.bin" to sega, "b.gba" to game))).zipName)
    }

    @Test
    fun aZipWithoutAGameIsRefused() {
        val z = zip("readme.txt" to other, "game.sav" to other)
        assertNotAGame(z, "a zip without a .gba")
        assertFalse(RomFile.zipHasGame(ByteArrayInputStream(z)))
        assertFalse(RomFile.zipHasGame(ByteArrayInputStream(game))) // not a zip at all
    }

    @Test
    fun readsAPatchFromAZip() {
        val patch = "PATCH".toByteArray() + byteArrayOf(0, 0, 1, 0, 1, 9) + "EOF".toByteArray()
        val named = RomFile.readPatch(ByteArrayInputStream(zip("readme.txt" to other, "dir/My Hack.UPS" to patch)))
        assertArrayEquals(patch, named.bytes)
        assertEquals("dir/My Hack.UPS", named.zipName)
        val plain = RomFile.readPatch(ByteArrayInputStream(patch)) // a plain patch file is read as it is
        assertArrayEquals(patch, plain.bytes)
        assertEquals(null, plain.zipName)
        try {
            RomFile.readPatch(ByteArrayInputStream(zip("a.gba" to game)))
            fail("a zip without a patch")
        } catch (e: RomFile.NotAGame) {
            assertEquals("no patch file inside this zip", e.message)
        }
    }

    @Test
    fun aPickedZipIsKnownByWhatItHolds() {
        assertEquals("b.bps", RomFile.pickedName("Hack.zip") { ByteArrayInputStream(zip("readme.txt" to other, "b.bps" to other)) })
        assertEquals("a.gba", RomFile.pickedName("Game.ZIP") { ByteArrayInputStream(zip("a.gba" to game)) })
        assertEquals("Hack.ips", RomFile.pickedName("Hack.ips") { fail("a plain file is not opened"); null })
        assertEquals("Odd.zip", RomFile.pickedName("Odd.zip") { throw java.io.IOException("gone") })
        assertEquals(null, RomFile.pickedName(null) { null })
    }

    @Test
    fun aZipsFirstGameOrPatchDecides() {
        assertEquals("b.ips", RomFile.zipFirstName(ByteArrayInputStream(zip("readme.txt" to other, "b.ips" to other, "a.gba" to game))))
        assertEquals("a.gba", RomFile.zipFirstName(ByteArrayInputStream(zip("a.gba" to game, "b.ips" to other))))
        assertEquals(null, RomFile.zipFirstName(ByteArrayInputStream(zip("readme.txt" to other))))
        assertEquals(null, RomFile.zipFirstName(ByteArrayInputStream(game))) // not a zip at all
    }

    @Test
    fun over32MiBIsRefusedAndExactly32MiBIsRead() {
        assertNotAGame(ByteArray(RomFile.MAX_SIZE + 1), "33 MiB")
        assertNotAGame(zip("big.gba" to ByteArray(RomFile.MAX_SIZE + 1)), "33 MiB zipped")
        assertEquals(RomFile.MAX_SIZE, read(ByteArray(RomFile.MAX_SIZE)).size)
        assertNotAGame(ByteArray(0), "an empty file")
    }
}
