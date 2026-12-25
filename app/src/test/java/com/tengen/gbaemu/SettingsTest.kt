package com.tengen.gbaemu

import org.junit.Assert.assertEquals
import org.junit.Test

class SettingsTest {
    @Test
    fun nothingStoredMeansTheDefaultsWhichAreTodaysBehaviour() {
        val s = Settings.load(MemoryStore())
        assertEquals(Settings(), s)
        assertEquals(false, s.smooth)
        assertEquals(Settings.SIZE_FIT, s.size)
        assertEquals(true, s.sound)
        assertEquals(2, s.soundBursts)
        assertEquals(4, s.fastSpeed)
        assertEquals(64L * 1024 * 1024, s.rewindBudget)
        assertEquals(Settings.LOOK_NORMAL, s.touchLook)
        assertEquals(true, s.buzz)
        assertEquals(false, s.biosFile)
        assertEquals(false, s.showSpeed)
        assertEquals(0, s.skin) // Plain
        assertEquals(0, s.skinImport) // a built-in skin
        assertEquals(true, s.boxArt)
        assertEquals(false, s.hardcore) // off until RetroAchievements approves the app (user decision 2026-10-06)
        assertEquals(true, s.leaderboardNotes)
    }

    @Test
    fun everySettingIsSavedAndReadBack() {
        val store = MemoryStore()
        val s = Settings(smooth = true, size = Settings.SIZE_STRETCH, sound = false, delay = Settings.DELAY_HIGH,
            fastSpeed = NativeBridge.FF_MAX, rewind = false, rewindLength = Settings.LENGTH_LONG,
            touchLook = Settings.LOOK_STRONG, buzz = false, biosFile = true, showSpeed = true, skin = 12, skinImport = 3,
            boxArt = false, hardcore = true, leaderboardNotes = false)
        s.save(store)
        assertEquals(s, Settings.load(store))
    }

    @Test
    fun anImportedSkinIsKeptByItsNumberAndANegativeNumberIsIgnored() {
        val store = MemoryStore()
        Settings(skinImport = 3).save(store)
        assertEquals(3, Settings.load(store).skinImport)
        store.put("touch_skin_import", -1)
        assertEquals(0, Settings.load(store).skinImport)
    }

    @Test
    fun theFastForwardSpeedStoredBefore6bIsKept() {
        val store = MemoryStore()
        store.put("fast_speed", 8) // written by the in-game menu row since 5b
        assertEquals(8, Settings.load(store).fastSpeed)
    }

    @Test
    fun aValueThatDoesNotReadIsItsDefault() {
        val store = MemoryStore()
        for ((key, value) in listOf("size" to 9, "delay" to -2, "fast_speed" to 3, "rewind_length" to 7, "touch_look" to 5,
            "smooth" to 4, "touch_skin" to 13)) store.put(key, value)
        assertEquals(Settings(), Settings.load(store))
    }

    @Test
    fun theDelayAndTheRewindLengthMeanBurstsAndBytes() {
        assertEquals(listOf(2, 4, 8), listOf(Settings.DELAY_LOW, Settings.DELAY_MEDIUM, Settings.DELAY_HIGH)
            .map { Settings(delay = it).soundBursts })
        assertEquals(listOf(24L, 64L, 128L).map { it * 1024 * 1024 },
            listOf(Settings.LENGTH_SHORT, Settings.LENGTH_NORMAL, Settings.LENGTH_LONG).map { Settings(rewindLength = it).rewindBudget })
        assertEquals(0L, Settings(rewind = false).rewindBudget)
    }

    @Test
    fun greyGamesAreAutomaticUntilChosenAndAnUnknownLookIsAutomatic() { // 17c
        val store = MemoryStore()
        assertEquals(Looks.AUTO, Settings.load(store).greyLook)
        Settings(greyLook = 0).save(store)
        assertEquals(0, Settings.load(store).greyLook)
        Settings(greyLook = 13).save(store)
        assertEquals(13, Settings.load(store).greyLook)
        store.put("grey_look", 99)
        assertEquals(Looks.AUTO, Settings.load(store).greyLook)
    }

    @Test
    fun eachFamilyKeepsItsOwnImportedSkin() {
        val store = MemoryStore()
        val s = Settings(skinImport = 2, skinImportGb = 5)
        s.save(store)
        assertEquals(s, Settings.load(store))
        assertEquals(2, s.skinImportFor("gba"))
        assertEquals(5, s.skinImportFor("gb"))
        store.put("touch_skin_import_gb", -1)
        assertEquals(0, Settings.load(store).skinImportGb)
    }

