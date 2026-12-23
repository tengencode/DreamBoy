package com.tengen.gbaemu

import java.util.zip.CRC32

/** A ROM's fingerprint, the name of its save file: the CRC32 of its bytes as 8 lowercase hex digits. */
object GameId {
    fun of(rom: ByteArray): String = "%08x".format(CRC32().apply { update(rom) }.value)

    /** The id of an NES file without its 16-byte header, or of an [Console.SNES] file without its 512-byte copier header
     * (the CRC of the rest), which headerless patches and lists use; null for a file without such a header or with nothing
     * after it. */
    fun bare(rom: ByteArray, console: Console? = null): String? {
        val skip = if (Console.nesMagic(rom)) 16 else if (console == Console.SNES && rom.size % 0x2000 == 512) 512 else return null
        return if (rom.size > skip) "%08x".format(CRC32().apply { update(rom, skip, rom.size - skip) }.value) else null
    }

    /** The id of an [Console.SNES] file without a copier header as it would be behind one of 512 zeros, which patches made
     * for a headered file may name; null for every other file. */
    fun zeroHeader(rom: ByteArray, console: Console?): String? =
        if (console != Console.SNES || rom.size % 0x2000 == 512) null
        else "%08x".format(CRC32().apply { update(ByteArray(512)); update(rom) }.value)
}
