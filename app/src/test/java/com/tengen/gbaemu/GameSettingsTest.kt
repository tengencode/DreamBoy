package com.tengen.gbaemu

import org.junit.Assert.assertEquals
import org.junit.Test

class GameSettingsTest {
    @Test
    fun aGameWithNothingStoredIsAuto() {
        val g = GameSettings(MemoryStore()).of("e86b3224")
        assertEquals(GameSettings.AUTO, g.saveType)
        assertEquals(GameSettings.AUTO, g.clock)
    }

    @Test
    fun eachGameKeepsItsOwn() {
        val store = MemoryStore()
        val gs = GameSettings(store)
        gs.set("e86b3224", GameSettings.Game(GameSettings.SAVE_FLASH128, GameSettings.CLOCK_OFF))
        gs.set("04f79685", GameSettings.Game(GameSettings.SAVE_SRAM, GameSettings.AUTO))
        val again = GameSettings(store)
        assertEquals(GameSettings.Game(GameSettings.SAVE_FLASH128, GameSettings.CLOCK_OFF), again.of("e86b3224"))
        assertEquals(GameSettings.Game(GameSettings.SAVE_SRAM, GameSettings.AUTO), again.of("04f79685"))
        assertEquals(GameSettings.Game(), again.of("00000000"))
        again.set("e86b3224", GameSettings.Game()) // back to Auto
        assertEquals(GameSettings.Game(), GameSettings(store).of("e86b3224"))
    }

    @Test
    fun whatTheGameHadWhenDetectedIsRemembered() {
        val store = MemoryStore()
        val gs = GameSettings(store)
        assertEquals(null, gs.detected("e86b3224"))
        gs.remember("e86b3224", GameSettings.SAVE_FLASH128, NativeBridge.HW_RTC or NativeBridge.HW_RUMBLE)
        assertEquals(GameSettings.SAVE_FLASH128 to true, GameSettings(store).detected("e86b3224"))
    }

    @Test
    fun aStoredValueThatDoesNotReadIsAuto() {
        val store = MemoryStore()
        store.put("e86b3224.save", 1) // "unknown" is not a choice
        store.put("e86b3224.clock", 7)
        assertEquals(GameSettings.Game(), GameSettings(store).of("e86b3224"))
    }

    @Test
    fun aGreyGamesLookIsKeptAndSameIsNotStored() { // 17c
        val store = MemoryStore()
        val gs = GameSettings(store)
        assertEquals(Looks.SAME, gs.of("aaaa0001").look)
        gs.set("aaaa0001", GameSettings.Game(look = 3))
        gs.set("bbbb0002", GameSettings.Game(look = Looks.AUTO))
        assertEquals(3, GameSettings(store).of("aaaa0001").look)
        assertEquals(Looks.AUTO, GameSettings(store).of("bbbb0002").look)
        gs.set("aaaa0001", GameSettings.Game())
        assertEquals(null, store.get("aaaa0001.look"))
        store.put("aaaa0001.look", 99) // from a newer version: not a look here
        assertEquals(Looks.SAME, GameSettings(store).of("aaaa0001").look)
    }

    @Test
    fun tvRoundTripsAndAutoIsNotStored() { // 19b: an NES game's TV system
        val store = MemoryStore()
        val gs = GameSettings(store)
        gs.set("aaaa0003", GameSettings.Game(tv = GameSettings.TV_PAL))
        assertEquals(1, store.get("aaaa0003.tv"))
        assertEquals(GameSettings.TV_PAL, GameSettings(store).of("aaaa0003").tv)
        gs.set("aaaa0003", GameSettings.Game(tv = GameSettings.TV_NTSC))
        assertEquals(GameSettings.TV_NTSC, GameSettings(store).of("aaaa0003").tv)
        gs.set("aaaa0003", GameSettings.Game())
        assertEquals(null, store.get("aaaa0003.tv"))
        assertEquals(true, GameSettings.Game(tv = GameSettings.TV_PAL).detects) // (detects is the save type and clock)
    }

    /** Review focus 1: a store written by 1.4.0 has no TV system: every game is Auto. */
    @Test
    fun aStoreFrom140HasNoTvSetting() {
        val store = MemoryStore()
        assertEquals(GameSettings.AUTO, GameSettings(store).of("aaaa0003").tv)
        store.put("aaaa0003.tv", 7) // not a TV system
        assertEquals(GameSettings.AUTO, GameSettings(store).of("aaaa0003").tv)
    }

