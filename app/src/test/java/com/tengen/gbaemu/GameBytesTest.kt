package com.tengen.gbaemu

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotEquals
import org.junit.Assert.fail
import org.junit.Test
import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.io.File
import java.util.zip.CRC32
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream

/** Reading a list entry's bytes: a plain game as before, a patch cartridge as its original with the patch applied. */
class GameBytesTest {
    /** A made-up 32 KiB Game Boy ROM with a valid header (so [Console.of] knows it by its content). */
    private fun gbRom(fill: Int = 0) = ByteArray(0x8000) { (it * 7 + fill).toByte() }.also { rom ->
        for (i in 0x134..0x14F) rom[i] = 0
        "TEST".toByteArray().copyInto(rom, 0x134)
        var sum = 0
        for (i in 0x134..0x14C) sum = sum - rom[i] - 1
        rom[0x14D] = sum.toByte()
    }

    private fun bytes(vararg parts: ByteArray) = ByteArrayOutputStream().apply { parts.forEach { write(it) } }.toByteArray()
    private fun crc(b: ByteArray) = CRC32().apply { update(b) }.value
    private fun le32(v: Long) = ByteArray(4) { (v shr (8 * it)).toByte() }

    /** An IPS writing [value] at [offset]. */
    private fun ips(offset: Int, value: Int) = bytes("PATCH".toByteArray(),
        byteArrayOf((offset shr 16).toByte(), (offset shr 8).toByte(), offset.toByte(), 0, 1, value.toByte()), "EOF".toByteArray())

    private fun varint(n: Long): ByteArray {
        val out = ByteArrayOutputStream()
        var v = n
        while (true) {
            val x = (v and 0x7F).toInt()
            v = v shr 7
            if (v == 0L) { out.write(0x80 or x); break }
            out.write(x)
            v--
        }
        return out.toByteArray()
    }

    /** A UPS from [source] to [target] (same size): one XOR run from the start, then the footer. */
    private fun ups(source: ByteArray, target: ByteArray): ByteArray {
        val xor = ByteArray(source.size) { (source[it].toInt() xor target[it].toInt()).toByte() }
        val first = xor.indexOfFirst { it != 0.toByte() }
        val last = xor.indexOfLast { it != 0.toByte() }
        val body = bytes("UPS1".toByteArray(), varint(source.size.toLong()), varint(target.size.toLong()),
            varint(first.toLong()), xor.copyOfRange(first, last + 1), byteArrayOf(0), le32(crc(source)), le32(crc(target)))
        return bytes(body, le32(crc(body)))
    }

    private fun zip(name: String, data: ByteArray): ByteArray {
        val out = ByteArrayOutputStream()
        ZipOutputStream(out).use { z ->
            z.putNextEntry(ZipEntry(name))
            z.write(data)
            z.closeEntry()
        }
        return out.toByteArray()
    }

    private val rom = gbRom()
    private val id = GameId.of(rom)
    private val game = GameEntry("docs/Game.gb", "content://tree/Game.gb", "Game", id = id, console = Console.GB)
    private fun cart(kind: PatchKind, original: String = id) =
        GameEntry("docs/Game${kind.ending}", "content://tree/Game${kind.ending}", "Game", patch = kind, original = original)

    /** An opener over made-up files: uri -> bytes. */
    private fun opener(vararg files: Pair<String, ByteArray>): (String) -> ByteArrayInputStream? {
        val map = files.toMap()
        return { uri -> map[uri]?.let(::ByteArrayInputStream) }
    }

    private fun noOriginal(block: () -> Any?): PatchMatch.State {
        try {
            block()
        } catch (e: GameBytes.NoOriginal) {
            return e.state
        }
        fail("no NoOriginal")
        error("unreachable")
    }

    @Test
    fun aPlainGameIsReadAsBefore() {
        val read = GameBytes.read(game, listOf(game), opener(game.uri to rom))
        assertArrayEquals(rom, read.bytes)
        assertEquals(Console.GB, Console.of(read.bytes, read.nameHint))
    }

    /** 21d: an SNES game with a careless header (as homebrew often has) is known only by its ending. */
    @Test
    fun anSnesGameWithNoValidHeaderIsReadAsOne() {
        val bytes = ByteArray(0x8000)
        val snes = GameEntry("docs/Quest.sfc", "content://tree/Quest.sfc", "Quest", console = Console.SNES)
        val read = GameBytes.read(snes, listOf(snes), opener(snes.uri to bytes))
        assertEquals(Console.SNES, Console.of(read.bytes, read.nameHint))
    }

    @Test
    fun aPatchCartridgeOpensPatched() {
        val ips = cart(PatchKind.IPS)
        val read = GameBytes.read(ips, listOf(game, ips), opener(game.uri to rom, ips.uri to ips(0x7FF0, 0x5A)))
        val expected = rom.copyOf().also { it[0x7FF0] = 0x5A }
        assertArrayEquals(expected, read.bytes)
        assertNotEquals(id, GameId.of(read.bytes))
        assertEquals(Console.GB, Console.of(read.bytes, read.nameHint))
    }

