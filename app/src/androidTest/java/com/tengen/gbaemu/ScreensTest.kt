package com.tengen.gbaemu

import android.graphics.Bitmap
import android.os.SystemClock
import android.view.MotionEvent
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.consumeWindowInsets
import androidx.compose.foundation.layout.exclude
import androidx.compose.foundation.layout.requiredSize
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.toPixelMap
import androidx.compose.ui.test.assertCountEquals
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsNotSelected
import androidx.compose.ui.test.assertIsSelected
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.assert
import androidx.compose.ui.test.captureToImage
import androidx.compose.ui.test.hasClickAction
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.junit4.createComposeRule
import androidx.compose.ui.test.longClick
import androidx.compose.ui.test.onAllNodesWithContentDescription
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onFirst
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onRoot
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.performSemanticsAction
import androidx.compose.ui.test.performTouchInput
import androidx.compose.ui.unit.dp
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import java.io.File
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith

/** The screens of milestone 8a's new look, 8b's skins and 9's Delta skins: what they show and what tapping them does. */
@RunWith(AndroidJUnit4::class)
class ScreensTest {
    @get:Rule
    val compose = createComposeRule()

    @Test
    fun thePauseMenuShowsResumeTheTilesAndPicksASpeed() {
        var picked = 0
        var resumed = false
        compose.setContent {
            AppTheme {
                GameMenu("Sun Quest", 4, onFastSpeed = { picked = it }, onResume = { resumed = true }, onSave = {}, onLoad = {},
                    onCheats = {}, onSettings = {}, onRestart = {}, onQuit = {})
            }
        }
        for (label in listOf("Sun Quest", "Resume", "Save state", "Load state", "Cheats", "Settings", "Restart", "Quit")) {
            compose.onNodeWithText(label).assertIsDisplayed()
        }
        compose.onNodeWithText("8×").performClick()
        assertEquals(8, picked)
        compose.onNodeWithText("Max").performClick()
        assertEquals(NativeBridge.FF_MAX, picked)
        compose.onNodeWithText("Resume").performClick()
        assertEquals(true, resumed)
    }

    @Test
    fun aSettingsSwitchAndChoiceChangeTheirSetting() {
        var changed = Settings()
        compose.setContent {
            AppTheme {
                SettingsScreen(SettingsPage.PICTURE, Settings(), KeyBindings(MemoryStore()), 0, "Built-in",
                    onPage = {}, onBack = {}, onChange = { changed = it }, onPickKey = { _, _ -> }, onResetKeys = {},
                    onChooseBios = {}, onBuiltInBios = {})
            }
        }
        compose.onNodeWithText("Show speed").performClick()
        assertEquals(true, changed.showSpeed)
        compose.onNodeWithText("Smooth").performClick()
        assertEquals(true, changed.smooth)
        compose.onNodeWithText("Whole steps").performClick()
        assertEquals(Settings.SIZE_NAMES.indexOf("Whole-number steps"), changed.size)
    }

    @Test
    fun thePicturePageHasColourAndFilter() { // 18
        var changed = Settings()
        compose.setContent {
            AppTheme {
                SettingsScreen(SettingsPage.PICTURE, Settings(), KeyBindings(MemoryStore()), 0, "Built-in",
                    onPage = {}, onBack = {}, onChange = { changed = it }, onPickKey = { _, _ -> }, onResetKeys = {},
                    onChooseBios = {}, onBuiltInBios = {})
            }
        }
        compose.onNodeWithText("Colour correction").performScrollTo().performClick()
        assertEquals(false, changed.colourFix) // it was on
        compose.onNodeWithText("Scanlines").performScrollTo().performClick()
        assertEquals(NativeBridge.FILTER_SCANLINES, changed.filter)
    }

    /** The Picture page is for every console's games, so its help names none. */
    @Test
    fun thePicturePagesPixelHelpNamesNoConsole() {
        compose.setContent {
            AppTheme {
                SettingsScreen(SettingsPage.PICTURE, Settings(), KeyBindings(MemoryStore()), 0, "Built-in",
                    onPage = {}, onBack = {}, onChange = {}, onPickKey = { _, _ -> }, onResetKeys = {}, onChooseBios = {}, onBuiltInBios = {})
            }
        }
        compose.onAllNodesWithText("GBA pixel", substring = true).assertCountEquals(0)
        compose.onAllNodesWithText("every pixel of the game", substring = true).assertCountEquals(2)
    }

    @Test
    fun theTouchPageHasTheTurboGroup() { // 18
        val s = mutableStateOf(Settings())
        compose.setContent {
            AppTheme {
                SettingsScreen(SettingsPage.TOUCH, s.value, KeyBindings(MemoryStore()), 0, "Built-in",
                    onPage = {}, onBack = {}, onChange = { s.value = it }, onPickKey = { _, _ -> }, onResetKeys = {},
                    onChooseBios = {}, onBuiltInBios = {})
            }
        }
        compose.onNodeWithText("Adds Turbo buttons for A and B (2 and 1 in Sega games), and for X and Y in SNES games, to the built-in touch layouts. Not on imported skins.").performScrollTo()
        compose.onNodeWithText("Turbo buttons").performScrollTo().performClick()
        assertEquals(true, s.value.touchTurbo)
        compose.onNodeWithText("Presses a second while held. Also for the Turbo keys on a keyboard or controller.").performScrollTo()
        compose.onNodeWithText("30").performScrollTo().performClick()
        assertEquals(1, s.value.turboFrames)
        compose.onNodeWithText("10").performScrollTo().performClick()
        assertEquals(Settings(touchTurbo = true, turboFrames = 3), s.value)
    }

    @Test
    fun theKeyTableListsTurboAAndB() { // 18
        val picked = ArrayList<Pair<Int, Int>>()
        val keys = KeyBindings(MemoryStore()).apply { assign(KeyMap.TURBO_B, KeyBindings.CONTROLLER, android.view.KeyEvent.KEYCODE_BUTTON_Y) }
        compose.setContent {
            AppTheme {
                SettingsScreen(SettingsPage.KEYS, Settings(), keys, 0, "Built-in",
                    onPage = {}, onBack = {}, onChange = {}, onPickKey = { bit, device -> picked += bit to device }, onResetKeys = {},
                    onChooseBios = {}, onBuiltInBios = {})
            }
        }
        compose.onNodeWithText("In Sega games, A is button 2 and B is button 1.", substring = true).assertIsDisplayed() // 20b
        compose.onNodeWithText("Turbo A").performScrollTo().assertIsDisplayed()
        compose.onNodeWithText("Turbo B").performScrollTo().assertIsDisplayed()
        compose.onNode(hasText("Y") and hasClickAction()).performScrollTo().performClick() // (Y's own row has none left, 21d)
        assertEquals(listOf(KeyMap.TURBO_B to KeyBindings.CONTROLLER), picked)
        compose.onAllNodesWithText("—").assertCountEquals(8) // Turbo A, X and Y on both, Turbo B's keyboard key, Y's controller button
    }

    @Test
    fun theKeyTableListsXAndYAndTheirTurbos() { // 21d
        val picked = ArrayList<Pair<Int, Int>>()
        compose.setContent {
            AppTheme {
                SettingsScreen(SettingsPage.KEYS, Settings(), KeyBindings(MemoryStore()), 0, "Built-in",
                    onPage = {}, onBack = {}, onChange = {}, onPickKey = { bit, device -> picked += bit to device }, onResetKeys = {},
                    onChooseBios = {}, onBuiltInBios = {})
            }
        }
        compose.onNodeWithText("X and Y are for SNES games.", substring = true).assertIsDisplayed()
        compose.onNodeWithText("Button").assertIsDisplayed() // the first column, for every console
        compose.onNodeWithText("GBA").assertDoesNotExist()
        for (name in listOf("Turbo X", "Turbo Y")) compose.onNodeWithText(name).performScrollTo().assertIsDisplayed()
        compose.onNodeWithText("D").performScrollTo().performClick()
        compose.onNodeWithText("C").performScrollTo().performClick()
        compose.onNode(hasText("Y") and hasClickAction()).performScrollTo().performClick()
        assertEquals(listOf(KeyMap.X to KeyBindings.KEYBOARD, KeyMap.Y to KeyBindings.KEYBOARD, KeyMap.Y to KeyBindings.CONTROLLER), picked)
    }

    /** The heads of the two key columns stand over their keys, which are centred. */
    @Test
    fun theKeyTablesHeadsAreCentredLikeItsKeys() {
        compose.setContent {
            AppTheme {
                SettingsScreen(SettingsPage.KEYS, Settings(), KeyBindings(MemoryStore()), 0, "Built-in",
                    onPage = {}, onBack = {}, onChange = {}, onPickKey = { _, _ -> }, onResetKeys = {}, onChooseBios = {}, onBuiltInBios = {})
            }
        }
        for (head in listOf("Keyboard", "Controller")) {
            val layouts = mutableListOf<androidx.compose.ui.text.TextLayoutResult>()
            compose.onNodeWithText(head).performSemanticsAction(androidx.compose.ui.semantics.SemanticsActions.GetTextLayoutResult) { it(layouts) }
            val line = layouts.single()
            assertEquals(head, line.size.width / 2f, (line.getLineLeft(0) + line.getLineRight(0)) / 2, 2f)
        }
    }

