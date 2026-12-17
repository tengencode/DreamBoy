package com.tengen.gbaemu

import android.os.SystemClock
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import org.junit.After
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import java.io.File
import java.nio.ByteBuffer
import kotlin.math.abs

/**
 * Master System, Game Gear and SG-1000 games in the app's native layer (milestone 20b), with the project's own demo
 * ROMs (tools/build_sms_test_roms.py) and an SG-1000 ROM made here.
 */
@RunWith(AndroidJUnit4::class)
class SegaDeviceTest {
    private lateinit var dir: File

    @Before
    fun freshFolder() {
        dir = File(InstrumentationRegistry.getInstrumentation().targetContext.filesDir, "test_sega")
        dir.deleteRecursively()
        dir.mkdirs()
    }

    @After
    fun stopSession() {
        NativeBridge.stop()
        NativeBridge.setGameName(null)
        NativeBridge.setGameOverrides(-1, -1, -1)
    }

    private fun sms() = TestRoms.rom("../own_roms/sms_demo.sms")
    private fun gg() = TestRoms.rom("../own_roms/gg_demo.gg")
    private fun nes() = TestRoms.rom("../own_roms/nes_demo.nes")
    private fun gba() = TestRoms.rom("tonc/m7_demo.gba")

    private fun direct(bytes: ByteArray): ByteBuffer = ByteBuffer.allocateDirect(bytes.size).put(bytes).also { it.flip() }

    /** A valid SG-1000 ROM: 16 KiB of NOPs, the last two bytes JR -2. */
    private fun sg() = direct(ByteArray(16384).also { it[16382] = 0x18; it[16383] = 0xFE.toByte() })

    /** Frames the emulation runs in 5 s after a warm-up, against the game's own rate. */
    private fun assertOwnSpeed() {
        Thread.sleep(500)
        val startFrames = NativeBridge.debugFrameCount()
        val startMs = SystemClock.elapsedRealtime()
        Thread.sleep(5000)
        val frames = NativeBridge.debugFrameCount() - startFrames
        val expected = (SystemClock.elapsedRealtime() - startMs) * NativeBridge.fps() / 1000.0
        assertTrue("ran $frames frames, expected about $expected", abs(frames - expected) <= expected * 0.03)
    }

    /** Runs the paused (or not started) game [n] more frames and pauses it again. */
    private fun runFrames(n: Int) {
        NativeBridge.start()
        NativeBridge.resume()
        val from = NativeBridge.debugFrameCount()
        val until = SystemClock.elapsedRealtime() + 10_000
        while (NativeBridge.debugFrameCount() < from + n && SystemClock.elapsedRealtime() < until) Thread.sleep(5)
        NativeBridge.pause()
    }

    // gg_demo.gg: name-table row 4, columns 6 and 7 = the window's x 0-7 and 8-15, y 8-15: the Start block (green while
    // Start is up, red while down) and the region block (green overseas, red Japan).
    private fun ggStartBlock(frame: ShortArray) = frame[12 * 160 + 4].toInt() and 0x7FFF
    private fun ggRegionBlock(frame: ShortArray) = frame[12 * 160 + 12].toInt() and 0x7FFF
    private val green = 0x03E0
    private val red = 0x001F

    private fun ggRegionAfterLoad(name: String?): Int {
        NativeBridge.setGameName(name)
        assertEquals(0, NativeBridge.loadGame(gg(), null, NativeBridge.CONSOLE_GG))
        runFrames(10)
        return ggRegionBlock(NativeBridge.frameBgr555()!!)
    }

    @Test
    fun aMasterSystemGameLoadsWithItsOwnPicture() {
        assertEquals(0, NativeBridge.loadGame(sms(), null, NativeBridge.CONSOLE_SMS))
        assertEquals(4, NativeBridge.console())
        assertEquals(256, NativeBridge.frameWidth())
        assertEquals(192, NativeBridge.frameHeight())
        assertEquals(49152, NativeBridge.frameBgr555()!!.size)
    }

    @Test
    fun aGameGearGameIs160By144() {
        assertEquals(0, NativeBridge.loadGame(gg(), null, NativeBridge.CONSOLE_GG))
        assertEquals(5, NativeBridge.console())
        assertEquals(160, NativeBridge.frameWidth())
        assertEquals(144, NativeBridge.frameHeight())
        assertEquals(160 * 144, NativeBridge.frameBgr555()!!.size)
    }

    @Test
    fun anSg1000GameLoads() {
        assertEquals(0, NativeBridge.loadGame(sg(), null, NativeBridge.CONSOLE_SG))
        assertEquals(6, NativeBridge.console())
        assertEquals(256, NativeBridge.frameWidth())
        assertEquals(192, NativeBridge.frameHeight())
        assertEquals(-1, NativeBridge.tvSystem())
    }

