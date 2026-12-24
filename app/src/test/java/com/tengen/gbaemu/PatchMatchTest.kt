package com.tengen.gbaemu

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class PatchMatchTest {
    private fun game(name: String, id: String = "", lastPlayed: Long = 0, outside: Boolean = false, zip: Boolean = false) =
        GameEntry("docs/$name${if (zip) ".zip" else ".gba"}", "content://tree/$name", name, id, lastPlayed, outside)

    private fun patch(name: String, kind: PatchKind, original: String = "", id: String = "") =
        GameEntry("docs/$name${kind.ending}", "content://tree/$name${kind.ending}", name, id, patch = kind, original = original)

    @Test
    fun upsFindsItsOriginalById() {
        val a = game("a", "0badf00d")
        val hack = patch("hack", PatchKind.UPS, "0badf00d")
        assertEquals(PatchMatch.State.Ready(a), PatchMatch.state(hack, listOf(game("b", "11111111"), a, hack)))
        // two copies with the same id: the in-folder one, even if the outside one was played later
        val outsideCopy = game("a copy", "0badf00d", lastPlayed = 9, outside = true)
        val folderCopy = game("a", "0badf00d", lastPlayed = 2)
        assertEquals(PatchMatch.State.Ready(folderCopy), PatchMatch.state(hack, listOf(outsideCopy, folderCopy)))
        // among in-folder copies, the latest played
        val later = game("a again", "0badf00d", lastPlayed = 5)
        assertEquals(PatchMatch.State.Ready(later), PatchMatch.state(hack, listOf(outsideCopy, folderCopy, later)))
    }

    @Test
    fun ipsMatchesByNameOnlyWhenOneGameFits() {
        val hack = patch("Quest", PatchKind.IPS)
        assertEquals(emptyList<GameEntry>(), PatchMatch.ipsCandidates(hack, listOf(game("Other"), hack)))
        val one = game("quest", zip = true) // a zipped game's name (the zip's) counts, case ignored
        assertEquals(listOf(one), PatchMatch.ipsCandidates(hack, listOf(game("Other"), one, hack)))
        val two = listOf(one, game("QUEST"))
        assertEquals(two, PatchMatch.ipsCandidates(hack, two + hack))
        // none or two: the player picks; one: fill matches it
        assertEquals(PatchMatch.State.PickOriginal, PatchMatch.state(hack, two + hack))
        val filled = PatchMatch.fill(two + hack, { "deadbeef" }, { null })
        assertEquals("", filled.last().original)
    }

    @Test
    fun anAnsweredIpsIsRemembered() {
        val a = game("Unrelated", "0badf00d")
        val hack = patch("Quest", PatchKind.IPS, "0badf00d")
        assertEquals(PatchMatch.State.Ready(a), PatchMatch.state(hack, listOf(a, hack)))
    }

    @Test
    fun aMissingOriginalIsShownAsMissing() {
        val games = listOf(game("a", "11111111"))
        assertEquals(PatchMatch.State.Missing, PatchMatch.state(patch("h", PatchKind.IPS, "0badf00d"), games))
        assertEquals(PatchMatch.State.Missing, PatchMatch.state(patch("h", PatchKind.UPS, "0badf00d"), games))
        assertEquals(PatchMatch.State.Missing, PatchMatch.state(patch("h", PatchKind.BPS), games)) // footer not read
    }

    @Test
    fun upsFindsItsOriginalAmongGamesNeverOpened() {
        val games = listOf(game("a"), game("b"), game("c", "33333333"), patch("hack", PatchKind.UPS, "0badf00d"))
        val read = mutableListOf<String>()
        val ids = mapOf("a" to "11111111", "b" to "0badf00d")
        val filled = PatchMatch.fill(games, { read += it.name; ids[it.name] }, { null })
        assertEquals(listOf("a", "b"), read) // each game never opened read once; known ids not read again
        assertEquals(listOf("11111111", "0badf00d", "33333333"), filled.take(3).map { it.id })
        assertEquals(PatchMatch.State.Ready(filled[1]), PatchMatch.state(filled[3], filled))
        // a game that can't be read stays as it was
        assertEquals(game("a"), PatchMatch.fill(games, { null }, { null })[0])
    }

    @Test
    fun fillReadsNothingWhenAllIsKnown() {
        val games = listOf(game("a"), game("b", "0badf00d"), patch("hack", PatchKind.BPS, "0badf00d"),
            patch("Quest", PatchKind.IPS, "11111111"))
        val filled = PatchMatch.fill(games, { error("read ${it.name}") }, { error("source of ${it.name}") })
        assertEquals(games, filled)
    }

    @Test
    fun fillMatchesAnIpsByName() {
        val games = listOf(game("Quest"), game("Other"), patch("quest", PatchKind.IPS), patch("hack", PatchKind.UPS))
        val read = mutableListOf<String>()
        val filled = PatchMatch.fill(games, { read += it.name; "0badf00d" }, { if (it.name == "hack") "22222222" else null })
        assertEquals("0badf00d", filled[2].original)
        assertEquals("0badf00d", filled[0].id) // the original's id read for the match is kept
        assertEquals("22222222", filled[3].original) // a UPS's original from its footer
        // the UPS matches nothing and "Other" has no id, so ids are read: each game once
        assertEquals(listOf("Quest", "Other"), read)
        assertEquals(PatchMatch.State.Ready(filled[0]), PatchMatch.state(filled[2], filled))
    }

    @Test
    fun idsAreNeededOnlyForAnUnmatchedUpsOrBps() {
        val unknown = game("a")
        val known = game("b", "0badf00d")
        assertFalse(PatchMatch.needsIds(listOf(unknown, known))) // no patch
        assertFalse(PatchMatch.needsIds(listOf(unknown, known, patch("h", PatchKind.UPS, "0badf00d")))) // matched
        assertTrue(PatchMatch.needsIds(listOf(unknown, known, patch("h", PatchKind.UPS, "12345678"))))
        assertTrue(PatchMatch.needsIds(listOf(unknown, patch("h", PatchKind.BPS, "12345678"))))
        assertFalse(PatchMatch.needsIds(listOf(known, patch("h", PatchKind.BPS, "12345678")))) // every id known
        assertFalse(PatchMatch.needsIds(listOf(unknown, patch("h", PatchKind.UPS)))) // footer not read
        assertFalse(PatchMatch.needsIds(listOf(unknown, patch("h", PatchKind.IPS, "12345678")))) // IPS: by name or picked
    }

    @Test
    fun patchesAreNeverOriginals() {
        val other = patch("other", PatchKind.BPS, id = "0badf00d")
        val hack = patch("hack", PatchKind.UPS, "0badf00d")
        assertEquals(PatchMatch.State.Missing, PatchMatch.state(hack, listOf(other, hack)))
        val ipsNamedLikeAPatch = patch("other", PatchKind.IPS)
        assertEquals(emptyList<GameEntry>(), PatchMatch.ipsCandidates(ipsNamedLikeAPatch, listOf(other, ipsNamedLikeAPatch)))
        val b = game("b")
        val a = game("A")
        assertEquals(listOf(a, b), PatchMatch.choices(listOf(b, other, a, hack)))
    }

    // 19b: a UPS / BPS made for a headerless NES ROM names the CRC of the game without its 16-byte header.
    private fun nesGame(name: String, id: String = "") =
        GameEntry("docs/$name.nes", "content://tree/$name.nes", name, id, console = Console.NES)

    @Test
    fun aHeaderlessUpsFindsItsNesOriginal() {
        val games = listOf(game("a", "11111111"), nesGame("n"), patch("hack", PatchKind.UPS))
        val filled = PatchMatch.fill(games, { if (it.name == "n") "aaaaaaaa" else null }, { "bbbbbbbb" },
            bareIdOf = { if (it.name == "n") "bbbbbbbb" else null })
        assertEquals("aaaaaaaa", filled[2].original) // the game's whole-file id
        assertEquals(PatchMatch.State.Ready(filled[1]), PatchMatch.state(filled[2], filled))
    }

    @Test
    fun bareIdsAreReadOnlyForNesGamesAndOnlyWhenUnmatched() {
        val asked = mutableListOf<String>()
        val games = listOf(game("a", "11111111"), GameEntry("docs/g.gb", "content://tree/g.gb", "g", "22222222", console = Console.GB),
            nesGame("n", "33333333"), patch("hack", PatchKind.BPS, "cccccccc"))
        PatchMatch.fill(games, { null }, { null }, bareIdOf = { asked += it.name; null })
        assertEquals(listOf("n"), asked) // only the NES game
        asked.clear()
        val matched = listOf(nesGame("n", "33333333"), patch("hack", PatchKind.UPS, "33333333"))
        assertEquals(matched, PatchMatch.fill(matched, { error("read") }, { error("source") }, bareIdOf = { asked += it.name; null }))
        assertEquals(emptyList<String>(), asked) // every patch matches: nothing read
    }

    // 21d: a UPS / BPS for an SNES game names the file without its copier header, or one behind 512 zeros.
    private fun snesGame(name: String, id: String = "") =
        GameEntry("docs/$name.sfc", "content://tree/$name.sfc", name, id, console = Console.SNES)

    @Test
    fun aHeaderlessUpsFindsItsHeaderedSnesOriginal() {
        val games = listOf(nesGame("n", "11111111"), snesGame("s"), patch("hack", PatchKind.UPS))
        val filled = PatchMatch.fill(games, { if (it.name == "s") "aaaaaaaa" else null }, { "bbbbbbbb" },
            bareIdOf = { if (it.name == "s") "bbbbbbbb" else null })
        assertEquals("aaaaaaaa", filled[2].original) // the game's whole-file id
        assertEquals(PatchMatch.State.Ready(filled[1]), PatchMatch.state(filled[2], filled))
    }

    @Test
    fun aHeaderedBpsFindsItsHeaderlessSnesOriginal() {
        val games = listOf(snesGame("s", "aaaaaaaa"), patch("hack", PatchKind.BPS, "cccccccc"))
        val filled = PatchMatch.fill(games, { null }, { null }, zeroHeaderIdOf = { if (it.name == "s") "cccccccc" else null })
        assertEquals("aaaaaaaa", filled[1].original)
        assertEquals(PatchMatch.State.Ready(filled[0]), PatchMatch.state(filled[1], filled))
    }

    @Test
    fun theExtraIdsAreReadOnlyForSnesAndNesGamesAndOnlyWhenUnmatched() {
        val bare = mutableListOf<String>()
        val zero = mutableListOf<String>()
        fun fill(games: List<GameEntry>) = PatchMatch.fill(games, { null }, { null }, bareIdOf = { bare += it.name; if (it.name == "headered") "dddddddd" else null },
            zeroHeaderIdOf = { zero += it.name; null })
        val games = listOf(game("a", "11111111"), nesGame("n", "22222222"), snesGame("s", "33333333"), snesGame("headered", "44444444"))
        fill(games + patch("hack", PatchKind.BPS, "cccccccc") + patch("hack 2", PatchKind.UPS, "eeeeeeee"))
        assertEquals(listOf("n", "s", "headered"), bare) // each once, for both patches
        assertEquals(listOf("s"), zero) // only the SNES game without a header
        bare.clear()
        zero.clear()
        fill(games + patch("hack", PatchKind.BPS, "33333333")) // matched: nothing read
        assertEquals(emptyList<String>(), bare + zero)
    }

    // 20b: Sega files have no header to leave out, so their patches name the whole file's CRC.
    @Test
    fun aUpsForAGameGearGameFindsItsOriginal() {
        fun sega(name: String, console: Console, id: String = "") =
            GameEntry("docs/$name", "content://tree/$name", name.substringBeforeLast('.'), id, console = console)
        val games = listOf(sega("m.sms", Console.SMS), sega("g.gg", Console.GG), sega("s.sg", Console.SG, "33333333"))
        val ids = mapOf("m" to "11111111", "g" to "0badf00d")
        fun fill(source: String) = PatchMatch.fill(games + patch("hack", PatchKind.UPS), { ids[it.name] }, { source },
            bareIdOf = { error("bare id of ${it.name}") })
        val filled = fill("0badf00d")
        assertEquals("0badf00d", filled[3].original)
        assertEquals(PatchMatch.State.Ready(filled[1]), PatchMatch.state(filled[3], filled))
        val unmatched = fill("cccccccc") // no such game: still no headerless ids asked for
        assertEquals(PatchMatch.State.Missing, PatchMatch.state(unmatched[3], unmatched))
    }

    /** 21d: a patch waited for its game under the id its footer names; the game came with another kind of header. */
    @Test
    fun aPatchThatWaitedForItsGameKeepsWhatTheScanFound() {
        val waiting = patch("hack", PatchKind.UPS, "cccccccc")
        val found = waiting.copy(original = "33333333")
        assertEquals(found, PatchMatch.keep(waiting, waiting, found))
        val read = waiting.copy(lastPlayed = 5) // played while the scan ran
        assertEquals(found.copy(lastPlayed = 5), PatchMatch.keep(read, waiting, found))
        val picked = waiting.copy(original = "44444444") // the player picked its game while the scan ran
        assertEquals(picked, PatchMatch.keep(picked, waiting, found))
        val game = snesGame("s", "")
        assertEquals("33333333", PatchMatch.keep(game, game, game.copy(id = "33333333")).id)
        assertEquals("55555555", PatchMatch.keep(game.copy(id = "55555555"), game, game.copy(id = "33333333")).id)
    }

    /** 21d: the player picks the original: a UPS / BPS patch's own word counts, not the id of the file it was once matched with
     *  (that one had another copier header and is gone). */
    @Test
    fun aPickedOriginalIsCheckedAgainstThePatchItself() {
        val matched = patch("hack", PatchKind.UPS, "33333333")
        assertEquals("cccccccc", PatchMatch.wanted(matched) { "cccccccc" })
        assertEquals("33333333", PatchMatch.wanted(matched) { null }) // the patch can't be read just now
        assertEquals("", PatchMatch.wanted(patch("hack", PatchKind.IPS, "33333333")) { error("an IPS patch names no game") })
    }
}