    @Test
    fun theOriginalIsUntouched() {
        val ips = cart(PatchKind.IPS)
        val file = rom.copyOf()
        GameBytes.read(ips, listOf(game, ips), opener(game.uri to file, ips.uri to ips(0x7FF0, 0x5A)))
        assertArrayEquals(rom, file)
    }

    @Test
    fun aPatchedGameHasItsOwnId() {
        val ips = cart(PatchKind.IPS)
        val patched = GameBytes.read(ips, listOf(game, ips), opener(game.uri to rom, ips.uri to ips(0x7FF0, 0x5A))).bytes
        val dir = File("files")
        assertNotEquals(SaveFiles.file(dir, id).name, SaveFiles.file(dir, GameId.of(patched)).name)
    }

    @Test
    fun aZippedOriginalWorks() {
        val zipped = game.copy(key = "docs/Game.zip", uri = "content://tree/Game.zip", console = null)
        val ips = cart(PatchKind.IPS)
        val read = GameBytes.read(ips, listOf(zipped, ips),
            opener(zipped.uri to zip("Game (World).gb", rom), ips.uri to ips(0x7FF0, 0x5A)))
        assertEquals(0x5A.toByte(), read.bytes[0x7FF0])
        assertEquals("Game (World).gb", read.nameHint)
        // a plain zipped game gives its inner name as the hint, too
        assertEquals("Game (World).gb", GameBytes.read(zipped, listOf(zipped), opener(zipped.uri to zip("Game (World).gb", rom))).nameHint)
    }

    @Test
    fun withoutItsOriginalItSaysWhy() {
        val ups = cart(PatchKind.UPS, original = "12345678") // a game not in the list
        val files = opener(game.uri to rom, ups.uri to ups(rom, gbRom(fill = 1)))
        assertEquals(PatchMatch.State.Missing, noOriginal { GameBytes.read(ups, listOf(game, ups), files) })
        val ips = cart(PatchKind.IPS, original = "") // asked once, not answered yet
        assertEquals(PatchMatch.State.PickOriginal, noOriginal { GameBytes.read(ips, listOf(game, ips), files) })
    }

    @Test
    fun anOriginalWhoseFileIsGoneIsMissing() {
        val ips = cart(PatchKind.IPS) // the original's row is still in the list, its file is not
        assertEquals(PatchMatch.State.Missing,
            noOriginal { GameBytes.read(ips, listOf(game, ips), opener(ips.uri to ips(0x7FF0, 0x5A))) })
        val noPermission: (String) -> ByteArrayInputStream? =
            { uri -> if (uri == game.uri) throw SecurityException("no permission") else ByteArrayInputStream(ips(0x7FF0, 0x5A)) }
        assertEquals(PatchMatch.State.Missing, noOriginal { GameBytes.read(ips, listOf(game, ips), noPermission) })
    }

    @Test
    fun aWrongUpsIsRefused() {
        val other = gbRom(fill = 3) // made for another version of the game
        val ups = cart(PatchKind.UPS)
        try {
            GameBytes.read(ups, listOf(game, ups), opener(game.uri to rom, ups.uri to ups(other, gbRom(fill = 1))))
            fail("not refused")
        } catch (e: Patch.Refused) {
            assertEquals(Patch.Reason.WRONG_GAME, e.reason)
        }
    }

    /** 19b: a UPS made for the headerless NES ROM opens patched on the headered file. */
    @Test
    fun aHeaderlessPatchCartridgeOpensPatched() {
        val header = byteArrayOf(0x4E, 0x45, 0x53, 0x1A, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)
        val body = ByteArray(0x8000) { (it * 3).toByte() }
        val nesRom = bytes(header, body)
        val nesGame = GameEntry("docs/N.nes", "content://tree/N.nes", "N", id = GameId.of(nesRom), console = Console.NES)
        val hacked = body.copyOf().also { it[0x100] = 0x42 }
        val cart = GameEntry("docs/N.ups", "content://tree/N.ups", "N", patch = PatchKind.UPS, original = nesGame.id)
        val file = nesRom.copyOf()
        val read = GameBytes.read(cart, listOf(nesGame, cart), opener(nesGame.uri to file, cart.uri to ups(body, hacked)))
        assertArrayEquals(bytes(header, hacked), read.bytes)
        assertNotEquals(nesGame.id, GameId.of(read.bytes))
        assertArrayEquals(nesRom, file) // the original unchanged
    }