    @Test
    fun itRunsAtItsOwnSpeedWithSound() {
        assertEquals(0, NativeBridge.loadGame(sms(), null, NativeBridge.CONSOLE_SMS))
        assertEquals(59.9227, NativeBridge.fps(), 0.001)
        NativeBridge.start()
        assertOwnSpeed()
        val audio = NativeBridge.debugAudioStats()
        if (audio[0] == 1L) assertTrue("sound played: ${audio[3]} frames", audio[3] > 0)
    }

    @Test
    fun withoutSoundTheClockPacesAtItsSpeed() {
        assertEquals(0, NativeBridge.loadGame(gg(), null, NativeBridge.CONSOLE_GG))
        NativeBridge.debugSetAudioEnabled(false)
        NativeBridge.start()
        assertOwnSpeed()
        assertEquals(0L, NativeBridge.debugAudioStats()[0])
    }

    @Test
    fun aEuropeanNameRunsAt50Hz() {
        NativeBridge.setGameName("Demo (Europe)")
        assertEquals(0, NativeBridge.loadGame(sms(), null, NativeBridge.CONSOLE_SMS))
        assertEquals(1, NativeBridge.tvSystem())
        assertEquals(49.7014, NativeBridge.fps(), 0.001)
        NativeBridge.debugSetAudioEnabled(false)
        NativeBridge.start()
        assertOwnSpeed()
        NativeBridge.stop()
        NativeBridge.setGameName("Demo (Europe)") // the override wins over the name
        NativeBridge.setGameOverrides(-1, -1, 0)
        assertEquals(0, NativeBridge.loadGame(sms(), null, NativeBridge.CONSOLE_SMS))
        assertEquals(0, NativeBridge.tvSystem())
        assertEquals(59.9227, NativeBridge.fps(), 0.001)
        NativeBridge.setGameName("Demo (Europe)") // a Game Gear stays NTSC
        assertEquals(0, NativeBridge.loadGame(gg(), null, NativeBridge.CONSOLE_GG))
        assertEquals(-1, NativeBridge.tvSystem())
        assertEquals(59.9227, NativeBridge.fps(), 0.001)
    }

    @Test
    fun aJapaneseNameMakesAJapaneseConsole() {
        assertEquals(red, ggRegionAfterLoad("Demo (Japan)"))
        assertEquals(green, ggRegionAfterLoad(null))
    }

    @Test
    fun startReachesAGameGearGame() {
        assertEquals(0, NativeBridge.loadGame(gg(), null, NativeBridge.CONSOLE_GG))
        runFrames(5)
        assertEquals(green, ggStartBlock(NativeBridge.frameBgr555()!!))
        NativeBridge.setKeys(KeyMap.START)
        runFrames(2)
        assertEquals(red, ggStartBlock(NativeBridge.frameBgr555()!!))
        NativeBridge.setKeys(0)
        runFrames(2)
        assertEquals(green, ggStartBlock(NativeBridge.frameBgr555()!!))
    }

    @Test
    fun aSegaGameGetsNoSelectOrShoulders() {
        assertEquals(0, NativeBridge.loadGame(sms(), null, NativeBridge.CONSOLE_SMS))
        NativeBridge.start()
        NativeBridge.debugKeysSeen()
        NativeBridge.setKeys(KeyMap.L or KeyMap.R or KeyMap.SELECT or KeyMap.A)
        val from = NativeBridge.debugFrameCount()
        while (NativeBridge.debugFrameCount() < from + 5) Thread.sleep(5)
        val seen = NativeBridge.debugKeysSeen()
        assertEquals(KeyMap.A, seen and KeyMap.A)
        assertEquals(0, seen and (KeyMap.L or KeyMap.R))
    }

    /** Review focus 5: no save file until the game writes its cartridge RAM; then it is found again. */
    @Test
    fun aSegaGameSavesToItsFileAndFindsItAgain() {
        val save = File(dir, "demo.sav")
        assertEquals(0, NativeBridge.loadGame(sms(), save.path, NativeBridge.CONSOLE_SMS))
        assertEquals(NativeBridge.SAVE_NONE, NativeBridge.saveStatus())
        NativeBridge.start()
        NativeBridge.pause()
        assertFalse("no file before the game writes its RAM", save.exists())
        runFrames(120) // the demo counts seconds at $8000, its cartridge RAM
        NativeBridge.stop()
        assertTrue("a save of 8, 16 or 32 KiB: ${save.length()}", save.length() in listOf(8192L, 16384L, 32768L))
        val saved = save.readBytes()
        assertTrue("it counted: ${saved[0]}", saved[0] >= 1)
        assertEquals(0, NativeBridge.loadGame(sms(), save.path, NativeBridge.CONSOLE_SMS))
        assertEquals(NativeBridge.SAVE_LOADED, NativeBridge.saveStatus())
        assertArrayEquals(saved, NativeBridge.debugSaveRam())
    }

