package com.tengen.gbaemu

import java.io.File
import java.nio.file.Files
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class BoxArtHelperTest {
    private val sample = "Sample Quest - Green Version (USA, Europe)"
    private val dat = """
        clrmamepro (
        	name "Nintendo - Game Boy Advance"
        )

        game (
        	name "Sample Quest - Green Version (USA, Europe)"
        	serial "BPEE"
        	rom ( name "Sample Quest - Green Version (USA, Europe).gba" size 16777216 crc 1F1C08FB serial "BPEE" )
        )
    """.trimIndent()
    private val sampleBox = BoxArtHelper.BOX_URL + "Sample%20Quest%20-%20Green%20Version%20%28USA%2C%20Europe%29.png"
    private val hack = ByteArray(0x200).also { "BPEE".toByteArray().copyInto(it, 0xAC) } // a hack: the original's code
    private val homebrew = ByteArray(0x200) // no code

    /** Replies by URL (unlisted: missing), and every URL asked for. */
    private class FakeNet(val replies: MutableMap<String, Net.Result>) {
        val asked = mutableListOf<String>()
        fun fetch(url: String, max: Int): Net.Result {
            asked += url
            return replies[url] ?: Net.Missing
        }
    }

    private var clock = 1_000_000_000L
    private val read = mutableListOf<String>() // the keys of the games read
    private fun tmp() = File(Files.createTempDirectory("boxart").toFile(), "boxart")
    private fun helper(dir: File, net: FakeNet, art: BoxArt = BoxArt(dir), roms: Map<String, ByteArray> = emptyMap()) =
        BoxArtHelper(dir, art, net::fetch, { g -> read += g.key; roms[g.key] }, { it }, { clock })
    private fun game(key: String, id: String = "") = GameEntry(key, "content://$key", key, id)
    private fun withList() = FakeNet(mutableMapOf(BoxArtHelper.NAMES_URL to Net.Got(dat.toByteArray()),
        sampleBox to Net.Got(byteArrayOf(9, 9))))

    private fun gbDat(system: String, name: String, crc: String) = """
        clrmamepro (
        	name "Nintendo - $system"
        )

        game (
        	name "$name"
        	rom ( name "$name.gb" size 32768 crc $crc )
        )
    """.trimIndent()

    @Test
    fun gameBoyGamesAreLookedUpInTheirOwnListsAndOnlyWhenThereAreSome() {
        val gbBox = BoxArtHelper.boxUrl(Console.GB) + "Shock%20Hunt%20%28World%29.png"
        val gbcBox = BoxArtHelper.boxUrl(Console.GBC) + "Tiny%20City%20%28World%29.png"
        val net = withList().also {
            it.replies[BoxArtHelper.namesUrl(Console.GB)] = Net.Got(gbDat("Game Boy", "Shock Hunt (World)", "AAAA0001").toByteArray())
            it.replies[BoxArtHelper.namesUrl(Console.GBC)] = Net.Got(gbDat("Game Boy Color", "Tiny City (World)", "BBBB0002").toByteArray())
            it.replies[gbBox] = Net.Got(byteArrayOf(1))
            it.replies[gbcBox] = Net.Got(byteArrayOf(2))
        }
        assertEquals(BoxArtHelper.NAMES_URL, BoxArtHelper.namesUrl(Console.GBA)) // the GBA list is where it always was
        assertEquals(BoxArtHelper.BOX_URL, BoxArtHelper.boxUrl(Console.GBA))
        val dir = tmp()
        val art = BoxArt(dir)
        // Only GBA games: the Game Boy lists are never asked for.
        helper(dir, net, art).run(listOf(game("e", "1f1c08fb")), onId = { _, _ -> }, onPicture = {})
        assertTrue(net.asked.none { "Game%20Boy.dat" in it || "Game%20Boy%20Color.dat" in it })
        net.asked.clear()
        // A Game Boy game, a Color game, and a colour-enhanced game whose file says .gb but which is in the Color list.
        val games = listOf(game("s", "aaaa0001").copy(console = Console.GB), game("c", "bbbb0002").copy(console = Console.GBC),
            game("enhanced", "bbbb0002").copy(console = Console.GB), game("hack", "cccc0003").copy(console = Console.GB))
        helper(dir, net, art, roms = mapOf("hack" to ByteArray(0x8000))).run(games, onId = { _, _ -> }, onPicture = {})
        assertEquals(BoxArt.State.FOUND, art.entry("aaaa0001")!!.state)
        assertEquals("Tiny City (World)", art.entry("bbbb0002")!!.name)
        assertEquals(BoxArt.State.NONE, art.entry("cccc0003")!!.state) // no header code to fall back on for these consoles
        assertEquals(1, net.asked.count { it == BoxArtHelper.namesUrl(Console.GB) })
        assertEquals(1, net.asked.count { it == BoxArtHelper.namesUrl(Console.GBC) })
        assertTrue(gbBox in net.asked && gbcBox in net.asked)
        assertTrue(net.asked.none { it == BoxArtHelper.NAMES_URL }) // the GBA list is kept from before
        assertTrue(File(dir, "names-gb.tsv").isFile && File(dir, "names-gbc.tsv").isFile && File(dir, "names.tsv").isFile)
    }

    @Test
    fun theGameListIsDownloadedOnceAndKeptForAMonth() {
        val dir = tmp()
        val net = withList()
        assertEquals(sample, helper(dir, net).names()?.find("1f1c08fb", ""))
        fun downloads() = net.asked.count { it == BoxArtHelper.NAMES_URL }
        assertEquals(1, downloads())
        clock += BoxArtHelper.MONTH - 1
        helper(dir, net).names()
        assertEquals(1, downloads())
        clock += 2
        net.replies[BoxArtHelper.NAMES_URL] = Net.Failed
        val h = helper(dir, net)
        assertNotNull(h.names()) // the old one, as the new one failed
        assertEquals(2, downloads())
        assertEquals(1_000_000_000L, h.listTime)
        assertNull(helper(tmp(), FakeNet(mutableMapOf(BoxArtHelper.NAMES_URL to Net.Failed))).names()) // nothing kept
        assertEquals("Sample%20Quest%20-%20Green%20Version%20%28USA%2C%20Europe%29.png", BoxArtHelper.encode("$sample.png"))
    }

    @Test
    fun aKnownGameGetsItsBoxWithoutReadingTheGame() {
        val dir = tmp()
        val art = BoxArt(dir)
        var pictures = 0
        helper(dir, withList(), art).run(listOf(game("e", "1f1c08fb")), onId = { _, _ -> }, onPicture = { pictures++ })
        assertEquals(BoxArt.Entry(BoxArt.State.FOUND, sample, clock), art.entry("1f1c08fb"))
        assertEquals(listOf<Byte>(9, 9), art.picture("1f1c08fb")!!.readBytes().toList())
        assertEquals(1, pictures)
        assertEquals(emptyList<String>(), read)
    }

    @Test
    fun aHackIsFoundByItsCodeAndItsIdIsPassedOn() {
        val dir = tmp()
        val art = BoxArt(dir)
        val ids = mutableListOf<String>()
        helper(dir, withList(), art, mapOf("h" to hack)).run(listOf(game("h")), onId = { g, id -> ids += "${g.key}=$id" }, onPicture = {})
        val id = GameId.of(hack)
        assertEquals(listOf("h=$id"), ids)
        assertEquals(BoxArt.State.FOUND, art.entry(id)!!.state)
        assertEquals(sample, art.entry(id)!!.name)
    }

    @Test
    fun unknownGamesAndMissingBoxesAreRememberedAndAFailureStopsTheRun() {
        val dir = tmp()
        val art = BoxArt(dir)
        val net = withList()
        net.replies[sampleBox] = Net.Missing
        val games = listOf(game("b", GameId.of(homebrew)), game("e", "1f1c08fb"))
        helper(dir, net, art, mapOf("b" to homebrew)).run(games, { _, _ -> }, {})
        assertEquals(BoxArt.Entry(BoxArt.State.NONE, "", clock), art.entry(GameId.of(homebrew)))
        assertEquals(BoxArt.Entry(BoxArt.State.NONE, sample, clock), art.entry("1f1c08fb")) // known, but no box yet
        val asked = net.asked.size
        helper(dir, net, art, mapOf("b" to homebrew)).run(games, { _, _ -> }, {})
        assertEquals(asked, net.asked.size) // the same list: nothing looked up again

        val dir2 = tmp()
        val art2 = BoxArt(dir2)
        val net2 = withList()
        net2.replies[sampleBox] = Net.Failed
        read.clear()
        helper(dir2, net2, art2, mapOf("h" to hack)).run(listOf(game("e", "1f1c08fb"), game("h")), { _, _ -> }, {})
        assertNull(art2.entry("1f1c08fb")) // nothing written: tried again next time
        assertEquals(emptyList<String>(), read) // the run stopped before the hack
    }

    @Test
    fun aBoxMissingDuringAnOutageIsFoundTheNextDay() {
        val dir = tmp()
        val art = BoxArt(dir)
        val net = withList().also { it.replies[sampleBox] = Net.Missing } // the server is up but empty: a 404 for every box
        val games = listOf(game("e", "1f1c08fb"))
        helper(dir, net, art).run(games, { _, _ -> }, {})
        assertEquals(BoxArt.State.NONE, art.entry("1f1c08fb")!!.state)
        net.replies[sampleBox] = Net.Got(byteArrayOf(9, 9))
        clock += BoxArt.DAY
        helper(dir, net, art).run(games, { _, _ -> }, {})
        assertEquals(BoxArt.State.FOUND, art.entry("1f1c08fb")!!.state)
        assertEquals(1, net.asked.count { it == BoxArtHelper.NAMES_URL }) // with the same list
    }

    @Test
    fun stopEndsTheRunBeforeTheNextGame() {
        val dir = tmp()
        val art = BoxArt(dir)
        val h = helper(dir, withList(), art, mapOf("h" to hack))
        h.run(listOf(game("e", "1f1c08fb"), game("h")), onId = { _, _ -> }, onPicture = { h.stop() })
        assertTrue(art.picture("1f1c08fb") != null)
        assertFalse("h" in read)
    }

    /** GitHub's answer for a folder with these files. */
    private fun listing(vararg files: String) =
        files.joinToString(", ", """{"tree": [""", """], "truncated": false}""") { """{"path": "$it", "type": "blob"}""" }

    @Test
    fun cheatFilesAreListedOnceAndMatchedToTheGame() {
        val dir = tmp()
        val file = "$sample (Code Breaker).cht"
        val listing = listing(file, "Other (USA).cht")
        val net = FakeNet(mutableMapOf(BoxArtHelper.cheatListUrl(Console.GBA) to Net.Got(listing.toByteArray()),
            BoxArtHelper.CHEAT_URL + BoxArtHelper.encode(file) to Net.Got("cheat0_desc = \"x\"".toByteArray())))
        assertEquals(listOf("Code Breaker" to file), helper(dir, net).cheatFiles(sample))
        assertEquals(listOf("Code Breaker" to file), helper(dir, net).cheatFiles(sample))
        assertEquals(1, net.asked.count { it == BoxArtHelper.cheatListUrl(Console.GBA) }) // kept
        assertEquals("cheat0_desc = \"x\"", helper(dir, net).cheatFile(file))
        assertNull(helper(dir, net).cheatFile("Missing (USA).cht"))
        assertNull(helper(tmp(), FakeNet(mutableMapOf(BoxArtHelper.cheatListUrl(Console.GBA) to Net.Failed))).cheatFiles(sample))
    }

    @Test
    fun cheatFilesComeFromTheGamesOwnConsole() { // 17c
        assertEquals(BoxArtHelper.CHEAT_URL, BoxArtHelper.cheatUrl(Console.GBA))
        assertTrue(BoxArtHelper.cheatListUrl(Console.GB).endsWith(":cht/Nintendo%20-%20Game%20Boy"))
        assertTrue(BoxArtHelper.cheatUrl(Console.GBC).endsWith("/cht/Nintendo%20-%20Game%20Boy%20Color/"))
        val dir = tmp()
        val gb = "Shock Hunt (World) (Game Genie).cht"
        val gbc = "Tiny City (World) (GameShark).cht"
        val net = FakeNet(mutableMapOf(
            BoxArtHelper.cheatListUrl(Console.GB) to Net.Got(listing(gb).toByteArray()),
            BoxArtHelper.cheatListUrl(Console.GBC) to Net.Got(listing(gbc).toByteArray()),
            BoxArtHelper.cheatUrl(Console.GBC) + BoxArtHelper.encode(gbc) to Net.Got("cheat0_desc = \"y\"".toByteArray())))
        assertEquals(listOf("Game Genie" to gb), helper(dir, net).cheatFiles("Shock Hunt (World)", Console.GB))
        assertEquals(listOf("GameShark" to gbc), helper(dir, net).cheatFiles("Tiny City (World)", Console.GBC))
        assertEquals(emptyList<Pair<String, String>>(), helper(dir, net).cheatFiles("Tiny City (World)", Console.GB)) // each list is kept apart
        assertEquals(1, net.asked.count { it == BoxArtHelper.cheatListUrl(Console.GB) })
        assertEquals("cheat0_desc = \"y\"", helper(dir, net).cheatFile(gbc, Console.GBC))
        assertNull(helper(dir, net).cheatFile(gbc, Console.GB))
    }

    @Test
    fun theNesCheatFolderUrl() { // 19b: libretro's NES folders
        val nes = "Nintendo%20-%20Nintendo%20Entertainment%20System"
        assertEquals("https://api.github.com/repos/libretro/libretro-database/git/trees/master:cht/$nes", BoxArtHelper.cheatListUrl(Console.NES))
        assertEquals("https://raw.githubusercontent.com/libretro/libretro-database/master/cht/$nes/", BoxArtHelper.cheatUrl(Console.NES))
        assertEquals("https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/no-intro/$nes.dat",
            BoxArtHelper.namesUrl(Console.NES))
        val dir = tmp()
        val file = "Sky Quest (USA) (Game Genie).cht"
        val net = FakeNet(mutableMapOf(BoxArtHelper.cheatListUrl(Console.NES) to Net.Got(listing(file).toByteArray())))
        assertEquals(listOf("Game Genie" to file), helper(dir, net).cheatFiles("Sky Quest (USA)", Console.NES))
        assertTrue(File(dir, "cheat-files-nes.txt").isFile) // kept in its own file
    }

    @Test
    fun theSnesCheatFolderUrl() { // 21d: libretro's SNES folders; the listing that is not cut at 1000 files (it holds 2773)
        val snes = "Nintendo%20-%20Super%20Nintendo%20Entertainment%20System"
        assertEquals("https://api.github.com/repos/libretro/libretro-database/git/trees/master:cht/$snes", BoxArtHelper.cheatListUrl(Console.SNES))
        assertEquals("https://raw.githubusercontent.com/libretro/libretro-database/master/cht/$snes/", BoxArtHelper.cheatUrl(Console.SNES))
        assertEquals("https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/no-intro/$snes.dat",
            BoxArtHelper.namesUrl(Console.SNES))
        val dir = tmp()
        val file = "Sky Quest (USA) (Action Replay).cht"
        val net = FakeNet(mutableMapOf(BoxArtHelper.cheatListUrl(Console.SNES) to Net.Got(listing(file).toByteArray()),
            BoxArtHelper.namesUrl(Console.SNES) to Net.Got("game (\n\tname \"Sky Quest (USA)\"\n\trom ( name \"x.sfc\" size 65536 crc 0BADCAFE )\n)\n".toByteArray())))
        assertEquals(listOf("Action Replay" to file), helper(dir, net).cheatFiles("Sky Quest (USA)", Console.SNES))
        assertEquals("Sky Quest (USA)", helper(dir, net).names(Console.SNES)?.find("0badcafe", ""))
        assertTrue(File(dir, "cheat-files-snes.txt").isFile && File(dir, "names-snes.tsv").isFile) // kept in their own files
    }

    @Test
    fun segaCheatFolderUrls() { // 20b: libretro's folders for the three Sega consoles, each list in its own file
        for ((console, system, kept) in listOf(
            Triple(Console.SMS, "Sega%20-%20Master%20System%20-%20Mark%20III", "cheat-files-sms.txt"),
            Triple(Console.GG, "Sega%20-%20Game%20Gear", "cheat-files-gg.txt"),
            Triple(Console.SG, "Sega%20-%20SG-1000", "cheat-files-sg.txt"))) {
            assertEquals("https://api.github.com/repos/libretro/libretro-database/git/trees/master:cht/$system", BoxArtHelper.cheatListUrl(console))
            assertEquals("https://raw.githubusercontent.com/libretro/libretro-database/master/cht/$system/", BoxArtHelper.cheatUrl(console))
            assertEquals("https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/no-intro/$system.dat",
                BoxArtHelper.namesUrl(console))
            val dir = tmp()
            val file = "Sky Quest (Europe) (Action Replay).cht"
            val net = FakeNet(mutableMapOf(BoxArtHelper.cheatListUrl(console) to Net.Got(listing(file).toByteArray())))
            assertEquals(listOf("Action Replay" to file), helper(dir, net).cheatFiles("Sky Quest (Europe)", console))
            assertTrue(File(dir, kept).isFile)
        }
    }

    // 19b: NES games use libretro's NES list; its entries may give the CRC of the whole file or of the file without its
    // 16-byte header (the No-Intro form), so both are tried.
    private val nesHeader = byteArrayOf(0x4E, 0x45, 0x53, 0x1A, 2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)
    private val headerless = nesHeader + ByteArray(0x8000) { (it * 5).toByte() } // listed by its headerless CRC
    private val wholeListed = nesHeader + ByteArray(0x8000) { (it * 9).toByte() } // listed by its whole-file CRC
    private val nesDat = """
        clrmamepro (
        	name "Nintendo - Nintendo Entertainment System"
        )

        game (
        	name "Sky Quest (USA)"
        	rom ( name "Sky Quest (USA).nes" size 32784 crc ${GameId.bare(headerless)!!.uppercase()} )
        )

        game (
        	name "Moon Run (Europe)"
        	rom ( name "Moon Run (Europe).nes" size 32784 crc ${GameId.of(wholeListed).uppercase()} )
        )
    """.trimIndent()
    private fun nesNet() = FakeNet(mutableMapOf(BoxArtHelper.namesUrl(Console.NES) to Net.Got(nesDat.toByteArray()),
        BoxArtHelper.boxUrl(Console.NES) + "Sky%20Quest%20%28USA%29.png" to Net.Got(byteArrayOf(7)),
        BoxArtHelper.boxUrl(Console.NES) + "Moon%20Run%20%28Europe%29.png" to Net.Got(byteArrayOf(8))))
    private fun nes(key: String, id: String = "") = game(key, id).copy(console = Console.NES)

    @Test
    fun nesGamesUseTheNesList() {
        assertEquals("https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/no-intro/" +
            "Nintendo%20-%20Nintendo%20Entertainment%20System.dat", BoxArtHelper.namesUrl(Console.NES))
        assertEquals("https://thumbnails.libretro.com/Nintendo%20-%20Nintendo%20Entertainment%20System/Named_Boxarts/",
            BoxArtHelper.boxUrl(Console.NES))
        val dir = tmp()
        val net = nesNet()
        helper(dir, net, roms = mapOf("m" to wholeListed)).run(listOf(nes("m")), onId = { _, _ -> }, onPicture = {})
        assertTrue(File(dir, "names-nes.tsv").isFile)
        assertTrue(net.asked.none { it == BoxArtHelper.NAMES_URL }) // not the GBA list
    }

    @Test
    fun anNesGameIsFoundByItsHeaderlessCrc() {
        val dir = tmp()
        val art = BoxArt(dir)
        val id = GameId.of(headerless)
        helper(dir, nesNet(), art, roms = mapOf("s" to headerless)).run(listOf(nes("s", id)), onId = { _, _ -> }, onPicture = {})
        assertEquals("Sky Quest (USA)", art.entry(id)!!.name) // kept under the game's own (whole-file) id
        assertEquals(listOf<Byte>(7), art.picture(id)!!.readBytes().toList())
    }

    @Test
    fun anNesGameIsFoundByItsWholeCrc() {
        val dir = tmp()
        val art = BoxArt(dir)
        val id = GameId.of(wholeListed)
        helper(dir, nesNet(), art).run(listOf(nes("m", id)), onId = { _, _ -> }, onPicture = {})
        assertEquals("Moon Run (Europe)", art.entry(id)!!.name)
        assertEquals(emptyList<String>(), read) // found by the known id: the game is not read
    }

    @Test
    fun theNesListIsFetchedOnlyWithAnNesGameInTheList() {
        val net = withList().also { it.replies.putAll(nesNet().replies) }
        helper(tmp(), net).run(listOf(game("e", "1f1c08fb"), game("g", "aaaa0001").copy(console = Console.GB)),
            onId = { _, _ -> }, onPicture = {})
        assertTrue(net.asked.none { it == BoxArtHelper.namesUrl(Console.NES) })
    }

    @Test
    fun cachedListsOf140StillWork() {
        val dir = tmp().also { it.mkdirs() }
        File(dir, "names.tsv").writeText("#time\t$clock\n1f1c08fb\tBPEE\t$sample\n")
        File(dir, "names-gb.tsv").writeText("#time\t$clock\naaaa0001\t\tShock Hunt (World)\n")
        File(dir, "names-gbc.tsv").writeText("#time\t$clock\nbbbb0002\t\tTiny City (World)\n")
        val before = listOf("names.tsv", "names-gb.tsv", "names-gbc.tsv").map { File(dir, it).readText() }
        val net = FakeNet(mutableMapOf())
        val h = helper(dir, net)
        assertEquals(sample, h.names(Console.GBA)?.find("1f1c08fb", ""))
        assertEquals("Shock Hunt (World)", h.names(Console.GB)?.find("aaaa0001", ""))
        assertEquals("Tiny City (World)", h.names(Console.GBC)?.find("bbbb0002", ""))
        assertEquals(emptyList<String>(), net.asked) // nothing downloaded again
        assertEquals(before, listOf("names.tsv", "names-gb.tsv", "names-gbc.tsv").map { File(dir, it).readText() })
    }

    // 20b: the three Sega consoles, each looked up in its own list by the CRC of the whole file.
    private fun segaDat(system: String, vararg games: Pair<String, String>) = "clrmamepro (\n\tname \"Sega - $system\"\n)\n" +
        games.joinToString("") { (name, crc) -> "\ngame (\n\tname \"$name\"\n\trom ( name \"$name.bin\" size 32768 crc $crc )\n)\n" }

    private val segaBoxes = listOf(Console.SMS to "Sky Quest (Europe)", Console.GG to "Moon Run (World)", Console.SG to "Tiny Dig (Japan)")
    private fun segaNet() = FakeNet(mutableMapOf(
        BoxArtHelper.namesUrl(Console.SMS) to Net.Got(segaDat("Master System - Mark III",
            "Sky Quest (Europe)" to "AAAA0001", "Sky Quest 2 (Europe)" to "AAAA0002").toByteArray()),
        BoxArtHelper.namesUrl(Console.GG) to Net.Got(segaDat("Game Gear",
            "Moon Run (World)" to "BBBB0001", "Moon Run 2 (World)" to "BBBB0002").toByteArray()),
        BoxArtHelper.namesUrl(Console.SG) to Net.Got(segaDat("SG-1000",
            "Tiny Dig (Japan)" to "CCCC0001", "Tiny Dig 2 (Japan)" to "CCCC0002").toByteArray()),
    )).also { net -> segaBoxes.forEachIndexed { i, (c, name) ->
        net.replies[BoxArtHelper.boxUrl(c) + BoxArtHelper.encode("$name.png")] = Net.Got(byteArrayOf(i.toByte()))
    } }

    @Test
    fun segaGamesUseTheirOwnLists() {
        assertEquals("https://thumbnails.libretro.com/Sega%20-%20Master%20System%20-%20Mark%20III/Named_Boxarts/", BoxArtHelper.boxUrl(Console.SMS))
        assertEquals("https://thumbnails.libretro.com/Sega%20-%20Game%20Gear/Named_Boxarts/", BoxArtHelper.boxUrl(Console.GG))
        assertEquals("https://thumbnails.libretro.com/Sega%20-%20SG-1000/Named_Boxarts/", BoxArtHelper.boxUrl(Console.SG))
        val dir = tmp()
        val art = BoxArt(dir)
        val net = segaNet()
        val games = listOf(game("m", "aaaa0001").copy(console = Console.SMS), game("g", "bbbb0001").copy(console = Console.GG),
            game("s", "cccc0001").copy(console = Console.SG))
        helper(dir, net, art).run(games, onId = { _, _ -> }, onPicture = {})
        games.forEachIndexed { i, g ->
            assertEquals(segaBoxes[i].second, art.entry(g.id)!!.name)
            assertEquals(listOf(i.toByte()), art.picture(g.id)!!.readBytes().toList())
        }
        assertEquals(emptyList<String>(), read) // found by the whole-file CRC the game list already has
        assertTrue(listOf("names-sms.tsv", "names-gg.tsv", "names-sg.tsv").all { File(dir, it).isFile })
    }

    @Test
    fun aGameGearGameIsNotLookedUpInTheMasterSystemList() {
        val dir = tmp()
        val art = BoxArt(dir)
        val net = segaNet()
        helper(dir, net, art, roms = mapOf("g" to ByteArray(0x8000)))
            .run(listOf(game("g", "aaaa0001").copy(console = Console.GG)), onId = { _, _ -> }, onPicture = {})
        assertEquals(BoxArt.State.NONE, art.entry("aaaa0001")!!.state)
        assertEquals(listOf(BoxArtHelper.namesUrl(Console.GG)), net.asked)
    }

    @Test
    fun segaListsAreFetchedOnlyWithSuchAGameInTheList() {
        val net = withList().also { it.replies.putAll(segaNet().replies) }
        helper(tmp(), net).run(listOf(game("e", "1f1c08fb"), game("g", "bbbb0001").copy(console = Console.GG)),
            onId = { _, _ -> }, onPicture = {})
        assertTrue(BoxArtHelper.namesUrl(Console.GG) in net.asked)
        assertTrue(net.asked.none { it == BoxArtHelper.namesUrl(Console.SMS) || it == BoxArtHelper.namesUrl(Console.SG) })
    }

    @Test
    fun cachedListsOf150StillWork() {
        val dir = tmp().also { it.mkdirs() }
        val kept = listOf(Triple(Console.GBA, "names.tsv", "1f1c08fb"), Triple(Console.GB, "names-gb.tsv", "aaaa0001"),
            Triple(Console.GBC, "names-gbc.tsv", "bbbb0002"), Triple(Console.NES, "names-nes.tsv", "dddd0004"))
        for ((_, file, crc) in kept) File(dir, file).writeText("#time\t$clock\n$crc\t\tGame in $file\n")
        val before = kept.map { File(dir, it.second).readText() }
        val net = segaNet()
        val h = helper(dir, net)
        h.run(listOf(game("m", "aaaa0001").copy(console = Console.SMS)), onId = { _, _ -> }, onPicture = {})
        for ((console, file, crc) in kept) assertEquals("Game in $file", h.names(console)?.find(crc, ""))
        assertTrue(net.asked.all { "Sega" in it }) // none of the older lists downloaded again
        assertEquals(before, kept.map { File(dir, it.second).readText() })
        assertTrue(File(dir, "names-sms.tsv").isFile)
    }

    // 21d: libretro's SNES list holds the CRCs of files without a copier header; a few entries might be of a file with one.
    private val snesRom = ByteArray(0x8000) { (it * 7).toByte() }
    private val copied = ByteArray(512) { (it and 3).toByte() } + snesRom // the same game with a copier header
    private val snesDat = """
        clrmamepro (
        	name "Nintendo - Super Nintendo Entertainment System"
        )

        game (
        	name "Sky Quest (USA)"
        	rom ( name "Sky Quest (USA).sfc" size 32768 crc ${GameId.of(snesRom).uppercase()} )
        )

        game (
        	name "Moon Run (Europe)"
        	rom ( name "Moon Run (Europe).sfc" size 32768 crc 0BADCAFE )
        )
    """.trimIndent()
    private val snesBox = BoxArtHelper.boxUrl(Console.SNES) + "Sky%20Quest%20%28USA%29.png"
    private fun snesNet() = FakeNet(mutableMapOf(BoxArtHelper.namesUrl(Console.SNES) to Net.Got(snesDat.toByteArray()),
        snesBox to Net.Got(byteArrayOf(5))))
    private fun snes(key: String, id: String = "") = game(key, id).copy(console = Console.SNES)

    @Test
    fun snesGamesUseTheSnesList() {
        assertEquals("https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/no-intro/" +
            "Nintendo%20-%20Super%20Nintendo%20Entertainment%20System.dat", BoxArtHelper.namesUrl(Console.SNES))
        assertEquals("https://thumbnails.libretro.com/Nintendo%20-%20Super%20Nintendo%20Entertainment%20System/Named_Boxarts/",
            BoxArtHelper.boxUrl(Console.SNES))
        val dir = tmp()
        val net = snesNet()
        helper(dir, net, roms = mapOf("s" to snesRom)).run(listOf(snes("s")), onId = { _, _ -> }, onPicture = {})
        assertEquals(listOf(BoxArtHelper.namesUrl(Console.SNES), snesBox), net.asked) // no other console's list
        assertTrue(File(dir, "names-snes.tsv").isFile)
    }

    @Test
    fun aHeaderedSnesGameIsFoundByItsHeaderlessCrc() {
        val dir = tmp()
        val art = BoxArt(dir)
        val id = GameId.of(copied)
        helper(dir, snesNet(), art, roms = mapOf("s" to copied)).run(listOf(snes("s", id)), onId = { _, _ -> }, onPicture = {})
        assertEquals("Sky Quest (USA)", art.entry(id)!!.name) // kept under the game's own (whole-file) id
        assertEquals(listOf<Byte>(5), art.picture(id)!!.readBytes().toList())
    }

    @Test
    fun aHeaderlessSnesGameIsFoundByItsWholeCrc() {
        val dir = tmp()
        val art = BoxArt(dir)
        val id = GameId.of(snesRom)
        helper(dir, snesNet(), art).run(listOf(snes("s", id)), onId = { _, _ -> }, onPicture = {})
        assertEquals("Sky Quest (USA)", art.entry(id)!!.name)
        assertEquals(emptyList<String>(), read) // found by the known id: the game is not read
    }

    @Test
    fun anSnesGameIsNotLookedUpInTheNesList() {
        val dir = tmp()
        val art = BoxArt(dir)
        val net = nesNet().also { it.replies.putAll(snesNet().replies) }
        val id = GameId.of(wholeListed) // the NES list has this one
        helper(dir, net, art, roms = mapOf("m" to wholeListed)).run(listOf(snes("m", id)), onId = { _, _ -> }, onPicture = {})
        assertEquals(BoxArt.State.NONE, art.entry(id)!!.state)
        assertTrue(net.asked.none { it == BoxArtHelper.namesUrl(Console.NES) })
    }

    @Test
    fun theSnesListIsFetchedOnlyWithAnSnesGameInTheList() {
        val net = withList().also { it.replies.putAll(snesNet().replies) }
        val dir = tmp()
        helper(dir, net).run(listOf(game("e", "1f1c08fb")), onId = { _, _ -> }, onPicture = {})
        assertTrue(net.asked.none { it == BoxArtHelper.namesUrl(Console.SNES) })
        helper(dir, net, roms = mapOf("s" to snesRom)).run(listOf(game("e", "1f1c08fb"), snes("s")), onId = { _, _ -> }, onPicture = {})
        assertEquals(1, net.asked.count { it == BoxArtHelper.namesUrl(Console.SNES) })
    }

    /** The lists 1.6.x kept are read as they are: nothing is downloaded again for the other consoles' games. */
    @Test
    fun cachedListsOf16xStillWork() {
        val dir = tmp().also { it.mkdirs() }
        File(dir, "names.tsv").writeText("#time\t$clock\n" + GameNames.fromDat(dat).toTsv())
        File(dir, "names-nes.tsv").writeText("#time\t$clock\n" + GameNames.fromDat(nesDat).toTsv())
        val art = BoxArt(dir)
        val net = nesNet().also { it.replies.putAll(withList().replies) }
        helper(dir, net, art).run(listOf(game("e", "1f1c08fb"), nes("m", GameId.of(wholeListed))), onId = { _, _ -> }, onPicture = {})
        assertEquals(sample, art.entry("1f1c08fb")!!.name)
        assertEquals("Moon Run (Europe)", art.entry(GameId.of(wholeListed))!!.name)
        assertTrue(net.asked.none { it.endsWith(".dat") })
    }
}