    /** 20b: with five families, the editor says whose layout it is, in the settings rows' words. */
    @Test
    fun theLayoutEditorNamesTheConsole() {
        val console = mutableStateOf(Console.GBA)
        compose.setContent {
            AppTheme {
                LayoutEditor(false, emptyMap(), null, Settings.LOOK_NORMAL, onSave = {}, onCancel = {}, console = console.value)
            }
        }
        for ((c, name) in listOf(Console.GBA to "GBA", Console.GB to "Game Boy", Console.NES to "NES",
            Console.SMS to "Master System", Console.GG to "Game Gear")) {
            console.value = c
            compose.onNodeWithText("$name upright layout").assertIsDisplayed()
        }
    }

    /** With nothing picked the bar is at the top, over the picture's block: the block's name shows whole below it. */
    @Test
    fun theLayoutEditorsBarLeavesThePicturesNameFree() {
        val console = mutableStateOf(Console.GBA)
        compose.setContent {
            AppTheme {
                LayoutEditor(false, emptyMap(), null, Settings.LOOK_NORMAL, onSave = {}, onCancel = {}, console = console.value)
            }
        }
        for (c in listOf(Console.GBA, Console.SNES)) { // the lowest picture and one of the tallest
            console.value = c
            assertThePicturesNameIsFree(c)
        }
    }

    /** The same on a small phone with large text (320 dp, font 1.3): the hint took two lines, the bar covered the name. */
    @Test
    fun theLayoutEditorsBarLeavesThePicturesNameFreeOnASmallPhone() {
        compose.setContent {
            val density = androidx.compose.ui.platform.LocalDensity.current.density
            val cutout = WindowInsets.safeDrawing.exclude(WindowInsets(top = 42.dp)) // as the emulator's camera at 320 dp
            androidx.compose.runtime.CompositionLocalProvider(
                androidx.compose.ui.platform.LocalDensity provides androidx.compose.ui.unit.Density(density, 1.3f)) {
                AppTheme {
                    Box(Modifier.requiredSize(320.dp, 640.dp).consumeWindowInsets(cutout)) {
                        LayoutEditor(false, emptyMap(), null, Settings.LOOK_NORMAL, onSave = {}, onCancel = {})
                    }
                }
            }
        }
        assertThePicturesNameIsFree(Console.GBA)
    }

    private fun assertThePicturesNameIsFree(c: Console) {
        val dp = InstrumentationRegistry.getInstrumentation().targetContext.resources.displayMetrics.density
        val barEnd = compose.onNodeWithText("${c.familyName} upright layout").fetchSemanticsNode().boundsInRoot.bottom + 8 * dp
        val image = compose.onRoot().captureToImage().toPixelMap()
        val name = (0 until image.height).filter { y -> (0 until image.width).any { x -> image[x, y] == Color(0xFF9C998F) } }
        assertTrue("$c: the name is covered", name.isNotEmpty())
        assertTrue("$c: the name starts at ${name.first()}, the bar ends at $barEnd", name.first() > barEnd + 2 * dp)
    }

    /** 21d: a see-through bar matches no colour of the theme, so its words fell back to black, unreadable in dark mode. */
    @Test
    fun theLayoutEditorsHintIsReadableInDarkMode() {
        var words = Color.Unspecified
        compose.setContent {
            AppTheme(dark = true) {
                words = MaterialTheme.colorScheme.onSurface
                LayoutEditor(false, emptyMap(), null, Settings.LOOK_NORMAL, onSave = {}, onCancel = {}, console = Console.SNES)
            }
        }
        val layouts = mutableListOf<androidx.compose.ui.text.TextLayoutResult>()
        compose.onNodeWithText("Drag to move. Tap to resize.")
            .performSemanticsAction(androidx.compose.ui.semantics.SemanticsActions.GetTextLayoutResult) { it(layouts) }
        assertEquals(words, layouts.single().layoutInput.style.color)
    }

    @Test
    fun thePictureSummaryNamesAFilterOnlyWhenOneIsOn() {
        val s = mutableStateOf(Settings())
        compose.setContent {
            AppTheme {
                SettingsScreen(SettingsPage.MAIN, s.value, KeyBindings(MemoryStore()), 0, "Built-in",
                    onPage = {}, onBack = {}, onChange = {}, onPickKey = { _, _ -> }, onResetKeys = {},
                    onChooseBios = {}, onBuiltInBios = {})
            }
        }
        compose.onNodeWithText("Sharp · Fit screen").assertIsDisplayed()
        s.value = Settings(filter = NativeBridge.FILTER_GRID)
        compose.onNodeWithText("Sharp · Fit screen · LCD grid").assertIsDisplayed()
    }

    /** Settings at [start], following onPage like the app does; [opened] counts GitHub-page taps. */
    private fun settingsAt(start: SettingsPage, onGithub: () -> Unit = {}) {
        val page = mutableStateOf(start)
        compose.setContent {
            AppTheme {
                SettingsScreen(page.value, Settings(), KeyBindings(MemoryStore()), 0, "Built-in",
                    onPage = { page.value = it }, onBack = { page.value = page.value.up ?: SettingsPage.MAIN }, onChange = {},
                    onPickKey = { _, _ -> }, onResetKeys = {}, onChooseBios = {}, onBuiltInBios = {},
                    version = "1.0.0", onOpenGithub = onGithub)
            }
        }
    }

    @Test
    fun aboutShowsTheNameVersionAndLinks() {
        var github = 0
        settingsAt(SettingsPage.MAIN) { github++ }
        compose.onNodeWithText("About DreamBoy").performScrollTo().performClick()
        compose.onNodeWithText("Version 1.0.0").assertIsDisplayed()
        compose.onNodeWithText("A Game Boy Advance, Game Boy, Game Boy Color, NES, SNES, Master System, Game Gear and SG-1000 emulator for Android.").assertIsDisplayed()
        val ctx = InstrumentationRegistry.getInstrumentation().targetContext
        assertEquals("1.7.0", ctx.packageManager.getPackageInfo(ctx.packageName, 0).versionName) // DreamBoy 1.7.0
        for (row in listOf("GitHub page", "Open-source licences", "Privacy policy")) compose.onNodeWithText(row).assertIsDisplayed()
        compose.onNodeWithText("GitHub page").performClick()
        assertEquals(1, github)
    }

    @Test
    fun licencesListEveryPartAndOpenItsText() {
        settingsAt(SettingsPage.LICENCES)
        compose.onNodeWithText("Jetpack Compose", substring = true).assertExists()
        compose.onNodeWithText("zlib-style").assertExists() // the MD5 code inside rcheevos
        compose.onNodeWithText("rcheevos 12.5.0 (RetroAchievements)").performScrollTo().performClick()
        compose.onNodeWithText("MIT License", substring = true).assertExists()
    }

    @Test
    fun privacyPolicyIsShown() {
        settingsAt(SettingsPage.PRIVACY)
        compose.onAllNodesWithText("RetroAchievements", substring = true).fetchSemanticsNodes().let { assertEquals(true, it.isNotEmpty()) }
        compose.onAllNodesWithText("## ", substring = true).assertCountEquals(0) // headings shown as headings, not markdown
        compose.onAllNodesWithText("**", substring = true).assertCountEquals(0)
    }

    @Test
    fun theSkinRowShowsTheSkinAndTheSkinPagePicksOne() {
        var page: SettingsPage? = null
        var changed = Settings()
        val content = mutableStateOf(SettingsPage.TOUCH)
        compose.setContent {
            AppTheme {
                SettingsScreen(content.value, Settings(skin = 5), KeyBindings(MemoryStore()), 0, "Built-in",
                    onPage = { page = it }, onBack = {}, onChange = { changed = it }, onPickKey = { _, _ -> }, onResetKeys = {},
                    onChooseBios = {}, onBuiltInBios = {})
            }
        }
        compose.onNodeWithText("Black").assertIsDisplayed() // the Skin row's summary
        compose.onNodeWithText("Skin").performClick()
        assertEquals(SettingsPage.SKIN, page)
        content.value = SettingsPage.SKIN
        compose.onNodeWithText("Classic grey").assertExists()
        compose.onNodeWithText("Ice").performClick()
        assertEquals(1, changed.skin)
        assertEquals("ice", Skins.at(changed.skin).id)
    }