    @Test
    fun aPausedSegaGameSavesAndLoadsItsMoment() {
        assertEquals(0, NativeBridge.loadGame(sms(), null, NativeBridge.CONSOLE_SMS))
        runFrames(20)
        val state = File(dir, "slot1.state")
        assertTrue("save", NativeBridge.saveState(state.path))
        val saved = NativeBridge.frameBgr555()
        assertNotNull(saved)
        runFrames(20) // the stripes scroll a pixel a frame
        assertFalse("the picture moved on", saved!!.contentEquals(NativeBridge.frameBgr555()!!))
        assertEquals(0, NativeBridge.loadState(state.path))
        assertArrayEquals("back at the saved moment", saved, NativeBridge.frameBgr555())
    }

    @Test
    fun aSegaGameRewinds() {
        assertEquals(0, NativeBridge.loadGame(gg(), null, NativeBridge.CONSOLE_GG))
        NativeBridge.start()
        Thread.sleep(1500)
        NativeBridge.setRewinding(true)
        Thread.sleep(500)
        NativeBridge.setRewinding(false)
        NativeBridge.pause()
        assertTrue("steps back were taken: ${NativeBridge.debugRewindStats()[2]}", NativeBridge.debugRewindStats()[2] > 5)
    }

    @Test
    fun statesAreRefusedAcrossConsoles() {
        assertEquals(0, NativeBridge.loadRom(nes()))
        val nesState = File(dir, "nes.state")
        assertTrue(NativeBridge.saveState(nesState.path))
        assertEquals(0, NativeBridge.loadGame(sms(), null, NativeBridge.CONSOLE_SMS))
        val smsState = File(dir, "sms.state")
        assertTrue(NativeBridge.saveState(smsState.path))
        assertEquals(NativeBridge.ERR_STATE, NativeBridge.loadState(nesState.path))
        assertEquals(0, NativeBridge.loadGame(gg(), null, NativeBridge.CONSOLE_GG))
        assertEquals(NativeBridge.ERR_STATE, NativeBridge.loadState(smsState.path))
        val from = NativeBridge.debugFrameCount()
        runFrames(10)
        assertTrue("the game runs on", NativeBridge.debugFrameCount() >= from + 10)
    }

    /** Review focus 2: switching consoles without leaving the app — the picture, the speed and the region follow. */
    @Test
    fun theNextGameHasItsOwnPictureSpeedAndRegion() {
        assertEquals(red, ggRegionAfterLoad("Demo (Japan)"))
        assertEquals(160 to 144, NativeBridge.frameWidth() to NativeBridge.frameHeight())
        assertEquals(-1, NativeBridge.tvSystem())
        assertEquals(0, NativeBridge.loadGame(sms(), null, NativeBridge.CONSOLE_SMS))
        assertEquals(256 to 192, NativeBridge.frameWidth() to NativeBridge.frameHeight())
        assertEquals(0, NativeBridge.tvSystem())
        assertEquals(59.9227, NativeBridge.fps(), 0.001)
        assertEquals("the Japanese name does not stick", green, ggRegionAfterLoad(null))
        assertEquals(0, NativeBridge.loadRom(nes()))
        assertEquals(256 to 224, NativeBridge.frameWidth() to NativeBridge.frameHeight())
        assertEquals(60.0988, NativeBridge.fps(), 0.001)
        assertEquals(0, NativeBridge.loadRom(gba()))
        assertEquals(240 to 160, NativeBridge.frameWidth() to NativeBridge.frameHeight())
        assertEquals(240 * 160, NativeBridge.frameBgr555()!!.size)
        assertEquals(59.7275, NativeBridge.fps(), 0.001)
        assertEquals(-1, NativeBridge.tvSystem())
    }

