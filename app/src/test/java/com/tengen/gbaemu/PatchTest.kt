package com.tengen.gbaemu

import java.io.ByteArrayOutputStream
import java.util.zip.CRC32
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Assert.fail
import org.junit.Test

class PatchTest {
    // Made-up bytes only: every patch below is built by hand here.
    private val source = "ABCDEFGHIJ".toByteArray()

    private fun crc(b: ByteArray) = CRC32().apply { update(b) }.value

    private fun bytes(vararg parts: ByteArray) = ByteArrayOutputStream().apply { parts.forEach { write(it) } }.toByteArray()
    private fun be(v: Int, n: Int) = ByteArray(n) { (v shr (8 * (n - 1 - it))).toByte() }
    private fun le32(v: Long) = ByteArray(4) { (v shr (8 * it)).toByte() }

    /** The beat varint: 7 bits a byte, the top bit ends it, each continuing byte adds one more step. */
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

    // IPS
    private fun rec(offset: Int, data: ByteArray) = bytes(be(offset, 3), be(data.size, 2), data)
    private fun rle(offset: Int, count: Int, value: Int) = bytes(be(offset, 3), be(0, 2), be(count, 2), byteArrayOf(value.toByte()))
    private fun ips(vararg records: ByteArray, truncate: Int? = null) =
        bytes("PATCH".toByteArray(), *records, "EOF".toByteArray(), truncate?.let { be(it, 3) } ?: ByteArray(0))

    // UPS / BPS footer: source CRC, target CRC, then the CRC of everything before it.
    private fun withFooter(body: ByteArray, srcCrc: Long, tgtCrc: Long): ByteArray {
        val head = bytes(body, le32(srcCrc), le32(tgtCrc))
        return bytes(head, le32(crc(head)))
    }

    private fun upsRaw(srcSize: Long, tgtSize: Long, runs: ByteArray, srcCrc: Long, tgtCrc: Long) =
        withFooter(bytes("UPS1".toByteArray(), varint(srcSize), varint(tgtSize), runs), srcCrc, tgtCrc)

    /** XOR runs from the source (resized to the target, zero-filled) to the target. */
    private fun ups(source: ByteArray, target: ByteArray): ByteArray {
        val resized = source.copyOf(target.size)
        val runs = ByteArrayOutputStream()
        var pos = 0
        var i = 0
        while (i < target.size) {
            if (resized[i] == target[i]) { i++; continue }
            runs.write(varint((i - pos).toLong()))
            while (i < target.size && resized[i] != target[i]) { runs.write(resized[i].toInt() xor target[i].toInt()); i++ }
            runs.write(0)
            i++
            pos = i
        }
        return upsRaw(source.size.toLong(), target.size.toLong(), runs.toByteArray(), crc(source), crc(target))
    }

    // BPS actions, encoded by hand
    private fun action(kind: Int, length: Int) = varint(((length - 1).toLong() shl 2) or kind.toLong())
    private fun offset(delta: Int) = varint((Math.abs(delta).toLong() shl 1) or (if (delta < 0) 1L else 0L))
    private fun sourceRead(length: Int) = action(0, length)
    private fun targetRead(data: ByteArray) = bytes(action(1, data.size), data)
    private fun sourceCopy(length: Int, delta: Int) = bytes(action(2, length), offset(delta))
    private fun targetCopy(length: Int, delta: Int) = bytes(action(3, length), offset(delta))

    private fun bpsRaw(srcSize: Long, tgtSize: Long, actions: List<ByteArray>, srcCrc: Long, tgtCrc: Long): ByteArray {
        val meta = "made up".toByteArray()
        val body = bytes("BPS1".toByteArray(), varint(srcSize), varint(tgtSize), varint(meta.size.toLong()), meta, *actions.toTypedArray())
        return withFooter(body, srcCrc, tgtCrc)
    }

    private fun bps(source: ByteArray, target: ByteArray, actions: List<ByteArray>) =
        bpsRaw(source.size.toLong(), target.size.toLong(), actions, crc(source), crc(target))

