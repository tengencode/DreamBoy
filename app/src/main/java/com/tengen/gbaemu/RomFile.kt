package com.tengen.gbaemu

import java.io.BufferedInputStream
import java.io.ByteArrayOutputStream
import java.io.InputStream
import java.util.zip.ZipInputStream

/**
 * A game's bytes from a game file (`.gba`, `.gb`, `.gbc`, `.nes`, `.sms`, `.gg`, `.sg`, `.sfc`, `.smc`), or from the first game file inside a `.zip`
 * (told apart by the zip's first bytes; without one, the first file that is a game by its content). A patch file (`.ips`, `.ups`, `.bps`) is read the same way ([readPatch]).
 */
object RomFile {
    const val MAX_SIZE = 32 * 1024 * 1024
    val GAME_ENDINGS = listOf(".gba", ".gb", ".gbc", ".nes", ".sms", ".gg", ".sg", ".sfc", ".smc")
    val PATCH_ENDINGS = PatchKind.entries.map { it.ending }

    private const val MAX_ODD = 8 * 1024 * 1024 + 512 // an oddly named file in a zip: as big as an SNES game with a copier header can be

    private fun isGameName(name: String) = GAME_ENDINGS.any { name.endsWith(it, ignoreCase = true) }
    private fun isPatchName(name: String) = PatchKind.ofName(name) != null

    /** Not a game this app can run: empty, over 32 MiB, or a zip without a game file inside. */
    class NotAGame(message: String) : Exception(message)

    /** A game's bytes and, when it came out of a zip, its file name in there (else null). */
    class Named(val bytes: ByteArray, val zipName: String?)

    /** Reads the game (closes nothing: the caller owns [input]). Throws [NotAGame], or an IOException if reading fails. */
    fun read(input: InputStream): ByteArray = readNamed(input).bytes

    fun readNamed(input: InputStream): Named = readFirst(input, ::isGameName, "no game file inside this zip", odd = true)

    /** A patch file's bytes: a plain patch file, or the first patch file inside a zip. Same limits as a game. */
    fun readPatch(input: InputStream): Named = readFirst(input, ::isPatchName, "no patch file inside this zip")

    private fun readFirst(input: InputStream, wanted: (String) -> Boolean, none: String, odd: Boolean = false): Named {
        val buf = BufferedInputStream(input)
        buf.mark(4)
        val head = ByteArray(4)
        var n = 0
        while (n < 4) {
            val r = buf.read(head, n, 4 - n)
            if (r < 0) break
            n += r
        }
        buf.reset()
        if (n == 4 && isZip(head)) {
            val zip = ZipInputStream(buf)
            var byContent: Named? = null
            while (true) {
                val e = zip.nextEntry ?: return byContent ?: throw NotAGame(none)
                if (e.isDirectory) continue
                if (wanted(e.name)) return Named(limited(zip), e.name)
                if (odd && byContent == null) byContent = oddGame(zip, e.name)
            }
        }
        return Named(limited(buf), null)
    }

    /** The zip's current file, if its content says it is a game although its name doesn't; else null. */
    private fun oddGame(zip: ZipInputStream, name: String): Named? = try {
        Named(limited(zip, MAX_ODD), name).takeIf { Console.of(it.bytes, name) != null }
    } catch (e: NotAGame) {
        null
    }

    /** The name of the first game file in the zip [input] (reads only as far as that name), or null: none, or no zip. */
    fun zipGameName(input: InputStream): String? = zipFirst(input, ::isGameName)

    /** The name of the first game **or** patch file in the zip [input] (it decides what the zip is), or null. */
    fun zipFirstName(input: InputStream): String? = zipFirst(input) { isGameName(it) || isPatchName(it) }

    /** The name that says what a picked file is: for a zip, the first game or patch file inside it (as the folder scan
     *  reads zips); else, or if the zip can't be read, the file's own [name]. */
    fun pickedName(name: String?, open: () -> InputStream?): String? {
        if (name == null || !name.endsWith(".zip", ignoreCase = true)) return name
        return try { open()?.use(::zipFirstName) } catch (e: Exception) { null } ?: name
    }

    private fun zipFirst(input: InputStream, wanted: (String) -> Boolean): String? = try {
        val zip = ZipInputStream(BufferedInputStream(input))
        generateSequence { zip.nextEntry }.firstOrNull { !it.isDirectory && wanted(it.name) }?.name
    } catch (e: Exception) {
        null
    }

    fun zipHasGame(input: InputStream): Boolean = zipGameName(input) != null

    private fun isZip(head: ByteArray) = head[0] == 'P'.code.toByte() && head[1] == 'K'.code.toByte() &&
        head[2] == 3.toByte() && head[3] == 4.toByte()

    /** All of [input], refusing more than [max] bytes (and nothing at all). */
    private fun limited(input: InputStream, max: Int = MAX_SIZE): ByteArray {
        val out = ByteArrayOutputStream()
        val chunk = ByteArray(64 * 1024)
        while (true) {
            val n = input.read(chunk)
            if (n < 0) break
            out.write(chunk, 0, n)
            if (out.size() > max) throw NotAGame("over ${max shr 20} MiB")
        }
        if (out.size() == 0) throw NotAGame("an empty file")
        return out.toByteArray()
    }
}
