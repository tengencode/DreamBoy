package com.tengen.gbaemu

import java.io.IOException
import java.io.InputStream

/**
 * A list entry's bytes: a plain game as [RomFile] reads it, or a patch cartridge as its original with the patch
 * applied in memory (the original's file is only read). Pure: opening a uri is passed in.
 */
object GameBytes {
    /** The bytes, and a file name [Console.of] can fall back on: the zip's inner name, else `x.<console>`. */
    class Read(val bytes: ByteArray, val nameHint: String?)

    /** A patch cartridge whose original is not known ([PatchMatch.State.PickOriginal]) or not in the list ([PatchMatch.State.Missing]). */
    class NoOriginal(val state: PatchMatch.State) : Exception(state::class.simpleName)

    /** Throws [RomFile.NotAGame], [Patch.Refused], [NoOriginal], or an IOException if a file can't be read. */
    fun read(entry: GameEntry, games: List<GameEntry>, open: (uri: String) -> InputStream?): Read {
        val kind = entry.patch ?: return plain(entry, open)
        val (source, patch) = parts(entry, games, open)
        return Read(Patch.apply(source.bytes, patch, kind, Console.of(source.bytes, source.nameHint), entry.made), source.nameHint)
    }

    /** What Auto takes the SNES game's IPS patch [entry] to be made for ([Patch.ipsMadeFor]); throws as [read]. */
    fun autoMade(entry: GameEntry, games: List<GameEntry>, open: (uri: String) -> InputStream?): Int =
        parts(entry, games, open).let { (source, patch) -> Patch.ipsMadeFor(source.bytes, patch) }

    /** A patch cartridge's original, and its patch file's bytes. */
    private fun parts(entry: GameEntry, games: List<GameEntry>, open: (uri: String) -> InputStream?): Pair<Read, ByteArray> {
        val state = PatchMatch.state(entry, games)
        val original = (state as? PatchMatch.State.Ready)?.original ?: throw NoOriginal(state)
        val patch = stream(entry, open).use(RomFile::readPatch).bytes
        val source = try { // the original's row is listed but its file is gone (or its permission): pick another
            plain(original, open)
        } catch (e: IOException) {
            throw NoOriginal(PatchMatch.State.Missing)
        } catch (e: SecurityException) {
            throw NoOriginal(PatchMatch.State.Missing)
        }
        return source to patch
    }

    private fun plain(entry: GameEntry, open: (String) -> InputStream?): Read {
        val named = stream(entry, open).use(RomFile::readNamed)
        // a game whose name says nothing: by its content, else tried as a GBA game, as before there were others
        val console = entry.console ?: Console.of(named.bytes, null) ?: Console.GBA
        return Read(named.bytes, named.zipName ?: if (console == Console.SNES) "x.sfc" else "x.${console.name.lowercase()}")
    }

    private fun stream(entry: GameEntry, open: (String) -> InputStream?) = open(entry.uri) ?: throw IOException("can't open ${entry.uri}")
}