    @Test
    fun theGameListShowsTheContinueCardAndOpensAGamesSheetFromItsButton() {
        val older = GameEntry("a", "u", "Dungeon Run", lastPlayed = 100)
        val newest = GameEntry("b", "u", "Green Quest", lastPlayed = 300)
        val never = GameEntry("c", "u", "Micro Party")
        var held: GameEntry? = null
        var played: GameEntry? = null
        compose.setContent {
            AppTheme {
                LibraryScreen(listOf(newest, older, never), "GBA", scanning = false, message = null, refresh = 0,
                    picture = { null }, onPlay = { played = it }, onHold = { held = it }, onOpenGame = {}, onChangeFolder = {},
                    onSettings = {})
            }
        }
        compose.onNodeWithTag("continue").assertIsDisplayed()
        compose.onNode(hasText("Green Quest")).assertIsDisplayed()
        compose.onNodeWithText("Continue").assertIsDisplayed()
        compose.onNodeWithContentDescription("Dungeon Run: more").performClick()
        assertEquals(older, held)
        compose.onNodeWithTag("continue").performClick()
        compose.waitForIdle() // the cartridge goes into the slot first, then the game opens
        assertEquals(newest, played)
    }

    @Test
    fun importedSkinsArePickedImportedAndRemovedAndTheirLayoutRowsAreOff() {
        var changed = Settings()
        var imported = false
        var removed = 0
        val edited = ArrayList<Boolean>()
        val page = mutableStateOf(SettingsPage.SKIN)
        val skins = listOf(ImportedSkin(2, "Bumble", null, upright = true, sideways = false))
        compose.setContent {
            AppTheme {
                SettingsScreen(page.value, Settings(skin = 5, skinImport = 2), KeyBindings(MemoryStore()), 0, "Built-in",
                    onPage = {}, onBack = {}, onChange = { changed = it }, onPickKey = { _, _ -> }, onResetKeys = {},
                    onChooseBios = {}, onBuiltInBios = {}, onEditLayout = { side, _ -> edited += side }, importedSkins = skins,
                    onImportSkin = { imported = true }, onRemoveSkin = { removed = it })
            }
        }
        compose.onNodeWithText("Bumble").performScrollTo().performClick()
        assertEquals(2, changed.skinImport)
        compose.onNodeWithText("Import").performScrollTo().performClick()
        assertEquals(true, imported)
        compose.onNodeWithText("Bumble").performScrollTo().performTouchInput { longClick() }
        compose.onNodeWithText("Remove Bumble?").assertIsDisplayed()
        compose.onNodeWithText("Remove").performClick()
        assertEquals(2, removed)
        compose.onNodeWithText("Ice").performScrollTo().performClick()
        assertEquals(1, changed.skin) // a built-in skin: the imported one is no longer chosen
        assertEquals(0, changed.skinImport)
        page.value = SettingsPage.TOUCH
        compose.onNodeWithText("GBA: Bumble · Game Boy: ${Skins.at(5).name} · NES: ${Skins.at(5).name} · SNES: ${Skins.at(5).name} · Sega: ${Skins.at(5).name}").assertIsDisplayed() // the Skin row names each family's skin
        compose.onNodeWithText("This skin sets its own layout").assertIsDisplayed() // upright: the skin covers it
        compose.onNodeWithText("Edit GBA upright layout").performClick()
        compose.onNodeWithText("Edit GBA sideways layout").performClick()
        compose.onNodeWithText("For GBA games").assertIsDisplayed() // 19b: the GBA rows say whose they are, as the others do
        assertEquals(listOf(true), edited) // only sideways opens
    }

    /** One imported skin per family that can have one, each with both layouts, all four chosen. */
    private val everySkin = listOf(ImportedSkin(2, "Bumble", null, upright = true, sideways = true),
        ImportedSkin(3, "Pocket", null, upright = true, sideways = true, family = "gb"),
        ImportedSkin(4, "Brick", null, upright = true, sideways = true, family = "nes"),
        ImportedSkin(5, "Super", null, upright = true, sideways = true, family = "snes"))
    private val allImported = Settings(skin = 1, skinImport = 2, skinImportGb = 3, skinImportNes = 4, skinImportSnes = 5)

    /** 20b: Sega games have no imported skins, so the built-in one is in use whatever the other consoles chose. */
    @Test
    fun theBuiltInSkinStaysInUseForSegaGames() {
        compose.setContent {
            AppTheme {
                SettingsScreen(SettingsPage.SKIN, allImported, KeyBindings(MemoryStore()), 0, "Built-in",
                    onPage = {}, onBack = {}, onChange = {}, onPickKey = { _, _ -> }, onResetKeys = {},
                    onChooseBios = {}, onBuiltInBios = {}, importedSkins = everySkin)
            }
        }
        compose.onNodeWithText("Ice").performScrollTo().assertIsSelected()
        compose.onNodeWithText("Plain").performScrollTo().assertIsNotSelected()
        for (s in everySkin) compose.onNodeWithText(s.name).performScrollTo().assertIsSelected()
        compose.onNodeWithText("Master System, Game Gear and SG-1000 games use the built-in skin", substring = true)
            .performScrollTo().assertIsDisplayed()
    }

    @Test
    fun theTouchPageNeverSaysASkinSetsASegaLayout() {
        val edited = ArrayList<Pair<Boolean, String>>()
        compose.setContent {
            AppTheme {
                SettingsScreen(SettingsPage.TOUCH, allImported, KeyBindings(MemoryStore()), 0, "Built-in",
                    onPage = {}, onBack = {}, onChange = {}, onPickKey = { _, _ -> }, onResetKeys = {},
                    onChooseBios = {}, onBuiltInBios = {}, onEditLayout = { side, family -> edited += side to family }, importedSkins = everySkin)
            }
        }
        compose.onAllNodesWithText("This skin sets its own layout").assertCountEquals(8) // the GBA, Game Boy, NES and SNES rows
        compose.onAllNodesWithText("For Master System and SG-1000 games").assertCountEquals(2)
        compose.onAllNodesWithText("For Game Gear games").assertCountEquals(2)
        compose.onNodeWithText("Edit Master System upright layout").performScrollTo().performClick()
        compose.onNodeWithText("Edit Game Gear sideways layout").performScrollTo().performClick()
        assertEquals(listOf(false to "sms", true to "gg"), edited)
    }

    @Test
    fun eachConsoleFamilyHasItsOwnImportedSkinOnTheSkinAndTouchPages() {
        var changed = Settings()
        val edited = ArrayList<Pair<Boolean, String>>()
        val page = mutableStateOf(SettingsPage.SKIN)
        val skins = listOf(ImportedSkin(2, "Bumble", null, upright = true, sideways = true),
            ImportedSkin(3, "Pocket", null, upright = true, sideways = false, family = "gb"))
        compose.setContent {
            AppTheme {
                SettingsScreen(page.value, Settings(skinImportGb = 3), KeyBindings(MemoryStore()), 0, "Built-in",
                    onPage = {}, onBack = {}, onChange = { changed = it }, onPickKey = { _, _ -> }, onResetKeys = {},
                    onChooseBios = {}, onBuiltInBios = {}, onEditLayout = { side, family -> edited += side to family }, importedSkins = skins)
            }
        }
        compose.onNodeWithText("GBA").performScrollTo().assertIsDisplayed() // each imported tile carries its console mark
        compose.onNodeWithText("GB").performScrollTo().assertIsDisplayed()
        compose.onNodeWithText("Bumble").performScrollTo().performClick() // a GBA skin: the Game Boy choice stays
        assertEquals(Settings(skinImport = 2, skinImportGb = 3), changed)
        compose.onNodeWithText("Pocket").performScrollTo().performClick()
        assertEquals(Settings(skinImportGb = 3), changed)
        compose.onNodeWithText("Ice").performScrollTo().performClick() // a built-in skin: back from both
        assertEquals(Settings(skin = 1), changed)
        page.value = SettingsPage.TOUCH
        compose.onNodeWithText("GBA: Plain · Game Boy: Pocket · NES: Plain · SNES: Plain · Sega: Plain").assertIsDisplayed()
        for (row in listOf("Edit GBA upright layout", "Edit GBA sideways layout", "Edit Game Boy upright layout", "Edit Game Boy sideways layout")) {
            compose.onNodeWithText(row).performScrollTo().performClick()
        }
        assertEquals(listOf(false to "gba", true to "gba", true to "gb"), edited) // only the Game Boy skin's upright row is off
    }