    /** 21d: a UPS made for the SNES file without a copier header opens patched on the one with it, and the other way round. */
    @Test
    fun aPatchedSnesCartridgeOpensPatched() {
        val body = ByteArray(0x8000) { (it * 3).toByte() }
        val hacked = body.copyOf().also { it[0x100] = 0x42 }
        val zeros = ByteArray(512)
        fun open(name: String, file: ByteArray, patch: ByteArray, wanted: ByteArray) {
            val snes = GameEntry("docs/$name", "content://tree/$name", "S", id = GameId.of(file), console = Console.SNES)
            val cart = GameEntry("docs/S.ups", "content://tree/S.ups", "S", patch = PatchKind.UPS, original = snes.id)
            val given = file.copyOf()
            val read = GameBytes.read(cart, listOf(snes, cart), opener(snes.uri to given, cart.uri to patch))
            assertArrayEquals(wanted, read.bytes)
            assertNotEquals(snes.id, GameId.of(read.bytes))
            assertEquals(Console.SNES, Console.of(read.bytes, read.nameHint))
            assertArrayEquals(file, given) // the original unchanged
        }
        open("S.smc", bytes(zeros, body), ups(body, hacked), bytes(zeros, hacked))
        open("S.sfc", body, ups(bytes(zeros, body), bytes(zeros, hacked)), hacked)
    }

    /** 21d: an IPS over an SNES file goes on the form the entry says, and [GameBytes.autoMade] tells what Auto takes. */
    @Test
    fun anSnesIpsGoesOnTheFormItWasMadeFor() {
        val file = ByteArray(0x8000) { (it * 3 + (it shr 8)).toByte() }
        val snes = GameEntry("docs/S.sfc", "content://tree/S.sfc", "S", id = GameId.of(file), console = Console.SNES)
        val cart = GameEntry("docs/S.ips", "content://tree/S.ips", "S", patch = PatchKind.IPS, original = snes.id)
        val patch = "PATCH".toByteArray() + byteArrayOf(0, 2, 5, 0, 1, 0x42) + "EOF".toByteArray() // one byte at 0x205
        val open = opener(snes.uri to file, cart.uri to patch)
        fun with(made: Int) = GameBytes.read(cart.copy(made = made), listOf(snes, cart), open).bytes
        assertArrayEquals(file.copyOf().also { it[0x205] = 0x42 }, with(Patch.MADE_AUTO)) // no evidence: the plain form
        assertArrayEquals(with(Patch.MADE_AUTO), with(Patch.MADE_BARE))
        assertArrayEquals(file.copyOf().also { it[0x005] = 0x42 }, with(Patch.MADE_HEADERED))
        assertEquals(Patch.MADE_BARE, GameBytes.autoMade(cart, listOf(snes, cart), open))
        assertEquals(Patch.MADE_BARE, GameBytes.autoMade(cart.copy(made = Patch.MADE_HEADERED), listOf(snes, cart), open))
    }

    @Test
    fun aPatchedMasterSystemGameOpensPatched() {
        val smsRom = ByteArray(0x8000) { (it * 5).toByte() }
        val smsGame = GameEntry("docs/M.sms", "content://tree/M.sms", "M", id = GameId.of(smsRom), console = Console.SMS)
        val cart = GameEntry("docs/M.ips", "content://tree/M.ips", "M", patch = PatchKind.IPS, original = smsGame.id)
        val file = smsRom.copyOf()
        val read = GameBytes.read(cart, listOf(smsGame, cart), opener(smsGame.uri to file, cart.uri to ips(0x100, 0x42)))
        assertArrayEquals(smsRom.copyOf().also { it[0x100] = 0x42 }, read.bytes)
        assertNotEquals(smsGame.id, GameId.of(read.bytes))
        assertEquals(Console.SMS, Console.of(read.bytes, read.nameHint))
        assertArrayEquals(smsRom, file) // the original unchanged
    }

    private fun segaRom(region: Int) = ByteArray(0x8000) { (it * 5).toByte() }.also {
        "TMR SEGA".toByteArray().copyInto(it, 0x7FF0)
        it[0x7FFF] = (region shl 4 or 0x0C).toByte()
    }

    /** Spec 5.8 of milestone 20: a name that says nothing, then the header's region tells the console. */
    @Test
    fun aFileWithAnOddNameOpensByItsSegaHeader() {
        val odd = GameEntry("docs/quest.bin", "content://one/quest.bin", "quest.bin", outside = true)
        fun console(file: ByteArray) = GameBytes.read(odd, listOf(odd), opener(odd.uri to file)).let { Console.of(it.bytes, it.nameHint) }
        assertEquals(Console.SMS, console(segaRom(4)))
        assertEquals(Console.GG, console(segaRom(7)))
        assertEquals(Console.GG, console(zip("quest.bin", segaRom(7))))
        assertEquals(Console.GBA, console(ByteArray(0x8000))) // nothing known: tried as a GBA game, as before
    }
}