    @Test
    fun aSettingsFileFrom120ReadsAsBefore() {
        val store = MemoryStore()
        store.put("touch_skin_import", 3) // 1.2.0 knew only this one: the GBA games' skin
        val s = Settings.load(store)
        assertEquals(3, s.skinImport)
        assertEquals(0, s.skinImportGb)
    }

    @Test
    fun colourAndFilterRoundTrip() { // 18
        val store = MemoryStore()
        for (s in listOf(Settings(colourFix = false, filter = NativeBridge.FILTER_SCANLINES), Settings(filter = NativeBridge.FILTER_GRID))) {
            s.save(store)
            assertEquals(s, Settings.load(store))
        }
    }

    @Test
    fun turboSettingsRoundTripWithDefaults() { // 18
        val empty = Settings.load(MemoryStore()) // also a 1.3.0 file: turbo 15 a second, no touch buttons
        assertEquals(2, empty.turboFrames)
        assertEquals(false, empty.touchTurbo)
        val store = MemoryStore()
        for (s in listOf(Settings(turboFrames = 3, touchTurbo = true), Settings(turboFrames = 1))) {
            s.save(store)
            assertEquals(s, Settings.load(store))
        }
        store.put("turbo_frames", 9)
        assertEquals(2, Settings.load(store).turboFrames)
        store.put("turbo_frames", 0)
        assertEquals(2, Settings.load(store).turboFrames)
        assertEquals(listOf(3, 2, 1), Settings.TURBO_FRAMES)
        assertEquals(listOf("10", "15", "30"), Settings.TURBO_NAMES)
    }

    @Test
    fun aSettingsFileFrom130GetsTheNewDefaults() {
        val store = MemoryStore()
        store.put("size", Settings.SIZE_INTEGER) // 1.3.0 knew neither colour_fix nor screen_filter
        val s = Settings.load(store)
        assertEquals(true, s.colourFix)
        assertEquals(NativeBridge.FILTER_NONE, s.filter)
        store.put("screen_filter", 7)
        assertEquals(NativeBridge.FILTER_NONE, Settings.load(store).filter)
        assertEquals(listOf("None", "LCD grid", "Scanlines"), Settings.FILTER_NAMES)
    }

    @Test
    fun nesGamesAreNotColourCorrected() = assertEquals(NativeBridge.COLOUR_NONE, Settings.colourMode(true, Console.NES))

    @Test
    fun segaGamesAreNotColourCorrected() {
        for (c in listOf(Console.SMS, Console.GG, Console.SG)) assertEquals("$c", NativeBridge.COLOUR_NONE, Settings.colourMode(true, c))
    }

    @Test
    fun snesGamesAreNotColourCorrected() {
        assertEquals(NativeBridge.COLOUR_NONE, Settings.colourMode(true, Console.SNES))
    }

    @Test
    fun colourModeFollowsTheConsole() {
        assertEquals(NativeBridge.COLOUR_GBA, Settings.colourMode(true, Console.GBA))
        assertEquals(NativeBridge.COLOUR_GBC, Settings.colourMode(true, Console.GBC))
        assertEquals(NativeBridge.COLOUR_NONE, Settings.colourMode(true, Console.GB)) // grey games keep their own colours
        assertEquals(NativeBridge.COLOUR_NONE, Settings.colourMode(true, null))
        for (c in Console.entries) assertEquals(NativeBridge.COLOUR_NONE, Settings.colourMode(false, c))
    }

    @Test
    fun pickingAnImportedSkinTouchesOnlyItsFamily() {
        val s = Settings(skin = 4, skinImport = 2)
        assertEquals(Settings(skin = 4, skinImport = 2, skinImportGb = 5), s.withImported("gb", 5))
        assertEquals(Settings(skin = 4, skinImport = 7), s.withImported("gba", 7))
    }

    @Test
    fun aBuiltInSkinClearsBothImportedChoices() {
        assertEquals(Settings(skin = 6), Settings(skin = 4, skinImport = 2, skinImportGb = 5).withBuiltIn(6))
    }

    @Test
    fun removingASkinClearsItsOwnChoice() {
        val s = Settings(skinImport = 2, skinImportGb = 5)
        assertEquals(Settings(skinImport = 2), s.withoutImported(5))
        assertEquals(Settings(skinImportGb = 5), s.withoutImported(2))
        assertEquals(s, s.withoutImported(9))
    }