    /** 19b: an imported NES skin carries the "NES" mark, is chosen for NES games only, and names itself on the Touch page. */
    @Test
    fun theSkinPageShowsTheChosenNesSkin() {
        var changed = Settings()
        val edited = ArrayList<Pair<Boolean, String>>()
        val page = mutableStateOf(SettingsPage.SKIN)
        val skins = listOf(ImportedSkin(2, "Bumble", null, upright = true, sideways = true),
            ImportedSkin(4, "Famous", null, upright = true, sideways = false, family = "nes"))
        compose.setContent {
            AppTheme {
                SettingsScreen(page.value, Settings(skin = 3, skinImportNes = 4), KeyBindings(MemoryStore()), 0, "Built-in",
                    onPage = {}, onBack = {}, onChange = { changed = it }, onPickKey = { _, _ -> }, onResetKeys = {},
                    onChooseBios = {}, onBuiltInBios = {}, onEditLayout = { side, family -> edited += side to family }, importedSkins = skins)
            }
        }
        compose.onNodeWithText("NES").performScrollTo().assertIsDisplayed() // the NES skin's console mark
        compose.onNodeWithText("Bumble").performScrollTo().performClick() // a GBA skin: the NES choice stays
        assertEquals(Settings(skin = 3, skinImport = 2, skinImportNes = 4), changed)
        page.value = SettingsPage.TOUCH
        compose.onNodeWithText("GBA: ${Skins.at(3).name} · Game Boy: ${Skins.at(3).name} · NES: Famous · SNES: ${Skins.at(3).name} · Sega: ${Skins.at(3).name}").performScrollTo().assertIsDisplayed()
        compose.onNodeWithText("Edit NES upright layout").performScrollTo().performClick() // the skin sets its own: off
        compose.onNodeWithText("Edit NES sideways layout").performScrollTo().performClick()
        assertEquals(listOf(true to "nes"), edited)
    }

    /** 21d: the same for an SNES skin. */
    @Test
    fun theSkinPageShowsTheChosenSnesSkin() {
        var changed = Settings()
        val edited = ArrayList<Pair<Boolean, String>>()
        val page = mutableStateOf(SettingsPage.SKIN)
        val skins = listOf(ImportedSkin(4, "Famous", null, upright = true, sideways = true, family = "nes"),
            ImportedSkin(5, "Super", null, upright = true, sideways = false, family = "snes"))
        compose.setContent {
            AppTheme {
                SettingsScreen(page.value, Settings(skin = 3, skinImportSnes = 5), KeyBindings(MemoryStore()), 0, "Built-in",
                    onPage = {}, onBack = {}, onChange = { changed = it }, onPickKey = { _, _ -> }, onResetKeys = {},
                    onChooseBios = {}, onBuiltInBios = {}, onEditLayout = { side, family -> edited += side to family }, importedSkins = skins)
            }
        }
        compose.onNodeWithText("SNES").performScrollTo().assertIsDisplayed() // the SNES skin's console mark
        compose.onNodeWithText("Super").performScrollTo().assertIsSelected()
        compose.onNodeWithText("Famous").performScrollTo().assertIsNotSelected().performClick() // the SNES choice stays
        assertEquals(Settings(skin = 3, skinImportNes = 4, skinImportSnes = 5), changed)
        page.value = SettingsPage.TOUCH
        val builtIn = Skins.at(3).name
        compose.onNodeWithText("GBA: $builtIn · Game Boy: $builtIn · NES: $builtIn · SNES: Super · Sega: $builtIn").performScrollTo().assertIsDisplayed()
        compose.onNodeWithText("Edit SNES upright layout").performScrollTo().performClick() // the skin sets its own: off
        compose.onNodeWithText("Edit SNES sideways layout").performScrollTo().performClick()
        assertEquals(listOf(true to "snes"), edited)
    }

    /** 19b: NES games have their own layout rows, which open the NES family's editor. */
    @Test
    fun theTouchPageHasAnNesLayoutRow() {
        val edited = ArrayList<Pair<Boolean, String>>()
        compose.setContent {
            AppTheme {
                SettingsScreen(SettingsPage.TOUCH, Settings(), KeyBindings(MemoryStore()), 0, "Built-in",
                    onPage = {}, onBack = {}, onChange = {}, onPickKey = { _, _ -> }, onResetKeys = {},
                    onChooseBios = {}, onBuiltInBios = {}, onEditLayout = { side, family -> edited += side to family })
            }
        }
        compose.onNodeWithText("Edit NES upright layout").performScrollTo().performClick()
        compose.onNodeWithText("Edit NES sideways layout").performScrollTo().performClick()
        assertEquals(listOf(false to "nes", true to "nes"), edited)
    }

    /** Review focus 2: the game screen's buttons follow the game's family at once (an NES edit, then a GBA game's own). */
    @Test
    fun theLayoutFollowsTheGamesFamily() {
        val console = mutableStateOf(Console.NES)
        var mask = 0
        val layouts = LayoutStore.Layouts().with(false, mapOf(LayoutItem.A to Place(0.85f, 0.45f)), "nes") // a free spot
        compose.setContent {
            AppTheme {
                GameScreen(controlsHidden = false, fastOn = false, onTouchMask = { mask = it }, onShowControls = {},
                    onDrawFailed = {}, layouts = layouts, console = console.value, buzz = false)
            }
        }
        val size = compose.onRoot().fetchSemanticsNode().size
        val density = InstrumentationRegistry.getInstrumentation().targetContext.resources.displayMetrics.density
        fun aOf(c: Console) = TouchLayout(size.width.toFloat(), size.height.toFloat(), density, false, layouts.of(false, c.family),
            console = c).buttons.first { it.bit == KeyMap.A }
        val nesA = aOf(Console.NES)
        val gbaA = aOf(Console.GBA)
        val plainNes = TouchLayout(size.width.toFloat(), size.height.toFloat(), density, false, console = Console.NES)
        assertEquals("nothing else of the NES layout there", 0, plainNes.buttonsAt(nesA.cx, nesA.cy))
        assertEquals(false, nesA.left <= gbaA.cx && gbaA.cx <= nesA.right && nesA.top <= gbaA.cy && gbaA.cy <= nesA.bottom)
        val at = compose.onRoot().fetchSemanticsNode().positionOnScreen
        val inst = InstrumentationRegistry.getInstrumentation()
        fun pressAt(x: Float, y: Float): Int { // real touches on the screen: they reach the buttons' own view
            val t = SystemClock.uptimeMillis()
            inst.sendPointerSync(MotionEvent.obtain(t, t, MotionEvent.ACTION_DOWN, at.x + x, at.y + y, 0))
            compose.waitForIdle()
            val held = mask
            inst.sendPointerSync(MotionEvent.obtain(t, t + 50, MotionEvent.ACTION_UP, at.x + x, at.y + y, 0))
            compose.waitForIdle()
            return held
        }
        assertEquals(KeyMap.A, pressAt(nesA.cx, nesA.cy) and KeyMap.A)
        assertEquals(0, pressAt(gbaA.cx, gbaA.cy) and KeyMap.A)
        console.value = Console.GBA
        compose.waitForIdle()
        assertEquals(KeyMap.A, pressAt(gbaA.cx, gbaA.cy) and KeyMap.A)
        assertEquals(0, pressAt(nesA.cx, nesA.cy) and KeyMap.A)
    }

    /** Review focus 2 (20b): a Master System game shows the sms layout, a Game Gear game the gg one, an NES game its own. */
    @Test
    fun theLayoutFollowsTheSegaGamesFamily() {
        val console = mutableStateOf(Console.SMS)
        var mask = 0
        val layouts = LayoutStore.Layouts().with(false, mapOf(LayoutItem.A to Place(0.85f, 0.45f)), "sms")
            .with(false, mapOf(LayoutItem.A to Place(0.5f, 0.52f)), "gg") // free spots
        compose.setContent {
            AppTheme {
                GameScreen(controlsHidden = false, fastOn = false, onTouchMask = { mask = it }, onShowControls = {},
                    onDrawFailed = {}, layouts = layouts, console = console.value, buzz = false)
            }
        }
        val size = compose.onRoot().fetchSemanticsNode().size
        val density = InstrumentationRegistry.getInstrumentation().targetContext.resources.displayMetrics.density
        fun layout(c: Console, edits: Map<LayoutItem, Place> = layouts.of(false, c.family)) =
            TouchLayout(size.width.toFloat(), size.height.toFloat(), density, false, edits, console = c)
        val smsA = layout(Console.SMS).buttons.first { it.bit == KeyMap.A }
        val ggA = layout(Console.GG).buttons.first { it.bit == KeyMap.A }
        val nesA = layout(Console.NES).buttons.first { it.bit == KeyMap.A }
        val own = mapOf(Console.SMS to smsA, Console.GG to ggA, Console.NES to nesA)
        for ((c, mine) in own) for (b in own.values - mine) {
            assertEquals("$c: nothing at another family's A", 0, layout(c).buttonsAt(b.cx, b.cy))
        }
        val at = compose.onRoot().fetchSemanticsNode().positionOnScreen
        val inst = InstrumentationRegistry.getInstrumentation()
        fun pressAt(b: TouchLayout.Button): Int { // real touches on the screen: they reach the buttons' own view
            val t = SystemClock.uptimeMillis()
            inst.sendPointerSync(MotionEvent.obtain(t, t, MotionEvent.ACTION_DOWN, at.x + b.cx, at.y + b.cy, 0))
            compose.waitForIdle()
            val held = mask
            inst.sendPointerSync(MotionEvent.obtain(t, t + 50, MotionEvent.ACTION_UP, at.x + b.cx, at.y + b.cy, 0))
            compose.waitForIdle()
            return held and KeyMap.A
        }
        assertEquals(listOf(KeyMap.A, 0, 0), listOf(smsA, ggA, nesA).map(::pressAt))
        console.value = Console.GG
        compose.waitForIdle()
        assertEquals(listOf(0, KeyMap.A, 0), listOf(smsA, ggA, nesA).map(::pressAt))
        console.value = Console.NES
        compose.waitForIdle()
        assertEquals(listOf(0, 0, KeyMap.A), listOf(smsA, ggA, nesA).map(::pressAt))
    }

