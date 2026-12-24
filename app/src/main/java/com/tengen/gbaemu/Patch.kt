package com.tengen.gbaemu

import java.util.zip.CRC32

/** The patch file formats, told by the file's ending (any case). */
enum class PatchKind(val ending: String) {
    IPS(".ips"), UPS(".ups"), BPS(".bps");

    companion object {
        fun ofName(fileName: String): PatchKind? = entries.firstOrNull { fileName.endsWith(it.ending, ignoreCase = true) }
    }
}

/**
 * Applies IPS, UPS and BPS patches in memory. The source is never changed; the result is a new array, at most
 * [RomFile.MAX_SIZE] bytes. Anything wrong throws [Refused] with a [Reason].
 */
object Patch {
    enum class Reason { DAMAGED, WRONG_GAME, TOO_BIG }

    /** What an IPS patch for an SNES game was made for ([GameEntry.made]): the app finds out, a file without a copier
     * header, or one with it. */
    const val MADE_AUTO = 0
    const val MADE_BARE = 1
    const val MADE_HEADERED = 2

    private const val COPIER = 512 // the bytes of an SNES copier header
    private val CHECKSUMS = listOf(0x7FDC, 0xFFDC, 0x40FFDC, 0x407FDC) // where an SNES ROM keeps its checksum's complement and checksum

    class Refused(val reason: Reason) : Exception(reason.name)

    /** UPS / BPS: the original game's id (`GameId`), the source CRC32 in the patch's footer. IPS: null (no hint). */
    fun sourceId(patch: ByteArray, kind: PatchKind): String? =
        if (kind == PatchKind.IPS) null else "%08x".format(footer(patch, kind).first)

    /** [source] is the game a UPS / BPS patch naming [sourceId] was made from, in one of the forms [skipFor] knows. */
    fun fits(source: ByteArray, sourceId: String, console: Console? = null): Boolean = skipFor(source, sourceId, console) != null

    /**
     * Which form of [source] has the id [sourceId]: 0 the file as it is; 16 or 512 without that many bytes, an NES file's
     * header (19b: newer NES patches are made against headerless ROMs) or an SNES file's copier header (21d); -512 an SNES
     * file without a copier header behind one of zeros; null none of them.
     */
    private fun skipFor(source: ByteArray, sourceId: String, console: Console?): Int? = when (sourceId) {
        GameId.of(source) -> 0
        GameId.bare(source, console) -> if (Console.nesMagic(source)) 16 else 512
        GameId.zeroHeader(source, console) -> -512
        else -> null
    }

    /** The patched game, with a header exactly when [source] has one: a UPS / BPS patch made for another form of the file
     * ([skipFor], and for an SNES game's IPS [made]) is applied to that form, and the header put back in front or the zeros
     * dropped again. */
    fun apply(source: ByteArray, patch: ByteArray, kind: PatchKind, console: Console? = null, made: Int = MADE_AUTO): ByteArray {
        val skip = when {
            kind != PatchKind.IPS -> skipFor(source, sourceId(patch, kind)!!, console) ?: 0 // 0: refused below
            console == Console.SNES -> madeSkip(source, if (made == MADE_AUTO) ipsMadeFor(source, patch) else made)
            else -> 0
        }
        val from = form(source, skip)
        val out = when (kind) {
            PatchKind.IPS -> ips(from, patch)
            PatchKind.UPS -> ups(from, patch)
            PatchKind.BPS -> bps(from, patch)
        }
        if (out.size <= maxOf(0, -skip)) refuse(Reason.DAMAGED)
        if (out.size.toLong() + skip > RomFile.MAX_SIZE) refuse(Reason.TOO_BIG)
        return if (skip > 0) source.copyOf(skip) + out else if (skip < 0) out.copyOfRange(-skip, out.size) else out
    }

    /** [source] without its first [skip] bytes, or behind that many zeros when it is negative. */
    private fun form(source: ByteArray, skip: Int): ByteArray =
        if (skip > 0) source.copyOfRange(skip, source.size) else if (skip < 0) ByteArray(-skip) + source else source

    private fun hasCopierHeader(source: ByteArray) = source.size % 0x2000 == COPIER

    /** The [form] of [source] a patch [made] for one kind of file goes on. */
    private fun madeSkip(source: ByteArray, made: Int): Int = when {
        (made == MADE_HEADERED) == hasCopierHeader(source) -> 0
        source.size <= COPIER -> refuse(Reason.DAMAGED) // no game: nothing after the header, or less than one
        else -> if (made == MADE_HEADERED) -COPIER else COPIER
    }

