package com.tengen.gbaemu

import org.junit.Assert.assertEquals
import org.junit.Test

class ChtFileTest {
    /** Two cheats as libretro-database's GBA files write them (read 2026-10-04). */
    private val real = """
        cheats = 19

        cheat0_desc = "Infinite HP"
        cheat0_code = "42000538+07CF+00000004+014C"
        cheat0_enable = false

        cheat1_desc = "Master Code"
        cheat1_code = "D8BAE4D9+4864DCE5+A86CDBA5+19BA49B3"
        cheat1_enable = false
    """.trimIndent()

    @Test
    fun realFilesGiveNamesAndCodesAsLines() {
        assertEquals(listOf(
            "Infinite HP" to "42000538 07CF\n00000004 014C",
            "Master Code" to "D8BAE4D9 4864DCE5\nA86CDBA5 19BA49B3",
        ), ChtFile.parse(real))
    }

    @Test
    fun quotesBareValuesAndSpacesRoundTheEqualsSign() {
        val text = listOf(
            "# a comment = not a cheat",
            "cheat0_desc=\"Say \\\"hi\\\" C:\\\\x\"",
            "cheat0_code=\"0200A000:63\"",
            "just some words",
            "cheat1_desc   =   Bare name",
            "cheat1_code = 42000538+07CF",
        ).joinToString("\n")
        assertEquals(listOf("Say \"hi\" C:\\x" to "0200A000:63", "Bare name" to "42000538 07CF"), ChtFile.parse(text))
    }

    @Test
    fun windowsLineEndsAndAByteOrderMark() {
        assertEquals(ChtFile.parse(real), ChtFile.parse("\uFEFF" + real.replace("\n", "\r\n")))
    }

    @Test
    fun cheatsComeInNumberOrderAndNeedACode() {
        val text = """
            cheat2_desc = "Third"
            cheat2_code = "42000538+07CF"
            cheat0_desc = "First"
            cheat0_code = "D8BAE4D9+4864DCE5"
            cheat1_desc = "No code"
            cheat3_desc = "Empty code"
            cheat3_code = ""
            cheat4_code = "0200A000:63"
            cheat5_desc = ""
            cheat5_code = "0200A001:01"
            cheat6_desc = "Memory search"
            cheat6_address = "33816576"
            cheat6_handler = "1"
            cheat6_value = "99"
        """.trimIndent()
        assertEquals(listOf(
            "First" to "D8BAE4D9 4864DCE5",
            "Third" to "42000538 07CF",
            "Cheat 5" to "0200A000:63",
            "Cheat 6" to "0200A001:01",
        ), ChtFile.parse(text))
    }

    @Test
    fun aFileThatIsNotACheatFileGivesNothing() {
        val romBytes = String(ByteArray(4096) { (it * 31 + 7).toByte() }, Charsets.UTF_8)
        assertEquals(emptyList<Pair<String, String>>(), ChtFile.parse(romBytes))
        assertEquals(emptyList<Pair<String, String>>(), ChtFile.parse(""))
        assertEquals(emptyList<Pair<String, String>>(), ChtFile.parse("cheats = 0\n"))
    }

    @Test
    fun codePartsPairAnAddressWithItsValue() {
        assertEquals("42000538 07CF", ChtFile.codeLines("42000538+07CF"))
        assertEquals("D8BAE4D9 4864DCE5", ChtFile.codeLines("D8BAE4D9+4864DCE5"))
        assertEquals("42000538 07CF\n00000004", ChtFile.codeLines("42000538+07CF+00000004")) // an odd count: the last alone
        assertEquals("0200A000:63\n42000538 07CF", ChtFile.codeLines("0200A000:63+42000538+07CF"))
        assertEquals("820258400063", ChtFile.codeLines("8202 5840\t0063")) // spaces inside a part removed
        assertEquals("42000538 07CF", ChtFile.codeLines("+42000538++07CF+")) // empty parts dropped
        assertEquals("ABCDEFGH\n07CF", ChtFile.codeLines("ABCDEFGH+07CF")) // not hex: no pair
        assertEquals("", ChtFile.codeLines(" + "))
    }

    private val mine = Cheat("Walk through walls", NativeBridge.CHEAT_CODEBREAKER, "82025840 0063", true)

    @Test
    fun newCheatsGoAfterTheGamesOwnSwitchedOffAndAuto() {
        val m = ChtFile.merge(listOf(mine), listOf("A" to "42000538 07CF", "B" to "D8BAE4D9 4864DCE5")) { true }
        assertEquals(listOf(mine,
            Cheat("A", NativeBridge.CHEAT_AUTO, "42000538 07CF", false),
            Cheat("B", NativeBridge.CHEAT_AUTO, "D8BAE4D9 4864DCE5", false)), m.cheats)
        assertEquals(ChtFile.Merge(m.cheats, added = 2, unreadable = 0, already = 0), m)
    }