    /** Review focus 3: a state from the other TV system, or from the other region, is refused; the game runs on. */
    @Test
    fun aStateFromTheOtherTvSystemIsRefused() {
        assertEquals(0, NativeBridge.loadGame(sms(), null, NativeBridge.CONSOLE_SMS))
        assertEquals(0, NativeBridge.tvSystem())
        val ntsc = File(dir, "ntsc.state")
        assertTrue(NativeBridge.saveState(ntsc.path))
        NativeBridge.setGameOverrides(-1, -1, 1)
        assertEquals(0, NativeBridge.loadGame(sms(), null, NativeBridge.CONSOLE_SMS))
        assertEquals(1, NativeBridge.tvSystem())
        assertEquals(NativeBridge.ERR_STATE, NativeBridge.loadState(ntsc.path))
        assertEquals(4, NativeBridge.console())
        val from = NativeBridge.debugFrameCount()
        runFrames(10)
        assertTrue("frames still advance", NativeBridge.debugFrameCount() >= from + 10)
        NativeBridge.stop()
        NativeBridge.setGameName("Demo (Japan)") // a state made on an overseas console
        assertEquals(0, NativeBridge.loadGame(sms(), null, NativeBridge.CONSOLE_SMS))
        assertEquals(NativeBridge.ERR_STATE, NativeBridge.loadState(ntsc.path))
        runFrames(10)
        assertTrue("frames still advance", NativeBridge.debugFrameCount() >= 10)
    }

    /** As MainActivity.openRead does: a game opened on Auto remembers what Auto chose. */
    @Test
    fun autoIsRemembered() {
        val gs = GameSettings(MemoryStore())
        val id = "cccc0005"
        NativeBridge.setGameName("Demo (Europe)")
        NativeBridge.setGameOverrides(-1, -1, gs.of(id).tv)
        assertEquals(0, NativeBridge.loadGame(sms(), null, NativeBridge.CONSOLE_SMS))
        gs.rememberTv(id, NativeBridge.tvSystem())
        assertEquals(GameSettings.TV_PAL, gs.detectedTv(id))
        assertEquals(0, NativeBridge.loadGame(gg(), null, NativeBridge.CONSOLE_GG)) // a Game Gear game: nothing kept
        gs.rememberTv("dddd0006", NativeBridge.tvSystem())
        assertEquals(null, gs.detectedTv("dddd0006"))
    }

    // The demo counts seconds in its cartridge RAM at $8000: 6 after 400 frames with no cheat.
    private fun counter() = NativeBridge.debugSaveRam()!![0].toInt()

    /** 20b Task 5: a raw code below $C000 patches what the game reads: it reads 2, adds one and stores 3. */
    @Test
    fun aRawCodeHoldsMemory() {
        val code = TestRoms.text("own_roms/sms_demo_cheat.txt").lines().first { ':' in it && !it.startsWith("type") }.trim()
        assertEquals("8000:02", code)
        assertEquals(0, NativeBridge.loadGame(sms(), null, NativeBridge.CONSOLE_SMS))
        runFrames(400)
        assertTrue("the counter without a cheat: ${counter()}", counter() >= 6)
        assertEquals(0, NativeBridge.loadGame(sms(), null, NativeBridge.CONSOLE_SMS))
        assertEquals(0, NativeBridge.setCheats(arrayOf(code), intArrayOf(3)))
        runFrames(400)
        assertEquals(3, counter())
    }

    /** … and a Pro Action Replay code writes the RAM every frame. */
    @Test
    fun aProActionReplayCodeHoldsMemory() {
        assertEquals(0, NativeBridge.loadGame(sms(), null, NativeBridge.CONSOLE_SMS))
        assertEquals(0, NativeBridge.setCheats(arrayOf("0080-0002"), intArrayOf(1)))
        runFrames(400)
        assertEquals(2, counter())
    }

    @Test
    fun cheatsAreReadAsTheLoadedGamesConsoleReadsThem() {
        for ((rom, console) in listOf(gg() to NativeBridge.CONSOLE_GG, sms() to NativeBridge.CONSOLE_SMS, sg() to NativeBridge.CONSOLE_SG)) {
            assertEquals(0, NativeBridge.loadGame(rom, null, console))
            assertArrayEquals(intArrayOf(1, 0), NativeBridge.checkCheat("0080-0002", NativeBridge.CHEAT_AUTO)) // Pro Action Replay
            assertArrayEquals(intArrayOf(2, 0), NativeBridge.checkCheat("3A0-12F", NativeBridge.CHEAT_AUTO)) // Game Genie
            assertArrayEquals(intArrayOf(3, 0), NativeBridge.checkCheat("8000:02", NativeBridge.CHEAT_AUTO)) // raw
            assertEquals(1, NativeBridge.checkCheat("00C0-17XX", NativeBridge.CHEAT_AUTO)[1]) // a template: line 1 is bad
        }
        assertEquals(0, NativeBridge.loadRom(gba()))
        assertEquals(1, NativeBridge.checkCheat("3A0-12F", NativeBridge.CHEAT_AUTO)[1]) // refused in a GBA game
    }