    /**
     * What Auto takes an IPS [patch] for the SNES file [source] to be made for, [MADE_BARE] or [MADE_HEADERED]: the form in
     * which it writes a right checksum pair where the ROM keeps it; else the form whose bytes add up to the checksum it
     * holds; if neither tells the two apart, the kind of file [source] is.
     */
    fun ipsMadeFor(source: ByteArray, patch: ByteArray): Int {
        val plain = if (hasCopierHeader(source)) MADE_HEADERED else MADE_BARE
        if (source.size <= COPIER) return plain // there is no other form
        fun evidence(made: Int): Pair<Boolean, Boolean> {
            val rom = if (made == MADE_HEADERED) COPIER else 0
            val written = HashSet<Int>()
            val out = ips(form(source, madeSkip(source, made)), patch) { from, to ->
                CHECKSUMS.filterTo(written) { from < rom + it + 4 && to > rom + it }
            }
            fun word(at: Int) = (out[rom + at].toInt() and 0xFF) or ((out[rom + at + 1].toInt() and 0xFF) shl 8)
            val right = CHECKSUMS.filter { rom + it + 4 <= out.size && word(it) + word(it + 2) == 0xFFFF }
            return right.any { it in written } to right.any { word(it + 2) == sum(out, rom) }
        }
        val bare = evidence(MADE_BARE)
        val headered = evidence(MADE_HEADERED)
        return when {
            bare.first != headered.first -> if (bare.first) MADE_BARE else MADE_HEADERED
            bare.second != headered.second -> if (bare.second) MADE_BARE else MADE_HEADERED
            else -> plain
        }
    }

    /** An SNES ROM's checksum, the ROM starting at [from]: its bytes added up, the part past a power of two counted as often
     * as it takes to fill one up. */
    private fun sum(b: ByteArray, from: Int): Int {
        val whole = (b.size - from).takeHighestOneBit()
        var sum = 0
        for (i in from until from + whole) sum += b[i].toInt() and 0xFF
        val rest = b.size - from - whole
        if (rest > 0) {
            val filled = rest.takeHighestOneBit().let { if (it < rest) it * 2 else it }
            sum += sum(b, from + whole) * (whole / filled)
        }
        return sum and 0xFFFF
    }

    private fun refuse(reason: Reason): Nothing = throw Refused(reason)

    private fun crc(b: ByteArray) = CRC32().apply { update(b) }.value

    /** Reads [b] up to [end]; any read past it is [Reason.DAMAGED]. */
    private class Reader(val b: ByteArray, var pos: Int, val end: Int) {
        fun u8(): Int = if (pos < end) b[pos++].toInt() and 0xFF else refuse(Reason.DAMAGED)

        fun be(n: Int): Int {
            var v = 0
            repeat(n) { v = (v shl 8) or u8() }
            return v
        }

        /** beat's number: 7 bits a byte, the top bit ends it; over 5 bytes is damaged (no real size needs more). */
        fun number(): Long {
            var value = 0L
            var shift = 1L
            repeat(5) {
                val x = u8()
                value += (x and 0x7F) * shift
                if (x and 0x80 != 0) return value
                shift = shift shl 7
                value += shift
            }
            refuse(Reason.DAMAGED)
        }
    }

    /** IPS: `PATCH`, records (offset, size, data; size 0 = a run of one byte), `EOF`, an optional 3-byte truncate size.
     * [wrote] gets where each record starts and ends in the result. */
    private fun ips(source: ByteArray, patch: ByteArray, wrote: (from: Int, to: Int) -> Unit = { _, _ -> }): ByteArray {
        if (!patch.copyOf(5).contentEquals("PATCH".toByteArray())) refuse(Reason.DAMAGED)
        // An IPS reaches at most 0xFFFFFF + 0xFFFF bytes, under RomFile.MAX_SIZE, so the result never passes the cap.
        var out = source.copyOf()
        var size = source.size
        val r = Reader(patch, 5, patch.size)
        while (true) {
            val offset = r.be(3)
            if (offset == 0x454F46) break // "EOF"
            var length = r.be(2)
            val run = length == 0
            if (run) length = r.be(2)
            val end = offset + length
            if (end > out.size) out = out.copyOf(maxOf(end, minOf(out.size * 2, RomFile.MAX_SIZE)))
            size = maxOf(size, end)
            wrote(offset, end)
            if (run) out.fill(r.u8().toByte(), offset, end) else repeat(length) { out[offset + it] = r.u8().toByte() }
        }
        when (r.end - r.pos) {
            0 -> {}
            3 -> size = r.be(3)
            else -> refuse(Reason.DAMAGED)
        }
        return out.copyOf(size)
    }