    @Test
    fun duplicatesAndUnreadableCheatsAreSkippedAndCounted() {
        val found = listOf(
            "Walk through walls" to "82025840 0063",  // in the list: spaces and case don't matter
            "Walk through walls" to "8202584O 0063",   // another code (a letter O): new, but unreadable
            "Money" to "42000538 07cf",
            "Money" to "4200053807CF",                 // the same inside the file
            "Bad" to "XYZ",
        )
        val readable = { codes: String -> "O" !in codes && codes != "XYZ" }
        val m = ChtFile.merge(listOf(mine.copy(codes = "8202 5840\n0063")), found, readable)
        assertEquals(listOf("Walk through walls", "Money"), m.cheats.map { it.name })
        assertEquals("42000538 07cf", m.cheats[1].codes) // kept as the file wrote it
        assertEquals(1, m.added)
        assertEquals(2, m.unreadable)
        assertEquals(2, m.already)
    }

    /** 20b: the code forms of libretro's Sega files; a template with no value ("XX") is left out and counted. */
    @Test
    fun aSegaChtFileMerges() {
        val text = listOf("cheats = 4",
            "cheat0_desc = \"Counter held\"", "cheat0_code = \"0080-0002\"",
            "cheat1_desc = \"Long jump\"", "cheat1_code = \"3A0-12F+3A0-12F-E66\"",
            "cheat2_desc = \"Two places\"", "cheat2_code = \"C010:05+C011?00:06\"",
            "cheat3_desc = \"Pick a level\"", "cheat3_code = \"00C0-17XX\"").joinToString("\n")
        val asked = ArrayList<String>()
        val m = ChtFile.merge(emptyList(), ChtFile.parse(text)) { asked += it; "X" !in it }
        assertEquals(listOf("0080-0002", "3A0-12F\n3A0-12F-E66", "C010:05\nC011?00:06", "00C0-17XX"), asked)
        assertEquals(asked.dropLast(1), m.cheats.map { it.codes })
        assertEquals("Added 3 cheats. 1 couldn't be read.", ChtFile.note(m))
    }

    @Test
    fun theNoteSaysWhatHappened() {
        fun note(added: Int, unreadable: Int, already: Int) = ChtFile.note(ChtFile.Merge(emptyList(), added, unreadable, already))
        assertEquals("Added 72 cheats.", note(72, 0, 0))
        assertEquals("Added 1 cheat.", note(1, 0, 3))
        assertEquals("Added 70 cheats. 2 couldn't be read.", note(70, 2, 0))
        assertEquals("Added 5 cheats. 1 couldn't be read.", note(5, 1, 0))
        assertEquals("No new cheats in this file.", note(0, 0, 4))
        assertEquals("No new cheats in this file. 1 couldn't be read.", note(0, 1, 4))
        assertEquals("No cheats could be read from this file.", note(0, 3, 0))
        assertEquals("This file has no cheats.", ChtFile.NO_CHEATS)
    }

    @Test
    fun aGameBoyFilesCodesStayReadable() { // 17c: Game Genie codes keep their dashes; GameShark codes joined with + share a line
        val found = ChtFile.parse("""
            cheats = 2
            cheat0_desc = "Lives"
            cheat0_code = "00A-17B-C49+3EA-17B"
            cheat1_desc = "Energy"
            cheat1_code = "01AA23C1+01BB24C1"
        """.trimIndent())
        assertEquals(listOf("Lives" to "00A-17B-C49\n3EA-17B", "Energy" to "01AA23C1 01BB24C1"), found)
    }

    @Test
    fun anNesChtFileMerges() { // 19b: a made-up libretro-style NES file: 6- and 8-letter Game Genie codes and a raw one
        val text = "cheats = 3\n\ncheat0_desc = \"Many lives\"\ncheat0_code = \"SXIOPO\"\ncheat0_enable = false\n\n" +
            "cheat1_desc = \"Jump higher\"\ncheat1_code = \"AAEAULPA\"\ncheat1_enable = false\n\n" +
            "cheat2_desc = \"Full power\"\ncheat2_code = \"0011:05+0012?00:06\"\ncheat2_enable = false\n"
        val asked = ArrayList<String>()
        val m = ChtFile.merge(emptyList(), ChtFile.parse(text)) { asked += it; true }
        assertEquals(3, m.added)
        assertEquals(listOf("SXIOPO", "AAEAULPA", "0011:05\n0012?00:06"), asked)
        assertEquals(listOf("Many lives", "Jump higher", "Full power"), m.cheats.map { it.name })
    }

    /** 21d: a made-up libretro-style SNES file, in the forms libretro's folder holds. */
    @Test
    fun anSnesChtFileMerges() {
        val text = "cheats = 4\n\ncheat0_desc = \"Hold it\"\ncheat0_code = \"7E0010FF\"\ncheat0_enable = false\n\n" +
            "cheat1_desc = \"Jump higher\"\ncheat1_code = \"9CBD-DDDD\"\ncheat1_enable = false\n\n" +
            "cheat2_desc = \"Two at once\"\ncheat2_code = \"7E0010FF+7E001102\"\ncheat2_enable = false\n\n" +
            "cheat3_desc = \"Pick a value\"\ncheat3_code = \"7E0010XX\"\ncheat3_enable = false\n"
        val asked = ArrayList<String>()
        val m = ChtFile.merge(emptyList(), ChtFile.parse(text)) { asked += it; "X" !in it }
        assertEquals(listOf("7E0010FF", "9CBD-DDDD", "7E0010FF 7E001102", "7E0010XX"), asked)
        assertEquals(listOf("Hold it", "Jump higher", "Two at once"), m.cheats.map { it.name })
        assertEquals("Added 3 cheats. 1 couldn't be read.", ChtFile.note(m))
    }
}