    /** Review focus 1: a Master System game's settings sit beside a 1.5.0 store's NES and GBA ones and change neither. */
    @Test
    fun aStoreFrom150ReadsAsBefore() {
        val store = MemoryStore()
        store.put("aaaa0003.tv", GameSettings.TV_PAL) // an NES game's, as 1.5.0 wrote it
        store.put("aaaa0003.detected_tv", GameSettings.TV_PAL)
        store.put("e86b3224.save", GameSettings.SAVE_FLASH128) // a GBA game's
        val gs = GameSettings(store)
        gs.set("cccc0005", GameSettings.Game(tv = GameSettings.TV_NTSC)) // a Master System game's
        gs.rememberTv("cccc0005", GameSettings.TV_PAL)
        val again = GameSettings(store)
        assertEquals(GameSettings.TV_PAL, again.of("aaaa0003").tv)
        assertEquals(GameSettings.TV_PAL, again.detectedTv("aaaa0003"))
        assertEquals(GameSettings.SAVE_FLASH128, again.of("e86b3224").saveType)
        assertEquals(GameSettings.TV_NTSC, again.of("cccc0005").tv)
        assertEquals(GameSettings.TV_PAL, again.detectedTv("cccc0005"))
    }

    /** 21d: the same for an SNES game beside a 1.6.x store's NES, Master System and Game Boy ones. */
    @Test
    fun aStoreFrom16xReadsAsBefore() {
        val store = MemoryStore()
        store.put("aaaa0003.tv", GameSettings.TV_PAL) // an NES game's
        store.put("cccc0005.detected_tv", GameSettings.TV_NTSC) // a Master System game's
        store.put("bbbb0002.look", 3) // a grey Game Boy game's
        val gs = GameSettings(store)
        assertEquals(GameSettings.AUTO, gs.of("dddd0007").tv) // an SNES game, new here
        gs.set("dddd0007", GameSettings.Game(tv = GameSettings.TV_PAL))
        gs.rememberTv("dddd0007", GameSettings.TV_NTSC)
        val again = GameSettings(store)
        assertEquals(GameSettings.TV_PAL, again.of("aaaa0003").tv)
        assertEquals(GameSettings.TV_NTSC, again.detectedTv("cccc0005"))
        assertEquals(3, again.of("bbbb0002").look)
        assertEquals(GameSettings.TV_PAL, again.of("dddd0007").tv)
        assertEquals(GameSettings.TV_NTSC, again.detectedTv("dddd0007"))
    }

    @Test
    fun detectedTvIsRemembered() {
        val store = MemoryStore()
        val gs = GameSettings(store)
        assertEquals(null, gs.detectedTv("aaaa0003"))
        gs.rememberTv("aaaa0003", GameSettings.TV_PAL)
        assertEquals(GameSettings.TV_PAL, GameSettings(store).detectedTv("aaaa0003"))
        gs.rememberTv("aaaa0003", -1) // not an NES game's answer: nothing changes
        assertEquals(GameSettings.TV_PAL, gs.detectedTv("aaaa0003"))
        store.put("aaaa0003.detected_tv", 5)
        assertEquals(null, gs.detectedTv("aaaa0003"))
    }

    @Test
    fun tvNames() {
        // short, so three fit side by side in the dialog at a large font size (the longer ones were cut off, Task 11)
        assertEquals(listOf("Auto", "60 Hz", "50 Hz"),
            listOf(GameSettings.AUTO, GameSettings.TV_NTSC, GameSettings.TV_PAL).map(GameSettings::tvName))
    }

    @Test
    fun theTvHelpSaysWhatEachMeansAndWhatAutoChose() {
        val rest = "Used the next time this game opens. Save states made with the other setting don't load."
        assertEquals("60 Hz for US and Japanese games, 50 Hz for European ones. $rest", GameSettings.tvHelp(null))
        assertEquals("60 Hz for US and Japanese games, 50 Hz for European ones. Auto chose 50 Hz the last time. $rest",
            GameSettings.tvHelp(GameSettings.TV_PAL))
        assertEquals("60 Hz for US and Japanese games, 50 Hz for European ones. Auto chose 60 Hz the last time. $rest",
            GameSettings.tvHelp(GameSettings.TV_NTSC))
    }

    /** 21d: which form of the file an SNES game's IPS patch was made for: the choices, and what Auto took. */
    @Test
    fun whatAPatchWasMadeForInWords() {
        assertEquals(listOf("Auto", "A file without a header", "A file with a header"),
            listOf(Patch.MADE_AUTO, Patch.MADE_BARE, Patch.MADE_HEADERED).map(GameSettings::madeName))
        val rest = "If the game looks broken, pick the other kind. The two are separate games, each with its own save."
        assertEquals("Auto chose a file without a header. $rest", GameSettings.madeHelp(Patch.MADE_BARE))
        assertEquals("Auto chose a file with a header. $rest", GameSettings.madeHelp(Patch.MADE_HEADERED))
        assertEquals(rest, GameSettings.madeHelp(null))
    }
}