    // One patch with every action kind: "ABC" read, "xy" written, "HI" copied forward, "BCD" back, "CDCD" from itself.
    private val bpsTarget = "ABCxyHIBCDCDCD".toByteArray()
    private val bpsActions = listOf(
        sourceRead(3),
        targetRead("xy".toByteArray()),
        sourceCopy(2, 7), // source 7..8, then the source offset is 9
        sourceCopy(3, -8), // source 1..3
        targetCopy(4, 8), // target 8, 9, then the bytes it just wrote
    )

    private fun refused(reason: Patch.Reason, block: () -> Any?) {
        try {
            block()
            fail("not refused, expected $reason")
        } catch (e: Patch.Refused) {
            assertEquals(reason, e.reason)
        }
    }

    @Test
    fun kindsAreToldByTheEndingInAnyCase() {
        assertEquals(PatchKind.IPS, PatchKind.ofName("A.IPS"))
        assertEquals(PatchKind.UPS, PatchKind.ofName("dir/b.Ups"))
        assertEquals(PatchKind.BPS, PatchKind.ofName("a.bps"))
        assertNull(PatchKind.ofName("a.gba"))
        assertNull(PatchKind.ofName("ips"))
    }

    @Test
    fun ipsPlainRecords() {
        val out = Patch.apply(source, ips(rec(0, "ab".toByteArray()), rec(5, "z".toByteArray())), PatchKind.IPS)
        assertArrayEquals("abCDEzGHIJ".toByteArray(), out)
        assertNull(Patch.sourceId(ips(), PatchKind.IPS))
    }

    @Test
    fun ipsRleRecord() =
        assertArrayEquals("ABqqqqGHIJ".toByteArray(), Patch.apply(source, ips(rle(2, 4, 'q'.code)), PatchKind.IPS))

    @Test
    fun ipsTruncates() =
        assertArrayEquals("xBCD".toByteArray(), Patch.apply(source, ips(rec(0, "x".toByteArray()), truncate = 4), PatchKind.IPS))

    @Test
    fun ipsGrowsTheFile() {
        val out = Patch.apply(source, ips(rec(12, "end".toByteArray())), PatchKind.IPS)
        assertArrayEquals(bytes(source, byteArrayOf(0, 0), "end".toByteArray()), out)
    }

    @Test
    fun ipsWithoutMagicIsDamaged() {
        refused(Patch.Reason.DAMAGED) { Patch.apply(source, "PATCX".toByteArray() + "EOF".toByteArray(), PatchKind.IPS) }
        refused(Patch.Reason.DAMAGED) { Patch.apply(source, "PATCH".toByteArray() + rec(0, "x".toByteArray()), PatchKind.IPS) } // no EOF
        refused(Patch.Reason.DAMAGED) { Patch.apply(source, "PATCH".toByteArray() + be(1, 3) + be(9, 2), PatchKind.IPS) } // data cut short
    }

    /** IPS reaches at most offset 0xFFFFFF + 0xFFFF bytes, under RomFile.MAX_SIZE: no IPS can pass the cap. */
    @Test
    fun ipsCannotPassTheCap() {
        val out = Patch.apply(source, ips(rle(0xFFFFFF, 0xFFFF, 7)), PatchKind.IPS)
        assertEquals(0xFFFFFF + 0xFFFF, out.size)
        assertTrue(out.size < RomFile.MAX_SIZE)
        assertEquals(7.toByte(), out.last())
    }

    @Test
    fun upsXorsAndResizes() {
        val longer = "ABxDEFGHIJKLMNOP".toByteArray()
        assertArrayEquals(longer, Patch.apply(source, ups(source, longer), PatchKind.UPS))
        val shorter = "zBCDEf".toByteArray()
        assertArrayEquals(shorter, Patch.apply(source, ups(source, shorter), PatchKind.UPS))
    }

    @Test
    fun upsSourceIdIsTheFootersCrc() =
        assertEquals(GameId.of(source), Patch.sourceId(ups(source, "ABCDEFGHIX".toByteArray()), PatchKind.UPS))

    @Test
    fun upsWrongSourceIsRefused() {
        val patch = ups(source, "ABCDEFGHIX".toByteArray())
        refused(Patch.Reason.WRONG_GAME) { Patch.apply("ABCDEFGHIK".toByteArray(), patch, PatchKind.UPS) } // same size
        refused(Patch.Reason.WRONG_GAME) { Patch.apply("ABC".toByteArray(), patch, PatchKind.UPS) }
    }