    /** UPS / BPS footer: checks the magic and the patch's own CRC; gives the source and target CRC. */
    private fun footer(patch: ByteArray, kind: PatchKind): Pair<Long, Long> {
        val magic = (if (kind == PatchKind.UPS) "UPS1" else "BPS1").toByteArray()
        if (patch.size < 4 + 12 || !patch.copyOf(4).contentEquals(magic)) refuse(Reason.DAMAGED)
        fun le32(at: Int) = (0 until 4).fold(0L) { v, i -> v or ((patch[at + i].toLong() and 0xFF) shl (8 * i)) }
        val n = patch.size
        if (CRC32().apply { update(patch, 0, n - 4) }.value != le32(n - 4)) refuse(Reason.DAMAGED)
        return le32(n - 12) to le32(n - 8)
    }

    /** The source must be the game the patch was made from; the target must fit. Checked before allocating. */
    private fun checkSizes(source: ByteArray, sourceSize: Long, sourceCrc: Long, targetSize: Long) {
        if (sourceSize != source.size.toLong() || crc(source) != sourceCrc) refuse(Reason.WRONG_GAME)
        if (targetSize > RomFile.MAX_SIZE) refuse(Reason.TOO_BIG)
    }

    private fun checkTarget(out: ByteArray, targetCrc: Long): ByteArray =
        if (crc(out) != targetCrc) refuse(Reason.DAMAGED) else out

    /** UPS: the source resized to the target size, XORed by runs (skip, bytes up to and including a 0). */
    private fun ups(source: ByteArray, patch: ByteArray): ByteArray {
        val (sourceCrc, targetCrc) = footer(patch, PatchKind.UPS)
        val r = Reader(patch, 4, patch.size - 12)
        val sourceSize = r.number()
        val targetSize = r.number()
        checkSizes(source, sourceSize, sourceCrc, targetSize)
        val out = source.copyOf(targetSize.toInt())
        var pos = 0L
        while (r.pos < r.end) {
            pos += r.number()
            while (true) {
                val x = r.u8()
                if (pos < out.size) out[pos.toInt()] = (out[pos.toInt()].toInt() xor x).toByte() // past the end: no effect
                pos++
                if (x == 0) break
            }
        }
        return checkTarget(out, targetCrc)
    }

    /** BPS: actions source read, target read, source copy, target copy (copies at relative offsets kept per kind). */
    private fun bps(source: ByteArray, patch: ByteArray): ByteArray {
        val (sourceCrc, targetCrc) = footer(patch, PatchKind.BPS)
        val r = Reader(patch, 4, patch.size - 12)
        val sourceSize = r.number()
        val targetSize = r.number()
        val metadata = r.number()
        checkSizes(source, sourceSize, sourceCrc, targetSize)
        if (metadata > r.end - r.pos) refuse(Reason.DAMAGED)
        r.pos += metadata.toInt()
        val out = ByteArray(targetSize.toInt())
        var o = 0
        var sourceAt = 0L
        var targetAt = 0L
        fun delta(): Long = r.number().let { if (it and 1L != 0L) -(it shr 1) else it shr 1 }
        while (r.pos < r.end) {
            val data = r.number()
            val length = (data shr 2) + 1
            if (o + length > out.size) refuse(Reason.DAMAGED)
            val n = length.toInt()
            when ((data and 3).toInt()) {
                0 -> if (o + n > source.size) refuse(Reason.DAMAGED) else source.copyInto(out, o, o, o + n)
                1 -> repeat(n) { out[o + it] = r.u8().toByte() }
                2 -> {
                    sourceAt += delta()
                    if (sourceAt < 0 || sourceAt + n > source.size) refuse(Reason.DAMAGED)
                    source.copyInto(out, o, sourceAt.toInt(), sourceAt.toInt() + n)
                    sourceAt += n
                }
                else -> {
                    targetAt += delta()
                    if (targetAt < 0 || targetAt >= o) refuse(Reason.DAMAGED)
                    val from = targetAt.toInt()
                    repeat(n) { out[o + it] = out[from + it] } // byte by byte: may read what it just wrote
                    targetAt += n
                }
            }
            o += n
        }
        return checkTarget(out, targetCrc)
    }
}