    /** 21d: SNES games have their own layout rows, which open the SNES family's editor. */
    @Test
    fun theTouchPageHasAnSnesLayoutRow() {
        val edited = ArrayList<Pair<Boolean, String>>()
        compose.setContent {
            AppTheme {
                SettingsScreen(SettingsPage.TOUCH, Settings(), KeyBindings(MemoryStore()), 0, "Built-in",
                    onPage = {}, onBack = {}, onChange = {}, onPickKey = { _, _ -> }, onResetKeys = {},
                    onChooseBios = {}, onBuiltInBios = {}, onEditLayout = { side, family -> edited += side to family })
            }
        }
        compose.onAllNodesWithText("For SNES games").assertCountEquals(2)
        compose.onNodeWithText("Edit SNES upright layout").performScrollTo().performClick()
        compose.onNodeWithText("Edit SNES sideways layout").performScrollTo().performClick()
        assertEquals(listOf(false to "snes", true to "snes"), edited)
    }

    /** 21d, review focus 3: an SNES game shows its layout's edited X; an NES game then its own layout, without one. */
    @Test
    fun theLayoutFollowsTheSnesGamesFamily() {
        val console = mutableStateOf(Console.SNES)
        var mask = 0
        val layouts = LayoutStore.Layouts().with(false, mapOf(LayoutItem.X to Place(0.5f, 0.52f)), "snes") // a free spot
        compose.setContent {
            AppTheme {
                GameScreen(controlsHidden = false, fastOn = false, onTouchMask = { mask = it }, onShowControls = {},
                    onDrawFailed = {}, layouts = layouts, console = console.value, buzz = false)
            }
        }
        val size = compose.onRoot().fetchSemanticsNode().size
        val density = InstrumentationRegistry.getInstrumentation().targetContext.resources.displayMetrics.density
        fun layout(c: Console, edits: Map<LayoutItem, Place>) =
            TouchLayout(size.width.toFloat(), size.height.toFloat(), density, false, edits, console = c)
        val x = layout(Console.SNES, layouts.of(false, "snes")).buttons.first { it.bit == KeyMap.X }
        val plainX = layout(Console.SNES, emptyMap()).buttons.first { it.bit == KeyMap.X }
        val nesA = layout(Console.NES, emptyMap()).buttons.first { it.bit == KeyMap.A }
        val at = compose.onRoot().fetchSemanticsNode().positionOnScreen
        val inst = InstrumentationRegistry.getInstrumentation()
        fun pressAt(b: TouchLayout.Button): Int { // real touches on the screen: they reach the buttons' own view
            val t = SystemClock.uptimeMillis()
            inst.sendPointerSync(MotionEvent.obtain(t, t, MotionEvent.ACTION_DOWN, at.x + b.cx, at.y + b.cy, 0))
            compose.waitForIdle()
            val held = mask
            inst.sendPointerSync(MotionEvent.obtain(t, t + 50, MotionEvent.ACTION_UP, at.x + b.cx, at.y + b.cy, 0))
            compose.waitForIdle()
            return held
        }
        assertEquals(KeyMap.X, pressAt(x))
        assertEquals("moved away", 0, pressAt(plainX) and KeyMap.X)
        console.value = Console.NES
        compose.waitForIdle()
        assertEquals(KeyMap.A, pressAt(nesA))
        assertEquals(0, pressAt(x))
    }

    /** 20b: the Master System and Game Gear families have their own layout rows. */
    @Test
    fun theTouchPageHasSegaLayoutRows() {
        val edited = ArrayList<Pair<Boolean, String>>()
        compose.setContent {
            AppTheme {
                SettingsScreen(SettingsPage.TOUCH, Settings(), KeyBindings(MemoryStore()), 0, "Built-in",
                    onPage = {}, onBack = {}, onChange = {}, onPickKey = { _, _ -> }, onResetKeys = {},
                    onChooseBios = {}, onBuiltInBios = {}, onEditLayout = { side, family -> edited += side to family })
            }
        }
        compose.onNodeWithText("Edit Master System upright layout").performScrollTo().performClick()
        compose.onNodeWithText("Edit Master System sideways layout").performScrollTo().performClick()
        compose.onNodeWithText("Edit Game Gear upright layout").performScrollTo().performClick()
        compose.onNodeWithText("Edit Game Gear sideways layout").performScrollTo().performClick()
        assertEquals(listOf(false to "sms", true to "sms", false to "gg", true to "gg"), edited)
        compose.onAllNodesWithText("For Master System and SG-1000 games").onFirst().assertExists()
        compose.onAllNodesWithText("For Game Gear games").onFirst().assertExists()
    }

    @Test
    fun theLoadPageOffersTheQuickSlotFirstAndTheSavePageDoesNot() {
        val dir = File(InstrumentationRegistry.getInstrumentation().targetContext.cacheDir, "quickslot").apply { deleteRecursively() }
        val states = States(dir, "game")
        states.dir.mkdirs()
        states.state(States.QUICK).writeText("q")
        states.state(2).writeText("s")
        var picked = -1
        val saving = mutableStateOf(false)
        compose.setContent { AppTheme { SlotGrid(saving.value, states, 0, onPick = { picked = it }, onBack = {}) } }
        compose.onNodeWithContentDescription("Slot 2").assertIsDisplayed()
        compose.onNodeWithContentDescription("Quick").performClick()
        assertEquals(States.QUICK, picked)
        saving.value = true
        compose.onNodeWithContentDescription("Quick").assertDoesNotExist()
        compose.onNodeWithContentDescription("Slot 10").performScrollTo().assertIsDisplayed()
    }

    @Test
    fun theCheatPanelImportsAFileAndRemovesAllAfterAQuestion() {
        var imported = false
        var removed = 0
        val list = mutableStateOf(listOf(Cheat("A", 0, "0200A000:63", false), Cheat("B", 0, "0200A001:01", true)))
        compose.setContent {
            AppTheme {
                CheatPanel("Sun Quest", list.value, onToggle = { _, _ -> }, onEdit = {}, onAdd = {}, onBack = {},
                    onImport = { imported = true }, onRemoveAll = { removed++ })
            }
        }
        compose.onNodeWithText("Import cheat file").performClick()
        assertEquals(true, imported)
        compose.onNodeWithText("Remove all").performClick()
        compose.onNodeWithText("Remove all 2 cheats?").assertIsDisplayed()
        compose.onNodeWithText("Cancel").performClick()
        assertEquals(0, removed)
        compose.onNodeWithText("Remove all").performClick()
        compose.onNodeWithText("Remove").performClick()
        assertEquals(1, removed)
        list.value = list.value.take(1)
        compose.onNodeWithText("Remove all").performClick()
        compose.onNodeWithText("Remove the 1 cheat?").assertIsDisplayed()
        compose.onNodeWithText("Cancel").performClick()
        list.value = emptyList()
        compose.onNodeWithText("Remove all").assertDoesNotExist()
        compose.onNodeWithText("Import cheat file").assertIsDisplayed()
    }

    @Test
    fun smallCardsShowTheirBoxAndTheContinueCardDoesNot() {
        val box = Bitmap.createBitmap(40, 40, Bitmap.Config.ARGB_8888)
        val rows = listOf(GameEntry("a", "u:a", "Sun Quest", "aaaaaaaa", lastPlayed = 5), GameEntry("b", "u:b", "Micro Party", "bbbbbbbb"),
            GameEntry("c", "u:c", "Homebrew", "cccccccc"))
        compose.setContent {
            AppTheme {
                LibraryScreen(rows, "GBA", scanning = false, message = null, refresh = 0, picture = { null },
                    box = { g -> if (g.key == "c") null else box }, onPlay = {}, onHold = {}, onOpenGame = {},
                    onChangeFolder = {}, onSettings = {})
            }
        }
        compose.onNodeWithText("Micro Party").assertIsDisplayed()
        compose.onAllNodesWithContentDescription("Box art").assertCountEquals(1) // Micro Party only
    }

    @Test
    fun theHoldMenuOffersChooseBoxArtAndRemoveOnlyWithABox() {
        var chosen = 0
        var removed = 0
        val hasBox = mutableStateOf(false)
        compose.setContent {
            AppTheme {
                GameHoldMenu(GameEntry("a", "u:a", "Sun Quest"), onStartFresh = {}, onImport = {}, onExport = {},
                    onGameSettings = {}, onRemove = null, onClose = {}, hasBox = hasBox.value,
                    onChooseBox = { chosen++ }, onRemoveBox = { removed++ })
            }
        }
        compose.onNodeWithText("Remove box art").assertDoesNotExist()
        compose.onNodeWithText("Choose box art").performClick()
        assertEquals(1, chosen)
        hasBox.value = true
        compose.onNodeWithText("Remove box art").performClick()
        assertEquals(1, removed)
    }