    @Test
    fun upsBadPatchCrcIsDamaged() {
        val patch = ups(source, "ABCDEFGHIX".toByteArray())
        patch[patch.size - 1] = (patch[patch.size - 1] + 1).toByte()
        refused(Patch.Reason.DAMAGED) { Patch.apply(source, patch, PatchKind.UPS) }
        refused(Patch.Reason.DAMAGED) { Patch.sourceId(patch, PatchKind.UPS) }
        refused(Patch.Reason.DAMAGED) { Patch.sourceId("UPS1".toByteArray(), PatchKind.UPS) } // too short for a footer
    }

    @Test
    fun upsBadTargetCrcIsDamaged() {
        val runs = bytes(varint(9), byteArrayOf(1, 0))
        val patch = upsRaw(10, 10, runs, crc(source), crc("something else".toByteArray()))
        refused(Patch.Reason.DAMAGED) { Patch.apply(source, patch, PatchKind.UPS) }
    }

    @Test
    fun bpsEveryActionKind() {
        val patch = bps(source, bpsTarget, bpsActions)
        assertArrayEquals(bpsTarget, Patch.apply(source, patch, PatchKind.BPS))
        assertEquals(GameId.of(source), Patch.sourceId(patch, PatchKind.BPS))
    }

    @Test
    fun bpsWrongSourceIsRefused() =
        refused(Patch.Reason.WRONG_GAME) { Patch.apply("ABCDEFGHIK".toByteArray(), bps(source, bpsTarget, bpsActions), PatchKind.BPS) }

    @Test
    fun bpsBadPatchCrcIsDamaged() {
        val patch = bps(source, bpsTarget, bpsActions)
        patch[6] = (patch[6] + 1).toByte()
        refused(Patch.Reason.DAMAGED) { Patch.apply(source, patch, PatchKind.BPS) }
        refused(Patch.Reason.DAMAGED) { Patch.apply(source, "UPS1".toByteArray() + patch.copyOfRange(4, patch.size), PatchKind.BPS) }
    }

    @Test
    fun bpsBadTargetCrcIsDamaged() {
        val patch = bpsRaw(10, bpsTarget.size.toLong(), bpsActions, crc(source), crc("something else".toByteArray()))
        refused(Patch.Reason.DAMAGED) { Patch.apply(source, patch, PatchKind.BPS) }
    }

    @Test
    fun bpsCopyOutsideIsRefused() {
        fun damaged(target: ByteArray, vararg actions: ByteArray) =
            refused(Patch.Reason.DAMAGED) { Patch.apply(source, bps(source, target, actions.toList()), PatchKind.BPS) }
        damaged("A".toByteArray(), sourceCopy(1, -1)) // before the source
        damaged("AB".toByteArray(), sourceCopy(2, 9)) // past the source's end
        damaged("AB".toByteArray(), sourceRead(1), targetCopy(1, 1)) // a target byte not written yet
        damaged("AB".toByteArray(), sourceRead(1), targetCopy(1, -1)) // before the target
        damaged("A".toByteArray(), sourceRead(2)) // past the target's end
        damaged(ByteArray(12), targetRead(ByteArray(11)), sourceRead(1)) // a source read past the source's end
        damaged(ByteArray(0)) // an empty result
    }

    @Test
    fun aHugeTargetIsRefusedBeforeAllocating() {
        refused(Patch.Reason.TOO_BIG) {
            Patch.apply(source, upsRaw(10, 0xFFFFFFFFL, ByteArray(0), crc(source), 0), PatchKind.UPS)
        }
        refused(Patch.Reason.TOO_BIG) {
            Patch.apply(source, bpsRaw(10, 0xFFFFFFFFL, emptyList(), crc(source), 0), PatchKind.BPS)
        }
        refused(Patch.Reason.TOO_BIG) {
            Patch.apply(source, bpsRaw(10, RomFile.MAX_SIZE + 1L, emptyList(), crc(source), 0), PatchKind.BPS)
        }
    }

