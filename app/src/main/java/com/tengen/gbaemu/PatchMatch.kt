package com.tengen.gbaemu

/**
 * Which game a patch cartridge patches. Its [GameEntry.original] is an id: UPS / BPS read it from the patch's footer
 * (the source CRC32, the same number as [GameId]); IPS carries none, so it is matched by name or picked by the player.
 * Only plain games (patch == null) are originals. Pure: reading files is passed in.
 */
object PatchMatch {
    sealed interface State {
        data class Ready(val original: GameEntry) : State
        object PickOriginal : State
        object Missing : State
    }

    private fun plain(games: List<GameEntry>) = games.filter { it.patch == null }

    fun state(patch: GameEntry, games: List<GameEntry>): State {
        if (patch.original.isEmpty()) return if (patch.patch == PatchKind.IPS) State.PickOriginal else State.Missing
        // several copies of the original (merged or not): the in-folder one first, then the most recently played
        val original = plain(games).filter { it.id == patch.original }
            .sortedWith(compareBy<GameEntry> { it.outside }.thenByDescending { it.lastPlayed }).firstOrNull()
        return original?.let { State.Ready(it) } ?: State.Missing
    }

    /** IPS: the plain games named like the patch (case ignored; a zipped game goes by the zip's name). */
    fun ipsCandidates(patch: GameEntry, games: List<GameEntry>): List<GameEntry> =
        plain(games).filter { it.name.equals(patch.name, ignoreCase = true) }

    /** A UPS / BPS patch's original is not among the known ids, and some plain game's id is not read yet. */
    fun needsIds(games: List<GameEntry>): Boolean {
        val plain = plain(games)
        return games.any { it.patch != null && it.patch != PatchKind.IPS && it.original.isNotEmpty() && plain.none { p -> p.id == it.original } } &&
            plain.any { it.id.isEmpty() }
    }

    /** The pick list: every plain game, any console, A-Z. */
    fun choices(games: List<GameEntry>): List<GameEntry> = plain(games).sortedWith(compareBy(String.CASE_INSENSITIVE_ORDER) { it.name })

    /**
     * The scan's pass after the merge: patch cartridges whose original is not known yet get it (UPS / BPS from
     * [sourceOf], IPS from the one game named like it, whose id is read with [readId] if needed); then, if [needsIds],
     * every plain game without an id is read once; then a UPS / BPS still unmatched is compared with the NES games'
     * headerless ids ([bareIdOf]). Games that can't be read (null) stay as they were.
     */
    fun fill(games: List<GameEntry>, readId: (GameEntry) -> String?, sourceOf: (GameEntry) -> String?,
             bareIdOf: (GameEntry) -> String? = { null }): List<GameEntry> {
        val out = games.toMutableList()
        for ((i, g) in out.withIndex()) {
            if (g.patch == null || g.original.isNotEmpty()) continue
            if (g.patch != PatchKind.IPS) {
                sourceOf(g)?.let { out[i] = g.copy(original = it) }
                continue
            }
            val c = ipsCandidates(g, out).singleOrNull() ?: continue
            val id = if (c.id.isNotEmpty()) c.id else readId(c) ?: continue
            out[out.indexOf(c)] = c.copy(id = id)
            out[i] = g.copy(original = id)
        }
        if (needsIds(out)) out.replaceAll { g -> if (g.patch == null && g.id.isEmpty()) readId(g)?.let { g.copy(id = it) } ?: g else g }
        // 19b: a UPS / BPS made for a headerless NES ROM names that game's CRC without its header; it keeps the game's
        // whole-file id. shortcut: while such a patch stays unmatched, each refresh reads the NES games again (they are
        // small); store their headerless ids if that ever shows.
        val bare = HashMap<GameEntry, String?>()
        for ((i, g) in out.withIndex()) {
            if (g.patch == null || g.patch == PatchKind.IPS || g.original.isEmpty() || plain(out).any { it.id == g.original }) continue
            val game = plain(out).firstOrNull { it.console == Console.NES && bare.getOrPut(it) { bareIdOf(it) } == g.original } ?: continue
            val id = game.id.ifEmpty { readId(game) ?: continue }
            out[out.indexOf(game)] = game.copy(id = id)
            out[i] = g.copy(original = id)
        }
        return out
    }
}