    @Test
    fun aPatchCartridgeSaysItIsAPatch() {
        val game = GameEntry("g", "u:g", "Sun Quest", "aaaaaaaa", console = Console.GBA)
        val patch = GameEntry("p", "u:p", "Sun Quest Plus", patch = PatchKind.IPS, original = "aaaaaaaa")
        val played = patch.copy(key = "q", name = "Sun Quest Redux", console = Console.GBC, lastPlayed = 1)
        compose.setContent {
            AppTheme {
                LibraryScreen(listOf(played, game, patch), "GBA", scanning = false, message = null, refresh = 0,
                    picture = { null }, onPlay = {}, onHold = {}, onOpenGame = {}, onChangeFolder = {}, onSettings = {})
            }
        }
        compose.onNodeWithText("IPS patch · Never played").assertIsDisplayed() // before the first opening: no console yet
        compose.onNodeWithText("GBC · IPS patch", substring = true).assertIsDisplayed() // the seated one
        compose.onNodeWithText("GBA · Never played").assertIsDisplayed() // a plain game as before
    }

    /** 20b: "SG-1000" is the longest mark; with large text the line wraps rather than losing the day. */
    @Test
    fun anSg1000CartsDayIsNotCutOffWithLargeText() {
        val seated = GameEntry("s", "u:s", "Sky Dig", lastPlayed = 2000)
        val game = GameEntry("g", "u:g", "Moon Dig", console = Console.SG, lastPlayed = 1000)
        compose.setContent {
            val density = androidx.compose.ui.platform.LocalDensity.current.density
            androidx.compose.runtime.CompositionLocalProvider(
                androidx.compose.ui.platform.LocalDensity provides androidx.compose.ui.unit.Density(density, 1.3f)) {
                AppTheme {
                    LibraryScreen(listOf(seated, game), "Games", scanning = false, message = null, refresh = 0,
                        picture = { null }, onPlay = {}, onHold = {}, onOpenGame = {}, onChangeFolder = {}, onSettings = {})
                }
            }
        }
        val layouts = mutableListOf<androidx.compose.ui.text.TextLayoutResult>()
        compose.onNodeWithText("SG-1000 · ", substring = true, useUnmergedTree = true) // the line alone, not the whole card
            .performSemanticsAction(androidx.compose.ui.semantics.SemanticsActions.GetTextLayoutResult) { it(layouts) }
        val line = layouts.single()
        assertEquals("the line is cut off: ${line.layoutInput.text}", false, line.hasVisualOverflow)
    }

    /** The longest line there is, a patch from outside the folder, is not cut either. */
    @Test
    fun aCartsLineIsNeverCutOffWithLargeText() {
        val seated = GameEntry("s", "u:s", "Sky Dig", lastPlayed = 2_000_000_000)
        val game = GameEntry("g", "u:g", "Moon Dig", console = Console.SG, patch = PatchKind.IPS, lastPlayed = 1_000_000_000, outside = true)
        compose.setContent {
            val density = androidx.compose.ui.platform.LocalDensity.current.density
            androidx.compose.runtime.CompositionLocalProvider(
                androidx.compose.ui.platform.LocalDensity provides androidx.compose.ui.unit.Density(density, 1.3f)) {
                AppTheme {
                    LibraryScreen(listOf(seated, game), "Games", scanning = false, message = null, refresh = 0,
                        picture = { null }, onPlay = {}, onHold = {}, onOpenGame = {}, onChangeFolder = {}, onSettings = {})
                }
            }
        }
        val layouts = mutableListOf<androidx.compose.ui.text.TextLayoutResult>()
        compose.onNodeWithText("outside the folder", substring = true, useUnmergedTree = true)
            .performSemanticsAction(androidx.compose.ui.semantics.SemanticsActions.GetTextLayoutResult) { it(layouts) }
        val line = layouts.single()
        assertEquals("the line is cut off: ${line.layoutInput.text}", false, line.hasVisualOverflow)
    }

    @Test
    fun aCartridgeWithoutItsOriginalSaysSo() {
        val pick = GameEntry("p", "u:p", "Hack One", patch = PatchKind.IPS)
        val missing = GameEntry("m", "u:m", "Hack Two", patch = PatchKind.UPS, original = "12345678")
        compose.setContent {
            AppTheme {
                LibraryScreen(listOf(pick, missing), "GBA", scanning = false, message = null, refresh = 0,
                    picture = { null }, onPlay = {}, onHold = {}, onOpenGame = {}, onChangeFolder = {}, onSettings = {})
            }
        }
        compose.onNodeWithText("IPS patch · Pick the original game").assertExists()
        compose.onNodeWithText("UPS patch · Original game missing").assertExists()
    }

    @Test
    fun thePickListHoldsOnlyPlainGames() {
        val games = listOf(GameEntry("b", "u:b", "Micro Party", console = Console.GB), GameEntry("a", "u:a", "Sun Quest"),
            GameEntry("p", "u:p", "Sun Quest Plus", patch = PatchKind.BPS, original = "aaaaaaaa"))
        var picked: GameEntry? = null
        var files = 0
        val missing = mutableStateOf(false)
        compose.setContent {
            AppTheme {
                PickOriginalDialog(missing.value, PatchMatch.choices(games), onPick = { picked = it }, onPickFile = { files++ },
                    onCancel = {})
            }
        }
        compose.onNodeWithText("Which game is this patch for?").assertIsDisplayed()
        compose.onNodeWithText("Micro Party").assertIsDisplayed()
        compose.onNodeWithText("Sun Quest Plus").assertDoesNotExist()
        compose.onNodeWithText("Sun Quest").performClick()
        assertEquals(games[1], picked)
        compose.onNodeWithText("Pick a file").performClick()
        assertEquals(1, files)
        missing.value = true
        compose.onNodeWithText("The original game is missing").assertIsDisplayed()
    }

    @Test
    fun aPlainGamesSheetOffersPlayWithAPatch() {
        var withPatch = 0
        compose.setContent {
            AppTheme {
                GameHoldMenu(GameEntry("a", "u:a", "Sun Quest"), onStartFresh = {}, onImport = {}, onExport = {},
                    onGameSettings = {}, onRemove = null, onClose = {}, onPlayWithPatch = { withPatch++ })
            }
        }
        compose.onNodeWithText("Play with a patch").performClick()
        assertEquals(1, withPatch)
    }

    /** 19b: an NES game's Game settings are its TV system, Auto showing what was found. */
    @Test
    fun anNesGamesSettingsShowTheTvSystem() {
        var changed: GameSettings.Game? = null
        compose.setContent {
            AppTheme {
                GameSettingsDialog("Demo (Europe)", GameSettings.Game(), null, onChange = { changed = it }, onDone = {},
                    console = Console.NES, detectedTv = GameSettings.TV_PAL)
            }
        }
        compose.onNodeWithText("TV system").assertIsDisplayed()
        compose.onNodeWithText("Auto").assertIsDisplayed()
        compose.onNodeWithText("Auto chose 50 Hz the last time", substring = true).assertIsDisplayed()
        compose.onNodeWithText("Save type").assertDoesNotExist()
        compose.onNodeWithText("Colours").assertDoesNotExist()
        compose.onNodeWithText("60 Hz").performClick()
        assertEquals(GameSettings.TV_NTSC, changed?.tv)
    }

    /** 20b: a Master System game's Game settings are the NES's TV system row. */
    @Test
    fun aMasterSystemGamesSettingsShowTheTvSystem() {
        var changed: GameSettings.Game? = null
        compose.setContent {
            AppTheme {
                GameSettingsDialog("Demo (Europe)", GameSettings.Game(), null, onChange = { changed = it }, onDone = {},
                    console = Console.SMS, detectedTv = GameSettings.TV_PAL)
            }
        }
        compose.onNodeWithText("TV system").assertIsDisplayed()
        compose.onNodeWithText("Auto").assertIsDisplayed()
        compose.onNodeWithText("Auto chose 50 Hz the last time", substring = true).assertIsDisplayed()
        compose.onNodeWithText("Save type").assertDoesNotExist()
        compose.onNodeWithText("60 Hz").performClick()
        assertEquals(GameSettings.TV_NTSC, changed?.tv)
    }

    /** 21d: an SNES game's too. */
    @Test
    fun anSnesGamesSettingsShowTheTvSystem() {
        var changed: GameSettings.Game? = null
        compose.setContent {
            AppTheme {
                GameSettingsDialog("Super Demo", GameSettings.Game(), null, onChange = { changed = it }, onDone = {},
                    console = Console.SNES, detectedTv = GameSettings.TV_NTSC)
            }
        }
        for (text in listOf("TV system", "Auto", "60 Hz", "50 Hz")) compose.onNodeWithText(text).assertIsDisplayed()
        compose.onNodeWithText("Auto chose 60 Hz the last time", substring = true).assertIsDisplayed()
        compose.onNodeWithText("Save type").assertDoesNotExist()
        compose.onNodeWithText("50 Hz").performClick()
        assertEquals(GameSettings.TV_PAL, changed?.tv)
    }