    @Test
    fun anEndlessNumberIsRefused() {
        val zeros = ByteArray(64)
        refused(Patch.Reason.DAMAGED) { Patch.apply(source, withFooter(bytes("UPS1".toByteArray(), zeros), crc(source), 0), PatchKind.UPS) }
        refused(Patch.Reason.DAMAGED) { Patch.apply(source, withFooter(bytes("BPS1".toByteArray(), zeros), crc(source), 0), PatchKind.BPS) }
    }

    @Test
    fun theSourceIsNeverChanged() {
        val copy = source.copyOf()
        Patch.apply(source, ips(rec(0, "zz".toByteArray()), rle(12, 3, 1)), PatchKind.IPS)
        Patch.apply(source, ups(source, "AxCDEFGHIJKL".toByteArray()), PatchKind.UPS)
        Patch.apply(source, bps(source, bpsTarget, bpsActions), PatchKind.BPS)
        assertArrayEquals(copy, source)
    }

    // 19b: patches made for headerless NES ROMs (the No-Intro form). A made-up NES file: the magic, a header, 32 KiB.
    private val nesHeader = byteArrayOf(0x4E, 0x45, 0x53, 0x1A, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)
    private val nesBody = ByteArray(0x8000) { (it * 13 + 5).toByte() }
    private val nes = bytes(nesHeader, nesBody)
    private val nesBodyHacked = nesBody.copyOf().also { it[0x1234] = 0x77 }

    @Test
    fun aHeaderlessUpsAppliesToAHeaderedNesGame() {
        val out = Patch.apply(nes, ups(nesBody, nesBodyHacked), PatchKind.UPS)
        assertArrayEquals(bytes(nesHeader, nesBodyHacked), out) // the header kept, the byte patched
    }

    @Test
    fun aHeaderlessBpsAppliesToAHeaderedNesGame() {
        val patch = bps(nesBody, nesBodyHacked, listOf(sourceRead(0x1234), targetRead(byteArrayOf(0x77)), sourceRead(0x8000 - 0x1235)))
        assertArrayEquals(bytes(nesHeader, nesBodyHacked), Patch.apply(nes, patch, PatchKind.BPS))
    }

    @Test
    fun aHeaderedPatchStillAppliesAsBefore() {
        val hacked = bytes(nesHeader, nesBodyHacked)
        assertArrayEquals(hacked, Patch.apply(nes, ups(nes, hacked), PatchKind.UPS))
    }

    @Test
    fun headerlessMatchingIsOnlyForNesGames() {
        val notNes = bytes(ByteArray(16) { 0x11 }, nesBody) // the same bytes after 16, no NES magic
        refused(Patch.Reason.WRONG_GAME) { Patch.apply(notNes, ups(nesBody, nesBodyHacked), PatchKind.UPS) }
        assertTrue(!Patch.fits(notNes, GameId.of(nesBody)))
    }

    @Test
    fun fitsAcceptsBothIds() {
        assertTrue(Patch.fits(nes, GameId.of(nes)))
        assertTrue(Patch.fits(nes, GameId.of(nesBody)))
        assertTrue(!Patch.fits(nes, GameId.of(nesBodyHacked)))
    }

    @Test
    fun aTinyNesFileIsNotHeaderless() {
        assertTrue(Patch.fits(nesHeader, GameId.of(nesHeader))) // 16 bytes: only the whole id
        assertTrue(!Patch.fits(nesHeader, GameId.of(ByteArray(0))))
        refused(Patch.Reason.WRONG_GAME) { Patch.apply(nesHeader, ups(ByteArray(0), byteArrayOf(1)), PatchKind.UPS) }
    }

    // 21d: SNES files exist with and without a 512-byte copier header, and patches were made for both. A made-up image of
    // 64 KiB, the same behind a header, and the same behind 512 zeros (what a patch for a headered file is tried against
    // when the player's file has no header).
    private val snes = ByteArray(0x10000) { (it * 11 + 3).toByte() }
    private val snesHacked = snes.copyOf().also { it[0x4321] = 0x77 }
    private val copier = ByteArray(512) { if (it < 8) (it + 1).toByte() else 0 }
    private val headered = bytes(copier, snes)
    private val zeros = ByteArray(512)

