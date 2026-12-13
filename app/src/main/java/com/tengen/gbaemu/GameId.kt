package com.tengen.gbaemu

import java.util.zip.CRC32

/** A ROM's fingerprint, the name of its save file: the CRC32 of its bytes as 8 lowercase hex digits. */
object GameId {
    fun of(rom: ByteArray): String = "%08x".format(CRC32().apply { update(rom) }.value)

    /** An NES file's id without its 16-byte header (the CRC of the rest), which headerless patches and lists use; null
     * for a file that is not longer than 16 bytes or lacks the NES magic. */
    fun bare(rom: ByteArray): String? =
        if (rom.size > 16 && Console.nesMagic(rom)) "%08x".format(CRC32().apply { update(rom, 16, rom.size - 16) }.value) else null
}