    /** 21d: the settings of an IPS patch for an SNES game also say which kind of file the patch was made for. */
    @Test
    fun anSnesIpsPatchsSettingsShowWhatItWasMadeFor() {
        val hack = GameEntry("h", "content://h", "Super Hack", id = "0badf00d", console = Console.SNES, patch = PatchKind.IPS)
        val picked = mutableListOf<Int>()
        compose.setContent {
            AppTheme {
                GameSettingsDialog("Super Hack", GameSettings.Game(), null, onChange = {}, onDone = {}, console = Console.SNES,
                    patch = hack, madeAuto = Patch.MADE_HEADERED, onMade = { picked += it })
            }
        }
        compose.onNodeWithText("TV system").assertIsDisplayed()
        compose.onNodeWithText("Auto chose a file with a header", substring = true).assertIsDisplayed()
        compose.onNodeWithText("Patch made for").performClick()
        compose.onNodeWithText("A file with a header").assertIsDisplayed()
        compose.onNodeWithText("A file without a header").performClick()
        assertEquals(listOf(Patch.MADE_BARE), picked)
        compose.onNodeWithText("A file with a header").assertDoesNotExist() // the list of choices is closed
    }

    @Test
    fun otherPatchesHaveNoSuchRow() {
        val patch = GameEntry("h", "content://h", "Hack", id = "0badf00d")
        var shown by mutableStateOf(patch.copy(console = Console.SNES, patch = PatchKind.UPS))
        compose.setContent {
            AppTheme {
                GameSettingsDialog("Hack", GameSettings.Game(), null, onChange = {}, onDone = {}, console = shown.console!!, patch = shown)
            }
        }
        for (p in listOf(shown, patch.copy(console = Console.SNES), patch.copy(console = Console.NES, patch = PatchKind.IPS),
                patch.copy(console = Console.GBA, patch = PatchKind.IPS))) {
            shown = p
            compose.onNodeWithText("Game settings").assertIsDisplayed()
            compose.onNodeWithText("Patch made for").assertDoesNotExist()
        }
    }

    @Test
    fun aGbaGamesSettingsAreAsBefore() {
        compose.setContent {
            AppTheme {
                GameSettingsDialog("Sun Quest", GameSettings.Game(), null, onChange = {}, onDone = {})
            }
        }
        compose.onNodeWithText("Save type").assertIsDisplayed()
        compose.onNodeWithText("TV system").assertDoesNotExist()
    }

    /** With large text or sideways the dialog is taller than the screen: what is in it scrolls. */
    @Test
    fun everyConsolesGameSettingsScroll() {
        var console by mutableStateOf(Console.GBA)
        compose.setContent {
            AppTheme {
                GameSettingsDialog("Sun Quest", GameSettings.Game(), null, onChange = {}, onDone = {}, console = console)
            }
        }
        for (c in listOf(Console.GBA, Console.GB, Console.SNES)) {
            console = c
            compose.onNodeWithText("Used the next time this game opens.", substring = true).performScrollTo() // fails where nothing scrolls
        }
    }

    @Test
    fun anNesGamesSheetOffersGameSettings() {
        var opened = 0
        compose.setContent {
            AppTheme {
                GameHoldMenu(GameEntry("n", "u:n", "Demo", console = Console.NES), onStartFresh = {}, onImport = {},
                    onExport = {}, onGameSettings = { opened++ }, onRemove = null, onClose = {}, onPlayWithPatch = {})
            }
        }
        compose.onNodeWithText("Game settings").performClick()
        assertEquals(1, opened)
    }

    /** 20b: Game settings only where there is something to set (an SMS game's TV system; nothing for GG, SG, GBC). */
    @Test
    fun theGameSheetOffersSettingsOnlyWhereThereAreSome() {
        var console by mutableStateOf(Console.SMS)
        compose.setContent {
            AppTheme {
                GameHoldMenu(GameEntry("s", "u:s", "Demo", console = console), onStartFresh = {}, onImport = {},
                    onExport = {}, onGameSettings = {}, onRemove = null, onClose = {}, onPlayWithPatch = {})
            }
        }
        compose.onNodeWithText("Game settings").assertExists()
        for (c in listOf(Console.GG, Console.SG, Console.GBC)) {
            console = c
            compose.waitForIdle()
            compose.onNodeWithText("Game settings").assertDoesNotExist()
        }
    }

    /** A patch not opened yet has no console of its own: its sheet goes by the original's. */
    @Test
    fun anUnopenedPatchsSheetGoesByItsOriginalsConsole() {
        val patch = GameEntry("p", "u:p", "Colour Plus", patch = PatchKind.UPS, original = "aaaaaaaa")
        var console by mutableStateOf(Console.SNES)
        compose.setContent {
            AppTheme {
                GameHoldMenu(patch, onStartFresh = {}, onImport = {}, onExport = {}, onGameSettings = {}, onRemove = null, onClose = {},
                    console = console)
            }
        }
        compose.onNodeWithText("Game settings").assertExists()
        for (c in listOf(Console.GBC, Console.GG, Console.SG)) {
            console = c
            compose.waitForIdle()
            compose.onNodeWithText("Game settings").assertDoesNotExist()
        }
    }

    @Test
    fun anSnesGamesSheetOffersGameSettings() {
        compose.setContent {
            AppTheme {
                GameHoldMenu(GameEntry("s", "u:s", "Super Demo", console = Console.SNES), onStartFresh = {}, onImport = {},
                    onExport = {}, onGameSettings = {}, onRemove = null, onClose = {}, onPlayWithPatch = {})
            }
        }
        compose.onNodeWithText("Game settings").assertExists()
    }

    @Test
    fun theEmptyFolderNamesEveryGameEnding() {
        compose.setContent {
            AppTheme {
                LibraryScreen(emptyList(), "Games", scanning = false, message = null, refresh = 0, picture = { null },
                    onPlay = {}, onHold = {}, onOpenGame = {}, onChangeFolder = {}, onSettings = {})
            }
        }
        for (e in RomFile.GAME_ENDINGS + ".zip") compose.onNodeWithText("Put .gba", substring = true).assert(hasText("$e ", substring = true)
            .or(hasText("$e,", substring = true)))
    }

    @Test
    fun aPatchsSheetDoesNot() {
        compose.setContent {
            AppTheme {
                GameHoldMenu(GameEntry("p", "u:p", "Sun Quest Plus", patch = PatchKind.IPS), onStartFresh = {}, onImport = {},
                    onExport = {}, onGameSettings = {}, onRemove = null, onClose = {}, onPlayWithPatch = {})
            }
        }
        compose.onNodeWithText("Start fresh (from the title screen)").assertIsDisplayed()
        compose.onNodeWithText("Play with a patch").assertDoesNotExist()
    }

    @Test
    fun theDownloadBoxArtSwitchIsOnTheMainSettingsPage() {
        var changed = Settings()
        compose.setContent {
            AppTheme {
                SettingsScreen(SettingsPage.MAIN, Settings(), KeyBindings(MemoryStore()), 0, "Built-in",
                    onPage = {}, onBack = {}, onChange = { changed = it }, onPickKey = { _, _ -> }, onResetKeys = {},
                    onChooseBios = {}, onBuiltInBios = {})
            }
        }
        compose.onNodeWithText("Download box art").performScrollTo().performClick()
        assertEquals(false, changed.boxArt)
    }

    @Test
    fun findCheatsOnlineShowsLookingTheFilesOrAMessage() {
        var asked = 0
        var picked = ""
        val state = mutableStateOf<OnlineCheats?>(null)
        compose.setContent {
            AppTheme {
                CheatPanel("Sun Quest", emptyList(), onToggle = { _, _ -> }, onEdit = {}, onAdd = {}, onBack = {},
                    onFindOnline = { asked++ })
                state.value?.let { OnlineCheatsDialog(it, onPick = { f -> picked = f }, onClose = { state.value = null }) }
            }
        }
        compose.onNodeWithText("Find cheats online").performClick()
        assertEquals(1, asked)
        state.value = OnlineCheats.Looking
        compose.onNodeWithText("Looking for cheat files").assertIsDisplayed()
        state.value = OnlineCheats.Found(listOf("Code Breaker" to "Sun Quest (USA) (Code Breaker).cht", "GameShark" to "g.cht"))
        compose.onNodeWithText("Code Breaker").performClick()
        assertEquals("Sun Quest (USA) (Code Breaker).cht", picked)
        state.value = OnlineCheats.Message(CheatSources.NONE_FOUND)
        compose.onNodeWithText("No cheat files found for this game.").assertIsDisplayed()
        compose.onNodeWithText("Close").performClick()
        compose.onNodeWithText("Cheats online").assertDoesNotExist()
    }