    /** A BPS that changes the one byte at [at]. */
    private fun bpsAt(source: ByteArray, target: ByteArray, at: Int) =
        bps(source, target, listOf(sourceRead(at), targetRead(byteArrayOf(target[at])), sourceRead(source.size - at - 1)))

    @Test
    fun aHeaderlessUpsAppliesToAHeaderedSnesGame() {
        val out = Patch.apply(headered, ups(snes, snesHacked), PatchKind.UPS, Console.SNES)
        assertArrayEquals(bytes(copier, snesHacked), out) // the header kept, the byte patched 512 further on
    }

    @Test
    fun aHeaderlessBpsAppliesToAHeaderedSnesGame() {
        val out = Patch.apply(headered, bpsAt(snes, snesHacked, 0x4321), PatchKind.BPS, Console.SNES)
        assertArrayEquals(bytes(copier, snesHacked), out)
    }

    @Test
    fun aHeaderedBpsAppliesToAHeaderlessSnesGame() {
        val patch = bpsAt(bytes(zeros, snes), bytes(zeros, snesHacked), 512 + 0x4321)
        assertArrayEquals(snesHacked, Patch.apply(snes, patch, PatchKind.BPS, Console.SNES)) // no header, the byte at its place
        val ups = ups(bytes(zeros, snes), bytes(zeros, snesHacked))
        assertArrayEquals(snesHacked, Patch.apply(snes, ups, PatchKind.UPS, Console.SNES))
    }

    @Test
    fun aHeaderedPatchWithAnotherHeadersBytesIsRefused() {
        val patch = ups(headered, bytes(copier, snesHacked))
        refused(Patch.Reason.WRONG_GAME) { Patch.apply(snes, patch, PatchKind.UPS, Console.SNES) }
        assertTrue(!Patch.fits(snes, GameId.of(headered), Console.SNES))
    }

    @Test
    fun aMatchingWholeFileStillAppliesAsBefore() {
        assertArrayEquals(snesHacked, Patch.apply(snes, ups(snes, snesHacked), PatchKind.UPS, Console.SNES))
        val both = bytes(copier, snesHacked)
        assertArrayEquals(both, Patch.apply(headered, ups(headered, both), PatchKind.UPS, Console.SNES))
        assertArrayEquals(both, Patch.apply(headered, bpsAt(headered, both, 512 + 0x4321), PatchKind.BPS, Console.SNES))
    }

    @Test
    fun copierHeaderMatchingIsOnlyForSnesGames() {
        for (console in listOf(Console.GBA, Console.NES, Console.SMS, null)) {
            refused(Patch.Reason.WRONG_GAME) { Patch.apply(headered, ups(snes, snesHacked), PatchKind.UPS, console) }
            refused(Patch.Reason.WRONG_GAME) { Patch.apply(snes, ups(bytes(zeros, snes), bytes(zeros, snesHacked)), PatchKind.UPS, console) }
        }
    }

    @Test
    fun fitsAcceptsTheThreeIds() {
        for (id in listOf(headered, snes)) assertTrue(Patch.fits(headered, GameId.of(id), Console.SNES))
        for (id in listOf(snes, bytes(zeros, snes))) assertTrue(Patch.fits(snes, GameId.of(id), Console.SNES))
        assertTrue(!Patch.fits(headered, GameId.of(bytes(zeros, headered)), Console.SNES)) // it has a header: none is added
        assertTrue(!Patch.fits(headered, GameId.of(snesHacked), Console.SNES))
        assertTrue(!Patch.fits(snes, GameId.of(snesHacked), Console.SNES))
        assertTrue(!Patch.fits(headered, GameId.of(snes))) // no console: only the whole file, as before
    }

    @Test
    fun thePatchedResultOverTheSizeLimitIsRefused() {
        val biggest = snes.copyOf(RomFile.MAX_SIZE) // allowed on its own; with the header in front it is over
        assertEquals(RomFile.MAX_SIZE, Patch.apply(snes, ups(snes, biggest), PatchKind.UPS, Console.SNES).size)
        refused(Patch.Reason.TOO_BIG) { Patch.apply(headered, ups(snes, biggest), PatchKind.UPS, Console.SNES) }
    }

