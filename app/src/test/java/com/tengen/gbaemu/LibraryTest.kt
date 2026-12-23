package com.tengen.gbaemu

import java.io.File
import java.nio.file.Files
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class LibraryTest {
    @Test
    fun aGameListFromBeforeGameBoyGamesStillReads() {
        // exactly what 1.0.0 wrote: no "console" field
        val old = """{
  "folder": "content://tree/games",
  "games": [
    {"key": "docs/a.gba", "uri": "content://tree/a.gba", "name": "a", "id": "0badf00d", "lastPlayed": 5, "outside": false, "size": 99}
  ]
}
"""
        val (folder, games) = Library.fromJson(old)
        assertEquals("content://tree/games", folder)
        assertEquals(listOf(GameEntry("docs/a.gba", "content://tree/a.gba", "a", "0badf00d", 5, false, 99, null)), games)
        assertEquals(old, Library.toJson(folder, games)) // and is written back unchanged
    }

    @Test
    fun theConsoleIsKeptAndWhatOpeningFoundBeatsTheFilesName() {
        val games = listOf(GameEntry("k1", "u1", "shock", console = Console.GB), GameEntry("k2", "u2", "city", console = Console.GBC),
            GameEntry("k3", "u3", "quest", console = Console.GBA), GameEntry("k4", "u4", "zip"))
        assertEquals(games, Library.fromJson(Library.toJson(null, games)).second)
        val lib = Library(Files.createTempDirectory("lib").toFile())
        lib.merge(listOf(FoundGame("docs/x.gb", "content://tree/x.gb", "x", 10, Console.GB),
            FoundGame("docs/y.zip", "content://tree/y.zip", "y", 20, Console.GBC), FoundGame("docs/z.gba", "content://tree/z.gba", "z", 30, null)))
        assertEquals(listOf(Console.GB, Console.GBC, null), lib.games.map { it.console })
        lib.played(lib.games[0].copy(id = "11111111", lastPlayed = 3, console = Console.GBC)) // a colour game named .gb
        lib.merge(listOf(FoundGame("docs/x.gb", "content://tree/x.gb", "x", 10, Console.GB)))
        assertEquals(Console.GBC, lib.games.single().console)
    }

    @Test
    fun whyAGameDidNotOpen() {
        assertEquals("This cartridge type isn't supported yet.", loadErrorText(NativeBridge.ERR_UNSUPPORTED))
        assertEquals(NOT_A_GAME, loadErrorText(1))
        assertEquals(NOT_A_GAME, loadErrorText(3))
    }

    private fun found(name: String) = FoundGame("docs/$name", "content://tree/$name", Library.nameOf(name))

    @Test
    fun namesComeFromTheFileName() {
        assertEquals("My Hack v5.7 EN+QoL", Library.nameOf("My Hack v5.7 EN+QoL.gba"))
        assertEquals("Space Hunt", Library.nameOf("Space Hunt.ZIP"))
        assertEquals("silver moon", Library.nameOf("silver moon.GbA"))
        assertEquals("notes.txt", Library.nameOf("notes.txt"))
        assertTrue(Library.isGameFile("a.GBA") && Library.isGameFile("b.zip"))
        assertFalse(Library.isGameFile("c.sav") || Library.isGameFile("gba"))
        assertTrue(Library.isGameFile("a.gb") && Library.isGameFile("b.GBC"))
        assertFalse(Library.isGameFile(".gb") || Library.isGameFile("x.gbx"))
        assertEquals("Shock", Library.nameOf("Shock.gb"))
        assertEquals("City v1.3", Library.nameOf("City v1.3.GBC"))
    }

    @Test
    fun nesFilesAreListedAndNamed() {
        assertTrue(Library.isGameFile("x.NES") && Library.isGameFile("y.nes"))
        assertFalse(Library.isGameFile(".nes"))
        assertEquals("Some Game", Library.nameOf("Some Game.nes"))
        assertEquals("Demo (Europe)", Library.nameOf("Demo (Europe).NES"))
    }

    @Test
    fun segaFilesAreListedAndNamed() {
        assertTrue(Library.isGameFile("x.SMS") && Library.isGameFile("y.gg") && Library.isGameFile("z.Sg"))
        assertFalse(Library.isGameFile(".sms") || Library.isGameFile("x.smsx") || Library.isGameFile("x.g"))
        assertEquals("Demo (Europe)", Library.nameOf("Demo (Europe).sms"))
        assertEquals("Gear Plus", Library.nameOf("Gear Plus.GG"))
        assertEquals("Peril", Library.nameOf("Peril.sg"))
    }

    /**
     * 20b: "Open one game" in 1.5.0 took any file, tried a Sega one as a GBA game and kept it as one, so the name must
     * beat that, also when the folder scan finds the same file. A GBA game from the folder stays as it was.
     */
    @Test
    fun aSegaGameTriedIn150IsASegaGameNow() {
        val old = """
            {
              "folder": "content://tree/games",
              "games": [
                {"key": "docs/Sky Quest.sms", "uri": "content://one/1", "name": "Sky Quest.sms", "id": "aaaa0001", "lastPlayed": 5, "outside": true, "size": 32768, "console": "gba"},
                {"key": "other/Moon Run.GG", "uri": "content://one/2", "name": "Moon Run.GG", "id": "aaaa0002", "lastPlayed": 6, "outside": true, "size": 32768, "console": "gba"},
                {"key": "docs/Sun.gba", "uri": "content://one/3", "name": "Sun", "id": "aaaa0003", "lastPlayed": 7, "outside": false, "size": 9, "console": "gba"}
              ]
            }
        """.trimIndent()
        val dir = Files.createTempDirectory("library").toFile()
        File(dir, "library.json").writeText(old)
        val lib = Library(dir).apply { assertTrue(load()) }
        assertEquals(listOf("Sky Quest" to Console.SMS, "Moon Run" to Console.GG, "Sun" to Console.GBA), lib.games.map { it.name to it.console })
        lib.merge(listOf(FoundGame("docs/Sky Quest.sms", "content://tree/Sky Quest.sms", "Sky Quest", 32768, Console.SMS),
            FoundGame("docs/Sun.gba", "content://tree/Sun.gba", "Sun", 9, Console.GBA)))
        val sky = lib.games.single { it.name == "Sky Quest" }
        assertEquals(Console.SMS, sky.console)
        assertEquals("aaaa0001", sky.id)
        assertEquals(false, sky.outside)
    }

    @Test
    fun snesFilesAreListedAndNamed() {
        assertTrue(Library.isGameFile("x.SFC") && Library.isGameFile("y.smc"))
        assertFalse(Library.isGameFile(".sfc") || Library.isGameFile("x.sf"))
        assertEquals("Super Demo (Europe)", Library.nameOf("Super Demo (Europe).sfc"))
        assertEquals("Super Headered", Library.nameOf("Super Headered.SMC"))
    }

    /** 21d, review focus 1: the same trap for 1.6.x and an SNES file. */
    @Test
    fun anSnesFileOnceOpenedAsGbaBecomesSnes() {
        val old = """
            {
              "folder": null,
              "games": [
                {"key": "docs/quest.sfc", "uri": "content://one/1", "name": "quest.sfc", "id": "aaaa0001", "lastPlayed": 5, "outside": true, "size": 65536, "console": "gba"},
                {"key": "docs/Moon.SMC", "uri": "content://one/2", "name": "Moon.SMC", "id": "aaaa0002", "lastPlayed": 6, "outside": true, "size": 66048, "console": "gba"}
              ]
            }
        """.trimIndent()
        val dir = Files.createTempDirectory("library").toFile()
        File(dir, "library.json").writeText(old)
        val lib = Library(dir).apply { assertTrue(load()) }
        assertEquals(listOf("quest" to Console.SNES, "Moon" to Console.SNES), lib.games.map { it.name to it.console })
        assertEquals("aaaa0001", lib.games[0].id)
        assertTrue(lib.save()) // … and it is kept as one
        assertEquals(Console.SNES, Library(dir).apply { assertTrue(load()) }.games[0].console)
    }

    @Test
    fun patchFilesAreListedAndNamed() {
        assertTrue(Library.isGameFile("x.UPS") && Library.isGameFile("y.ips") && Library.isGameFile("z.Bps"))
        assertFalse(Library.isGameFile(".ips"))
        assertEquals("Some Hack", Library.nameOf("Some Hack.bps"))
        assertEquals("Some Hack v2", Library.nameOf("Some Hack v2.IPS"))
    }

    @Test
    fun aListFrom130ReadsAndWritesUnchanged() {
        // exactly what 1.3.0 wrote: "console" on some games, no "patch" or "original"
        val old = """{
  "folder": "content://tree/games",
  "games": [
    {"key": "docs/a.gba", "uri": "content://tree/a.gba", "name": "a", "id": "0badf00d", "lastPlayed": 5, "outside": false, "size": 99, "console": "gba"},
    {"key": "docs/b.zip", "uri": "content://tree/b.zip", "name": "b", "id": "", "lastPlayed": 0, "outside": false, "size": 7},
    {"key": "other/c", "uri": "content://single/c", "name": "c", "id": "12345678", "lastPlayed": 9, "outside": true, "size": 0, "console": "gbc"}
  ]
}
"""
        val (folder, games) = Library.fromJson(old)
        assertTrue(games.all { it.patch == null && it.original.isEmpty() })
        assertEquals(old, Library.toJson(folder, games))
    }

    @Test
    fun aPatchCartridgeRoundTrips() {
        val games = listOf(
            GameEntry("docs/h.ips", "content://tree/h.ips", "h", "aaaaaaaa", 3, size = 50, patch = PatchKind.IPS, original = "0badf00d"),
            GameEntry("docs/u.zip", "content://tree/u.zip", "u", size = 60, patch = PatchKind.UPS, original = "12345678"),
            GameEntry("docs/b.bps", "content://tree/b.bps", "b", patch = PatchKind.BPS), // original not known yet
            GameEntry("docs/g.gb", "content://tree/g.gb", "g", console = Console.GB),
        )
        val json = Library.toJson("content://tree/games", games)
        assertTrue(json.contains("\"size\": 50, \"patch\": \"ips\", \"original\": \"0badf00d\"}"))
        assertTrue(json.contains("\"size\": 0, \"patch\": \"bps\"}"))
        assertEquals(games, Library.fromJson(json).second)
        assertEquals(json, Library.toJson("content://tree/games", Library.fromJson(json).second))
    }

    /** 21d: a list that 1.6.x wrote has no "made", and is written back as it was. */
    @Test
    fun aGameListFrom16xReadsAndWritesUnchanged() {
        val old = """
            {
              "folder": "content://tree/games",
              "games": [
                {"key": "docs/s.sms", "uri": "content://tree/s.sms", "name": "s", "id": "aaaaaaaa", "lastPlayed": 3, "outside": false, "size": 50, "console": "sms"},
                {"key": "docs/h.ips", "uri": "content://tree/h.ips", "name": "h", "id": "", "lastPlayed": 0, "outside": false, "size": 60, "patch": "ips", "original": "0badf00d"}
              ]
            }
        """.trimIndent() + "\n"
        val (folder, games) = Library.fromJson(old)
        assertTrue(games.all { it.made == Patch.MADE_AUTO })
        assertEquals(old, Library.toJson(folder, games))
    }

    @Test
    fun madeIsKeptWithThePatchsEntry() {
        val hack = GameEntry("docs/h.ips", "content://tree/h.ips", "h", size = 50, patch = PatchKind.IPS, original = "0badf00d", made = Patch.MADE_HEADERED)
        val json = Library.toJson(null, listOf(hack))
        assertTrue(json.contains("\"original\": \"0badf00d\", \"made\": 2}"))
        assertEquals(listOf(hack), Library.fromJson(json).second)
        assertEquals(Patch.MADE_AUTO, Library.fromJson(json.replace("\"made\": 2", "\"made\": 7")).second[0].made)
        val lib = Library(Files.createTempDirectory("lib").toFile())
        lib.played(hack)
        lib.merge(listOf(FoundGame(hack.key, hack.uri, "h", 50, patch = PatchKind.IPS))) // a scan of the folder keeps it
        assertEquals(hack, lib.games.single())
    }

    @Test
    fun mergeKeepsAPatchsOriginal() {
        val lib = Library(Files.createTempDirectory("lib").toFile())
        val hack = FoundGame("docs/hack.ups", "content://tree/hack.ups", "hack", 40, patch = PatchKind.UPS)
        lib.merge(listOf(hack, found("a.gba")))
        assertEquals(PatchKind.UPS, lib.games[0].patch)
        assertEquals(null, lib.games[0].console)
        assertEquals(null, lib.games[1].patch)
        lib.played(lib.games[0].copy(original = "0badf00d"))
        lib.merge(listOf(hack, found("a.gba")))
        assertEquals(GameEntry("docs/hack.ups", "content://tree/hack.ups", "hack", size = 40, patch = PatchKind.UPS, original = "0badf00d"),
            lib.games[0])
    }

    @Test
    fun aRemovedPatchFileLeavesTheList() {
        val lib = Library(Files.createTempDirectory("lib").toFile())
        val hack = FoundGame("docs/hack.ips", "content://tree/hack.ips", "hack", 40, patch = PatchKind.IPS)
        lib.merge(listOf(hack, found("a.gba")))
        lib.played(lib.games[0].copy(id = "aaaaaaaa", lastPlayed = 5, original = "0badf00d"))
        lib.merge(listOf(found("a.gba")))
        assertEquals(listOf("a"), lib.rows().map { it.name })
    }

    @Test
    fun playedGamesComeFirstNewestFirstThenTheRestAToZ() {
        val lib = Library(Files.createTempDirectory("lib").toFile())
        lib.merge(listOf(found("zeta.gba"), found("Arcade War.gba"), found("meteor.zip"), found("b.gba")))
        lib.played(lib.games.first { it.name == "meteor" }.copy(id = "11111111", lastPlayed = 100))
        lib.played(lib.games.first { it.name == "b" }.copy(id = "22222222", lastPlayed = 200))
        assertEquals(listOf("b", "meteor", "Arcade War", "zeta"), lib.rows().map { it.name })
    }

    @Test
    fun theFolderDecidesExceptForGamesFromOutsideIt() {
        val lib = Library(Files.createTempDirectory("lib").toFile())
        lib.merge(listOf(found("a.gba"), found("b.gba")))
        lib.played(lib.games.first { it.name == "a" }.copy(id = "aaaaaaaa", lastPlayed = 5))
        lib.played(GameEntry("other/w.gba", "content://single/w.gba", "w", "wwwwwwww", 7, outside = true))
        lib.merge(listOf(found("a.gba"), found("c.gba"))) // b deleted, c added
        assertEquals(listOf("w", "a", "c"), lib.rows().map { it.name })
        val a = lib.rows().first { it.name == "a" }
        assertEquals("aaaaaaaa", a.id) // what the app learnt is kept
        assertEquals(5L, a.lastPlayed)
        assertTrue(lib.rows().first { it.name == "w" }.outside)
        // an outside game later found in the folder becomes one of the folder's
        lib.merge(listOf(found("a.gba"), found("c.gba"), FoundGame("other/w.gba", "content://tree/w.gba", "w")))
        val w = lib.rows().first { it.name == "w" }
        assertFalse(w.outside)
        assertEquals("content://tree/w.gba", w.uri)
        assertEquals("wwwwwwww", w.id)
        lib.remove("docs/c.gba")
        assertEquals(listOf("w", "a"), lib.rows().map { it.name })
    }

    @Test
    fun anOutsideGameFoundInTheFolderByNameAndSizeBecomesTheFoldersOne() {
        // the same file reached through "Downloads" (another provider, another key) and through the games folder
        val lib = Library(Files.createTempDirectory("lib").toFile())
        lib.played(GameEntry("downloads/msf:51", "content://downloads/51", "MyHack", "e86b3224", 9, outside = true, size = 33554432))
        lib.played(GameEntry("downloads/msf:52", "content://downloads/52", "m7_demo", "aaaaaaaa", 8, outside = true, size = 100))
        lib.merge(listOf(FoundGame("tree/GBA/MyHack.gba", "content://tree/MyHack.gba", "MyHack", 33554432),
            FoundGame("tree/GBA/m7_demo.gba", "content://tree/m7_demo.gba", "m7_demo", 999))) // another size: another game
        val rows = lib.rows()
        assertEquals(listOf("MyHack", "m7_demo", "m7_demo"), rows.map { it.name })
        assertEquals(GameEntry("tree/GBA/MyHack.gba", "content://tree/MyHack.gba", "MyHack", "e86b3224", 9, outside = false, size = 33554432), rows[0])
        assertTrue(rows[1].outside)
        assertFalse(rows[2].outside)
        assertEquals(0L, rows[2].lastPlayed)
    }

    @Test
    fun aTwinFoundAfterTheFolderCopyWasListedJoinsIt() {
        // the folder copy was already listed (never played) when the outside game's size became known
        val lib = Library(Files.createTempDirectory("lib").toFile())
        val copy = FoundGame("tree/GBA/MyHack.gba", "content://tree/MyHack.gba", "MyHack", 33554432)
        lib.merge(listOf(copy))
        lib.played(GameEntry("downloads/msf:51", "content://downloads/51", "MyHack", "e86b3224", 9, outside = true, size = 33554432))
        lib.merge(listOf(copy))
        assertEquals(listOf(GameEntry("tree/GBA/MyHack.gba", "content://tree/MyHack.gba", "MyHack", "e86b3224", 9, outside = false,
            size = 33554432)), lib.rows())
    }

    @Test
    fun theListIsSavedAndReadBack() {
        val dir = Files.createTempDirectory("lib").toFile()
        val lib = Library(dir)
        assertTrue(lib.load()) // no file yet: an empty list
        assertNull(lib.folder)
        lib.folder = "content://com.android.externalstorage.documents/tree/primary%3ADownload"
        lib.merge(listOf(found("Café \"Green\".gba"), found("x.zip")))
        lib.played(GameEntry("k\\2", "content://single/y", "y \n z", "0123abcd", 1790619545123, outside = true))
        assertTrue(lib.save())
        val back = Library(dir)
        assertTrue(back.load())
        assertEquals(lib.folder, back.folder)
        assertEquals(lib.rows(), back.rows())
        dir.deleteRecursively()
    }

    @Test
    fun aDamagedFileIsKeptAsBadAndTheListStartsEmpty() {
        val dir = Files.createTempDirectory("lib").toFile()
        File(dir, "library.json").writeText("{\"folder\": \"x\", \"games\": [{\"key\": ")
        val lib = Library(dir)
        assertFalse(lib.load())
        assertTrue(File(dir, "library.json.bad").isFile)
        assertFalse(File(dir, "library.json").exists())
        assertNull(lib.folder)
        assertEquals(emptyList<GameEntry>(), lib.rows())
        dir.deleteRecursively()
    }

    @Test
    fun theContinueCardIsTheMostRecentlyPlayedGame() {
        val a = GameEntry("a", "u", "A", lastPlayed = 100)
        val b = GameEntry("b", "u", "B", lastPlayed = 300)
        val c = GameEntry("c", "u", "C")
        val (last, rest) = Library.continueAndRest(listOf(b, a, c))
        assertEquals(b, last)
        assertEquals(listOf(a, c), rest) // the rest in the list's order, without it
    }

    @Test
    fun noContinueCardWhenNothingWasPlayed() {
        val rows = listOf(GameEntry("a", "u", "A"), GameEntry("b", "u", "B"))
        val (last, rest) = Library.continueAndRest(rows)
        assertNull(last)
        assertEquals(rows, rest)
    }
}