    /** 19b: a 1.4.0 settings file has no NES skin choice; the GBA and Game Boy ones read as before. */
    @Test
    fun aSettingsFileFrom140ReadsAsBefore() {
        val store = MemoryStore()
        store.put("touch_skin_import", 3)
        store.put("touch_skin_import_gb", 4)
        val s = Settings.load(store)
        assertEquals(3, s.skinImportFor("gba"))
        assertEquals(4, s.skinImportFor("gb"))
        assertEquals(0, s.skinImportFor("nes"))
        assertEquals(0, s.skinImportNes)
    }

    @Test
    fun eachFamilyKeepsItsOwnSkin() {
        val s = Settings(skin = 4, skinImport = 2, skinImportGb = 5)
        val nes = s.withImported("nes", 8)
        assertEquals(Settings(skin = 4, skinImport = 2, skinImportGb = 5, skinImportNes = 8), nes)
        assertEquals(8, nes.skinImportFor("nes"))
        val store = MemoryStore()
        nes.save(store)
        assertEquals(nes, Settings.load(store))
        store.put("touch_skin_import_nes", -1)
        assertEquals(0, Settings.load(store).skinImportNes)
        assertEquals(Settings(skin = 6), nes.withBuiltIn(6)) // a built-in skin: back from all three
        val snes = nes.withImported("snes", 9) // 21d
        assertEquals(Settings(skin = 4, skinImport = 2, skinImportGb = 5, skinImportNes = 8, skinImportSnes = 9), snes)
        assertEquals(listOf(2, 5, 8, 0, 0, 9), Console.FAMILIES.map(snes::skinImportFor))
        snes.save(store)
        assertEquals(snes, Settings.load(store))
        store.put("touch_skin_import_snes", -1)
        assertEquals(0, Settings.load(store).skinImportSnes)
        assertEquals(Settings(skin = 6), snes.withBuiltIn(6))
    }

    @Test
    fun aMissingNesSkinClearsOnlyItsOwnFamily() {
        val s = Settings(skinImport = 2, skinImportGb = 5, skinImportNes = 8)
        assertEquals(Settings(skinImport = 2, skinImportGb = 5), s.withoutImported(8))
        assertEquals(Settings(skinImportGb = 5, skinImportNes = 8), s.withoutImported(2))
    }

    @Test
    fun aMissingSnesSkinClearsOnlyItsOwnFamily() {
        val s = Settings(skinImport = 2, skinImportGb = 5, skinImportNes = 8, skinImportSnes = 9)
        assertEquals(s.copy(skinImportSnes = 0), s.withoutImported(9))
        assertEquals(s.copy(skinImportNes = 0), s.withoutImported(8))
        assertEquals(s.copy(skinImportSnes = 0), s.withImported("snes", 0)) // the missing-skin pass
    }

    /** Review focus 1 (21d): a 1.6.x settings file has no SNES skin choice; the other three read as before. */
    @Test
    fun aSettingsFileFrom16xReadsAsBefore() {
        val store = MemoryStore()
        store.put("touch_skin", 4)
        store.put("touch_skin_import", 3)
        store.put("touch_skin_import_gb", 4)
        store.put("touch_skin_import_nes", 5)
        val s = Settings.load(store)
        assertEquals(Settings(skin = 4, skinImport = 3, skinImportGb = 4, skinImportNes = 5), s)
        assertEquals(0, s.skinImportFor("snes"))
    }

    /** Review focus 1 (20b): the imported skins a 1.5.0 user chose stay chosen, and nothing new is stored for Sega games. */
    @Test
    fun aSettingsFileFrom150ReadsAsBefore() {
        val store = MemoryStore()
        store.put("touch_skin_import", 3)
        store.put("touch_skin_import_gb", 4)
        store.put("touch_skin_import_nes", 5)
        val s = Settings.load(store)
        assertEquals(listOf(3, 4, 5, 0, 0, 0), Console.FAMILIES.map(s::skinImportFor))
        val again = MemoryStore()
        s.save(again)
        assertEquals(s, Settings.load(again))
    }

    /** Review focus 1 (20b): a Game Boy skin never leaks onto a Sega game, nor is it lost because of one. */
    @Test
    fun segaFamiliesStillNeverGetAnImportedSkin() {
        val s = Settings(skin = 4, skinImport = 2, skinImportGb = 5, skinImportNes = 8, skinImportSnes = 9)
        for (family in listOf("sms", "gg")) {
            assertEquals(family, 0, s.skinImportFor(family))
            assertEquals(family, s, s.withImported(family, 3))
            assertEquals(family, s, s.withImported(family, 0)) // (the missing-skin pass would do this)
        }
    }
}