    @Test
    fun aHeaderedPatchThatLeavesOnlyTheHeaderIsRefused() {
        val patch = ups(bytes(zeros, snes), zeros)
        refused(Patch.Reason.DAMAGED) { Patch.apply(snes, patch, PatchKind.UPS, Console.SNES) }
    }

    // 21d, IPS: no patch of this kind says which form of the file it was made for, so Auto looks at what it writes. Images
    // with a right checksum pair at the LoROM and the HiROM place; no byte is the same 512 further on.
    private fun signed(image: ByteArray, at: Int): ByteArray {
        byteArrayOf(-1, -1, 0, 0).copyInto(image, at)
        val sum = image.sumOf { it.toInt() and 0xFF } and 0xFFFF
        val not = sum xor 0xFFFF
        byteArrayOf(not.toByte(), (not shr 8).toByte(), sum.toByte(), (sum shr 8).toByte()).copyInto(image, at)
        return image
    }
    private fun game(at: Int, size: Int = 0x10000) = signed(ByteArray(size) { (it * 11 + (it shr 8) * 7).toByte() }, at)
    private fun changed(rom: ByteArray, vararg bytes: Pair<Int, Int>) = rom.copyOf().also { for ((at, by) in bytes) it[at] = (it[at] + by).toByte() }

    /** An IPS writing [target]'s bytes at [places] (each a first byte and a length); [shift] 512: made for the file with a header. */
    private fun ipsOf(target: ByteArray, shift: Int, vararg places: Pair<Int, Int>) =
        ips(*places.map { (at, n) -> rec(at + shift, target.copyOfRange(at, at + n)) }.toTypedArray())

    private val lorom = game(0x7FDC)
    private val loromHacked = signed(changed(lorom, 0x4321 to 1), 0x7FDC)
    private fun signedIps(shift: Int) = ipsOf(loromHacked, shift, 0x4321 to 1, 0x7FDC to 4)

    @Test
    fun autoReadsTheChecksumRecord() {
        for (at in listOf(0x7FDC, 0xFFDC, 0x40FFDC, 0x407FDC)) { // the four places core_snes' cart.c knows
            val rom = game(at, if (at > 0x400000) 0x500000 else 0x10000)
            val hacked = signed(changed(rom, 0x4321 to 1), at)
            for (file in listOf(rom, bytes(copier, rom))) {
                assertEquals(Patch.MADE_BARE, Patch.ipsMadeFor(file, ipsOf(hacked, 0, 0x4321 to 1, at to 4)))
                assertEquals(Patch.MADE_HEADERED, Patch.ipsMadeFor(file, ipsOf(hacked, 512, 0x4321 to 1, at to 4)))
            }
        }
    }

    @Test
    fun autoFallsBackToTheSums() {
        val same = changed(lorom, 0x1000 to 1, 0x2345 to -1) // the pair stays right, so the patch leaves it alone
        for (file in listOf(lorom, bytes(copier, lorom))) {
            assertEquals(Patch.MADE_BARE, Patch.ipsMadeFor(file, ipsOf(same, 0, 0x1000 to 1, 0x2345 to 1)))
            assertEquals(Patch.MADE_HEADERED, Patch.ipsMadeFor(file, ipsOf(same, 512, 0x1000 to 1, 0x2345 to 1)))
        }
    }

    /** A file that is not a power of two long counts its last part as often as it takes to fill one up. */
    @Test
    fun theSumOfAnOddSizeCountsTheLastPartAgain() {
        val rom = ByteArray(0x18000) { (it * 11 + (it shr 8) * 7).toByte() }
        byteArrayOf(-1, -1, 0, 0).copyInto(rom, 0x7FDC)
        val sum = (rom.sumOf { it.toInt() and 0xFF } + rom.drop(0x10000).sumOf { it.toInt() and 0xFF }) and 0xFFFF
        val not = sum xor 0xFFFF
        byteArrayOf(not.toByte(), (not shr 8).toByte(), sum.toByte(), (sum shr 8).toByte()).copyInto(rom, 0x7FDC)
        val same = changed(rom, 0x1000 to 1, 0x2345 to -1)
        assertEquals(Patch.MADE_HEADERED, Patch.ipsMadeFor(rom, ipsOf(same, 512, 0x1000 to 1, 0x2345 to 1)))
        assertEquals(Patch.MADE_BARE, Patch.ipsMadeFor(bytes(copier, rom), ipsOf(same, 0, 0x1000 to 1, 0x2345 to 1)))
    }