    @Test
    fun theBackupPageBacksUpRestoresUndoesAndSetsAutomatic() {
        val did = mutableListOf<String>()
        compose.setContent {
            AppTheme {
                SettingsScreen(SettingsPage.BACKUP, Settings(), KeyBindings(MemoryStore()), 0, "Built-in",
                    onPage = {}, onBack = {}, onChange = {}, onPickKey = { _, _ -> }, onResetKeys = {},
                    onChooseBios = {}, onBuiltInBios = {},
                    backup = BackupStatus(auto = true, folderName = "Backups", canUndo = true),
                    onBackUp = { did += "backup" }, onRestore = { did += "restore" }, onUndoRestore = { did += "undo" },
                    onAutoBackup = { did += "auto $it" }, onChangeFolder = { did += "folder" })
            }
        }
        compose.onNodeWithText("Back up now").performClick()
        compose.onNodeWithText("Restore from backup").performClick()
        compose.onNodeWithText("Undo restore").performClick()
        compose.onNodeWithText("Automatic backup").performScrollTo().performClick()
        compose.onNodeWithText("Backups").performScrollTo().assertIsDisplayed()
        compose.onNodeWithText("Change folder").performScrollTo().performClick()
        assertEquals(listOf("backup", "restore", "undo", "auto false", "folder"), did)
    }

    @Test
    fun duringAGameTheBackupButtonsAreOff() {
        compose.setContent {
            AppTheme {
                SettingsScreen(SettingsPage.BACKUP, Settings(), KeyBindings(MemoryStore()), 0, "Built-in",
                    onPage = {}, onBack = {}, onChange = {}, onPickKey = { _, _ -> }, onResetKeys = {},
                    onChooseBios = {}, onBuiltInBios = {}, backup = BackupStatus(inGame = true, canUndo = true))
            }
        }
        compose.onNodeWithText("Quit the game to back up or restore.").assertIsDisplayed()
        compose.onNodeWithText("Back up now").assertIsNotEnabled()
        compose.onNodeWithText("Restore from backup").assertIsNotEnabled()
        compose.onNodeWithText("Undo restore").assertIsNotEnabled()
    }

    @Test
    fun theRestoreQuestionRestoresOrCancels() {
        var restored = 0
        var cancelled = 0
        compose.setContent {
            AppTheme { RestoreDialog("Made on Pixel 9, today: 1 game.", onRestore = { restored++ }, onCancel = { cancelled++ }) }
        }
        compose.onNodeWithText("Restore this backup?").assertIsDisplayed()
        compose.onNodeWithText("Made on Pixel 9, today: 1 game.").assertIsDisplayed()
        compose.onNodeWithText("Restore").performClick()
        compose.onNodeWithText("Cancel").performClick()
        assertEquals(1, restored)
        assertEquals(1, cancelled)
    }

    @Test
    fun theThemeFollowsDarkModeAndTheSkinsAccent() {
        val dark = mutableStateOf(false)
        val seed = mutableStateOf(AccentColors.DEFAULT_SEED)
        var background = Color.Unspecified
        var primary = Color.Unspecified
        compose.setContent {
            AppTheme(dark = dark.value, accentSeed = seed.value) {
                background = MaterialTheme.colorScheme.background
                primary = MaterialTheme.colorScheme.primary
            }
        }
        compose.waitForIdle()
        assertEquals(Color(Palette.LIGHT.plastic), background)
        assertEquals(Color(AccentColors.light(AccentColors.DEFAULT_SEED).color), primary)
        dark.value = true
        seed.value = AccentColors.seedFor("orange")
        compose.waitForIdle()
        assertEquals(Color(Palette.DARK.plastic), background)
        assertEquals(Color(AccentColors.dark(AccentColors.seedFor("orange")).color), primary)
    }

    @Test
    fun theFirstStartShowsAnEmptySlotAndItsButtons() {
        var chose = 0
        var opened = 0
        var settings = 0
        compose.setContent {
            AppTheme { FirstStartScreen(false, null, onChooseFolder = { chose++ }, onOpenGame = { opened++ }, onSettings = { settings++ }) }
        }
        // The gear must be reachable before a folder is chosen (16: a new DreamBoy restores a backup from Settings).
        compose.onNodeWithContentDescription("Settings").performClick()
        assertEquals(1, settings)
        compose.onNodeWithText("No cartridge").assertIsDisplayed()
        compose.onNodeWithText("Choose games folder").performClick()
        compose.onNodeWithText("Open one game").performClick()
        assertEquals(1, chose)
        assertEquals(1, opened)
    }

    @Test
    fun withNothingPlayedTheSlotIsEmptyAndACartridgePlaysAfterGoingIn() {
        var played: GameEntry? = null
        val game = GameEntry("c", "u", "Micro Party")
        compose.setContent {
            AppTheme {
                LibraryScreen(listOf(game), "GBA", scanning = false, message = null, refresh = 0, picture = { null },
                    onPlay = { played = it }, onHold = {}, onOpenGame = {}, onChangeFolder = {}, onSettings = {})
            }
        }
        compose.onNodeWithText("Pick a game below to start").assertIsDisplayed()
        compose.onNodeWithTag("game").performClick()
        compose.waitForIdle()
        assertEquals(game, played)
    }

    @Test
    fun anEmptyFolderShowsAnEmptySlotAndChangeFolder() {
        var changed = 0
        compose.setContent {
            AppTheme {
                LibraryScreen(emptyList(), "GBA", scanning = false, message = null, refresh = 0, picture = { null },
                    onPlay = {}, onHold = {}, onOpenGame = {}, onChangeFolder = { changed++ }, onSettings = {})
            }
        }
        compose.onNodeWithText("No games in GBA yet").assertIsDisplayed()
        compose.onNodeWithText("Change folder").performClick()
        assertEquals(1, changed)
    }

    @Test
    fun thePauseMenuHasALeaderboardsRowOnlyForAGameWithBoards() {
        var opened = false
        compose.setContent {
            AppTheme {
                GameMenu("Sun Quest", 4, onFastSpeed = {}, onResume = {}, onSave = {}, onLoad = {}, onCheats = {}, onSettings = {},
                    onRestart = {}, onQuit = {}, onLeaderboards = { opened = true })
            }
        }
        compose.onNodeWithText("Leaderboards").performClick()
        assertEquals(true, opened)
    }

    @Test
    fun thePauseMenuHasScreenshot() { // every game, hardcore too: a screenshot changes nothing in the game
        var taken = 0
        compose.setContent {
            AppTheme {
                GameMenu("Sun Quest", 4, onFastSpeed = {}, onResume = {}, onSave = {}, onLoad = {}, onCheats = {}, onSettings = {},
                    onRestart = {}, onQuit = {}, locked = true, onScreenshot = { taken++ })
            }
        }
        compose.onNodeWithText("Screenshot").performScrollTo().performClick()
        assertEquals(1, taken)
    }

    @Test
    fun theLeaderboardsPageListsBoardsThenAScoreTableWithTheUsersRowMarked() {
        val open = mutableStateOf<RaBoard?>(null)
        val boards = listOf(RaBoard(11, true, "Sprint", "Finish fast"), RaBoard(12, false, "Survival", "Last long"))
        val rows = (1..10).map { RaEntry(it, false, false, "Player$it", "0:0$it.00".take(7)) } +
            RaEntry(17, true, true, "Tester", "0:12.00")
        compose.setContent {
            AppTheme {
                LeaderboardsPanel("Demo Set", boards, hardcore = false, open = open.value,
                    scores = if (open.value == null) null else BoardScores.Loaded(rows, 30, true),
                    onOpen = { open.value = it }, onRetry = {}, onBack = { open.value = null })
            }
        }
        compose.onNodeWithText("Scores are only sent in Hardcore mode").assertIsDisplayed()
        compose.onNodeWithText("Sprint").performClick()
        compose.onNodeWithText(keepTogether("30 players")).assertIsDisplayed() // shown with a no-break space
        compose.onNodeWithContentDescription("You: rank 17, Tester, 0:12.00").performScrollTo().assertIsDisplayed()
        compose.onNodeWithContentDescription("Ranks 11 to 16 not shown").assertExists()
    }

    @Test
    fun aBoardThatFailedOffersTryAgainAndAnEmptyOneSaysNoScoresYet() {
        var tries = 0
        val scores = mutableStateOf<BoardScores>(BoardScores.Failed("Couldn't load scores — no connection"))
        val board = RaBoard(12, false, "Survival", "Last long")
        compose.setContent {
            AppTheme {
                LeaderboardsPanel("Demo Set", listOf(board), hardcore = true, open = board, scores = scores.value,
                    onOpen = {}, onRetry = { tries++ }, onBack = {})
            }
        }
        compose.onNodeWithText("Couldn't load scores — no connection").assertIsDisplayed()
        compose.onNodeWithText("Try again").performClick()
        assertEquals(1, tries)
        scores.value = BoardScores.Loaded(emptyList(), 0, false)
        compose.onNodeWithText("No scores yet").assertIsDisplayed()
    }
}