    @Test
    fun cheatsSurviveAStateLoad() {
        assertEquals(0, NativeBridge.loadGame(sms(), null, NativeBridge.CONSOLE_SMS))
        val state = File(dir, "cheat.state")
        assertTrue(NativeBridge.saveState(state.path))
        assertEquals(0, NativeBridge.setCheats(arrayOf("0080-0002"), intArrayOf(1)))
        runFrames(10)
        assertEquals(0, NativeBridge.loadState(state.path))
        runFrames(400)
        assertEquals(2, counter())
    }

    @Test
    fun aBrokenSegaFileIsRefused() {
        assertEquals(0, NativeBridge.loadGame(sms(), null, NativeBridge.CONSOLE_SMS)) // a session to replace
        val err = NativeBridge.loadGame(direct(ByteArray(4096)), null, NativeBridge.CONSOLE_SG)
        assertNotEquals(0, err)
        assertNotEquals(NativeBridge.ERR_UNSUPPORTED, err)
        assertEquals("the previous session is gone", -1, NativeBridge.console())
    }

    /** The app's A bit is button 2: Turbo 2 presses and releases it, and its own bit stays in the app. */
    @Test
    fun turbo2PressesButton2() {
        assertEquals(0, NativeBridge.loadGame(sms(), null, NativeBridge.CONSOLE_SMS))
        NativeBridge.setTurbo(3) // three frames on, three off: easy to tell apart when sampled once a frame
        NativeBridge.start()
        NativeBridge.setKeys(KeyMap.TURBO_A)
        val samples = ArrayList<Int>()
        val until = SystemClock.elapsedRealtime() + 10_000
        var frame = NativeBridge.debugFrameCount()
        NativeBridge.debugKeysSeen()
        while (samples.size < 60 && SystemClock.elapsedRealtime() < until) {
            val now = NativeBridge.debugFrameCount()
            if (now == frame) { Thread.sleep(1); continue }
            frame = now
            samples += NativeBridge.debugKeysSeen()
        }
        NativeBridge.setKeys(0)
        assertEquals("the game ran", 60, samples.size)
        assertTrue("pressed in some frames", samples.any { it == KeyMap.A })
        assertTrue("released in others", samples.any { it == 0 })
        assertTrue("nothing but button 2: $samples", samples.all { it == KeyMap.A || it == 0 })
    }

    /** One frame of the demo's picture. */
    private fun demoFrame(): ShortArray {
        assertEquals(0, NativeBridge.loadGame(sms(), null, NativeBridge.CONSOLE_SMS))
        runFrames(10)
        return NativeBridge.frameBgr555()!!
    }

    /** A 256x192 frame drawn at 4 screen pixels a game pixel. */
    private fun draw(frame: ShortArray, colour: Int, filter: Int): IntArray {
        val out = NativeBridge.debugDrawFrameLook(frame, 1024, 768, Settings.SIZE_FIT, false, 0xFF shl 24, colour, filter)
        assertNotNull("offscreen OpenGL ES 3 drawing failed", out)
        return out!!
    }

    @Test
    fun aFilterDrawsASegaFrame() {
        val frame = demoFrame()
        val plain = draw(frame, NativeBridge.COLOUR_NONE, NativeBridge.FILTER_NONE)
        val lines = draw(frame, NativeBridge.COLOUR_NONE, NativeBridge.FILTER_SCANLINES)
        fun light(p: Int) = (p and 0xFF) + (p shr 8 and 0xFF) + (p shr 16 and 0xFF)
        assertTrue("a picture", plain.any { light(it) > 0 })
        for (i in plain.indices) {
            val y = i / 1024
            if (y % 4 < 2) assertEquals("row $y", plain[i], lines[i]) // the upper half of each game row as it was
            else if (light(plain[i]) > 0) assertTrue("row $y darker", light(lines[i]) < light(plain[i]))
        }
    }

    @Test
    fun colourCorrectionLeavesSegaFramesAlone() {
        val frame = demoFrame()
        val plain = NativeBridge.debugDrawFrameWith(frame, 1024, 768, Settings.SIZE_FIT, false)
        for (c in listOf(Console.SMS, Console.GG, Console.SG)) {
            assertArrayEquals("$c", plain, draw(frame, Settings.colourMode(true, c), NativeBridge.FILTER_NONE))
        }
        // a correction would have shown in these colours
        assertFalse(plain!!.contentEquals(draw(frame, NativeBridge.COLOUR_GBC, NativeBridge.FILTER_NONE)))
    }
}