    @Test
    fun withNoEvidenceAutoIsThePlainForm() {
        for (shift in listOf(0, 512)) {
            val patch = ipsOf(changed(lorom, 0x4321 to 1), shift, 0x4321 to 1)
            assertEquals(Patch.MADE_BARE, Patch.ipsMadeFor(lorom, patch))
            assertEquals(Patch.MADE_HEADERED, Patch.ipsMadeFor(bytes(copier, lorom), patch))
        }
    }

    @Test
    fun aBarePatchOnAHeaderedFileKeepsTheHeader() {
        for (made in listOf(Patch.MADE_AUTO, Patch.MADE_BARE))
            assertArrayEquals(bytes(copier, loromHacked), Patch.apply(bytes(copier, lorom), signedIps(0), PatchKind.IPS, Console.SNES, made))
    }

    @Test
    fun aHeaderedPatchOnABareFileDropsTheZeros() {
        for (made in listOf(Patch.MADE_AUTO, Patch.MADE_HEADERED))
            assertArrayEquals(loromHacked, Patch.apply(lorom, signedIps(512), PatchKind.IPS, Console.SNES, made))
    }

    @Test
    fun aPatchForThePlayersKindOfFileAppliesAsItIs() {
        for (made in listOf(Patch.MADE_AUTO, Patch.MADE_BARE))
            assertArrayEquals(loromHacked, Patch.apply(lorom, signedIps(0), PatchKind.IPS, Console.SNES, made))
        for (made in listOf(Patch.MADE_AUTO, Patch.MADE_HEADERED))
            assertArrayEquals(bytes(copier, loromHacked), Patch.apply(bytes(copier, lorom), signedIps(512), PatchKind.IPS, Console.SNES, made))
    }

    @Test
    fun theOtherChoiceIsAnotherGame() {
        for (file in listOf(lorom, bytes(copier, lorom))) {
            val given = file.copyOf()
            val bare = Patch.apply(given, signedIps(0), PatchKind.IPS, Console.SNES, Patch.MADE_BARE)
            val headered = Patch.apply(given, signedIps(0), PatchKind.IPS, Console.SNES, Patch.MADE_HEADERED)
            assertEquals(file.size, bare.size)
            assertEquals(file.size, headered.size)
            assertNotEquals(GameId.of(bare), GameId.of(headered))
            assertArrayEquals(file, given)
        }
    }

    /** (A record past the end of the game is no fault: an IPS may make its game longer.) */
    @Test
    fun aRecordPastTheEndIsRefusedInEitherForm() {
        val cut = signedIps(0).let { it.copyOf(it.size - 5) }
        for (file in listOf(lorom, bytes(copier, lorom))) for (made in 0..2)
            refused(Patch.Reason.DAMAGED) { Patch.apply(file, cut, PatchKind.IPS, Console.SNES, made) }
    }

    @Test
    fun aHeaderedFormOnATinyFileIsRefused() {
        val patch = ips(rec(0, byteArrayOf(1)))
        refused(Patch.Reason.DAMAGED) { Patch.apply(ByteArray(100), patch, PatchKind.IPS, Console.SNES, Patch.MADE_HEADERED) }
        refused(Patch.Reason.DAMAGED) { Patch.apply(copier, patch, PatchKind.IPS, Console.SNES, Patch.MADE_BARE) } // only a header
        assertEquals(100, Patch.apply(ByteArray(100), patch, PatchKind.IPS, Console.SNES).size) // Auto: the plain form
    }

    @Test
    fun ipsForOtherConsolesIgnoresTheChoice() {
        for (console in listOf(Console.GBA, Console.NES, Console.SMS, null)) for (made in 0..2)
            assertArrayEquals(loromHacked, Patch.apply(lorom, signedIps(0), PatchKind.IPS, console, made))
    }
}
