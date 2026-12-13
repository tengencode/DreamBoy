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

/** NES games in the app's native layer (milestone 19b), with the project's own demo ROM (tools/build_nes_test_roms.py). */
@RunWith(AndroidJUnit4::class)
class NesDeviceTest {
    private lateinit var dir: File

    @Before
    fun freshFolder() {
        dir = File(InstrumentationRegistry.getInstrumentation().targetContext.filesDir, "test_nes")
        dir.deleteRecursively()
        dir.mkdirs()
    }

    @After
    fun stopSession() {
        NativeBridge.stop()
        NativeBridge.setGameName(null)
        NativeBridge.setGameOverrides(-1, -1, -1)
    }

    private fun demoBytes(): ByteArray {
        val rom = TestRoms.rom("../own_roms/nes_demo.nes")
        return ByteArray(rom.remaining()).also { rom.get(it) }
    }

    private fun direct(bytes: ByteArray): ByteBuffer = ByteBuffer.allocateDirect(bytes.size).put(bytes).also { it.flip() }

    private fun demo() = TestRoms.rom("../own_roms/nes_demo.nes")

    /** The demo with a NES 2.0 header that marks it PAL (byte 7 bits 2-3 = 2: NES 2.0; byte 10 = 0x70: its 8 KiB
     * battery RAM; byte 12 = 1: PAL). */
    private fun palDemo(): ByteBuffer {
        val b = demoBytes()
        b[7] = (b[7].toInt() and 0xF3 or 0x08).toByte()
        b[10] = 0x70
        b[12] = 1
        return direct(b)
    }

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

    @Test
    fun anNesGameLoadsWithItsOwnPicture() {
        assertEquals(0, NativeBridge.loadRom(demo()))
        assertEquals(NativeBridge.CONSOLE_NES, NativeBridge.console())
        assertEquals(256, NativeBridge.frameWidth())
        assertEquals(224, NativeBridge.frameHeight())
        assertEquals(256 * 224, NativeBridge.frameBgr555()!!.size)
    }

    @Test
    fun anNesGameRunsAtItsOwnSpeedWithSound() {
        assertEquals(0, NativeBridge.loadRom(demo()))
        assertEquals(60.0988, NativeBridge.fps(), 0.001)
        NativeBridge.start()
        assertOwnSpeed()
        val audio = NativeBridge.debugAudioStats()
        if (audio[0] == 1L) assertTrue("sound played: ${audio[3]} frames", audio[3] > 0)
    }

    @Test
    fun withoutSoundTheClockPacesAtNesSpeed() {
        assertEquals(0, NativeBridge.loadRom(demo()))
        NativeBridge.debugSetAudioEnabled(false)
        NativeBridge.start()
        assertOwnSpeed()
        assertEquals(0L, NativeBridge.debugAudioStats()[0])
    }

    @Test
    fun aPalGameRunsAt50Hz() {
        assertEquals(0, NativeBridge.loadRom(palDemo()))
        assertEquals(1, NativeBridge.tvSystem())
        assertEquals(50.0070, NativeBridge.fps(), 0.001)
        NativeBridge.debugSetAudioEnabled(false)
        NativeBridge.start()
        assertOwnSpeed()
        NativeBridge.stop()
        NativeBridge.setGameName("Demo (Europe)") // the plain demo, named as a European game
        assertEquals(0, NativeBridge.loadRom(demo()))
        assertEquals(1, NativeBridge.tvSystem())
        NativeBridge.setGameName("Demo (Europe)") // the override wins over the name
        NativeBridge.setGameOverrides(-1, -1, 0)
        assertEquals(0, NativeBridge.loadRom(demo()))
        assertEquals(0, NativeBridge.tvSystem())
        assertEquals(60.0988, NativeBridge.fps(), 0.001)
        assertEquals(0, NativeBridge.loadRom(demo())) // a name and an override count for one load only
        assertEquals(0, NativeBridge.tvSystem())
    }

    @Test
    fun anNesGameSavesToItsFileAndFindsItAgain() {
        val save = File(dir, "demo.sav")
        assertEquals(0, NativeBridge.loadRom(demo(), save.path))
        assertEquals(NativeBridge.SAVE_EMPTY, NativeBridge.saveStatus())
        NativeBridge.start()
        Thread.sleep(2500) // the demo counts seconds in its battery RAM at $6000
        NativeBridge.stop()
        assertEquals("8 KiB of battery RAM", 8192L, save.length())
        val counted = save.readBytes()[0]
        assertTrue("it counted: $counted", counted >= 1)
        assertEquals(0, NativeBridge.loadRom(demo(), save.path))
        assertEquals(NativeBridge.SAVE_LOADED, NativeBridge.saveStatus())
        assertEquals(counted, NativeBridge.debugSaveRam()!![0])
    }

    @Test
    fun aPausedNesGameSavesAndLoadsItsMoment() {
        assertEquals(0, NativeBridge.loadRom(demo()))
        NativeBridge.start()
        Thread.sleep(400)
        NativeBridge.pause()
        val state = File(dir, "slot1.state")
        assertTrue("save", NativeBridge.saveState(state.path))
        val saved = NativeBridge.frameBgr555()
        assertNotNull(saved)
        NativeBridge.resume()
        Thread.sleep(400) // the background scrolls a pixel a frame
        NativeBridge.pause()
        assertFalse("the picture moved on", saved!!.contentEquals(NativeBridge.frameBgr555()!!))
        assertEquals(0, NativeBridge.loadState(state.path))
        assertArrayEquals("back at the saved moment", saved, NativeBridge.frameBgr555())
    }

    @Test
    fun anNesGameRewinds() {
        assertEquals(0, NativeBridge.loadRom(demo()))
        NativeBridge.start()
        Thread.sleep(1500)
        NativeBridge.setRewinding(true)
        Thread.sleep(500)
        NativeBridge.setRewinding(false)
        NativeBridge.pause()
        assertTrue("steps back were taken: ${NativeBridge.debugRewindStats()[2]}", NativeBridge.debugRewindStats()[2] > 5)
    }

    @Test
    fun aGbaStateIsRefusedByAnNesGameAndTheOtherWayRound() {
        assertEquals(0, NativeBridge.loadRom(TestRoms.rom("tonc/m7_demo.gba")))
        val gbaState = File(dir, "gba.state")
        assertTrue(NativeBridge.saveState(gbaState.path))
        assertEquals(0, NativeBridge.loadRom(demo()))
        val nesState = File(dir, "nes.state")
        assertTrue(NativeBridge.saveState(nesState.path))
        assertEquals(NativeBridge.ERR_STATE, NativeBridge.loadState(gbaState.path))
        NativeBridge.start()
        Thread.sleep(300)
        NativeBridge.pause()
        assertTrue("still running", NativeBridge.debugFrameCount() > 5)
        assertEquals(0, NativeBridge.loadRom(TestRoms.rom("tonc/m7_demo.gba")))
        assertEquals(NativeBridge.ERR_STATE, NativeBridge.loadState(nesState.path))
    }

    /** Review focus 3: a state made at 60 Hz is refused once the game runs at 50 Hz (the override changed); it runs on. */
    @Test
    fun aStateFromTheOtherTvSystemIsRefused() {
        assertEquals(0, NativeBridge.loadRom(demo()))
        assertEquals(0, NativeBridge.tvSystem())
        val state = File(dir, "ntsc.state")
        assertTrue(NativeBridge.saveState(state.path))
        NativeBridge.setGameOverrides(-1, -1, 1)
        assertEquals(0, NativeBridge.loadRom(demo()))
        assertEquals(1, NativeBridge.tvSystem())
        assertEquals(NativeBridge.ERR_STATE, NativeBridge.loadState(state.path))
        assertEquals(NativeBridge.CONSOLE_NES, NativeBridge.console())
        NativeBridge.start()
        val from = NativeBridge.debugFrameCount()
        val until = SystemClock.elapsedRealtime() + 2000
        while (NativeBridge.debugFrameCount() < from + 10 && SystemClock.elapsedRealtime() < until) Thread.sleep(5)
        assertTrue("frames still advance", NativeBridge.debugFrameCount() >= from + 10)
    }

    /** Review focus 2: switching consoles without leaving the app — the picture and the pacing follow at once. */
    @Test
    fun aGbaGameAfterAnNesGameHasItsOwnPictureAndSpeed() {
        assertEquals(0, NativeBridge.loadRom(palDemo()))
        assertEquals(0, NativeBridge.loadRom(TestRoms.rom("tonc/m7_demo.gba")))
        assertEquals(NativeBridge.CONSOLE_GBA, NativeBridge.console())
        assertEquals(240, NativeBridge.frameWidth())
        assertEquals(240 * 160, NativeBridge.frameBgr555()!!.size)
        assertEquals(59.7275, NativeBridge.fps(), 0.001)
        assertEquals(-1, NativeBridge.tvSystem())
        NativeBridge.debugSetAudioEnabled(false)
        NativeBridge.start()
        assertOwnSpeed()
    }

    /** Review focus 5: a file that starts like an NES game but whose sizes lie is refused, not run as something else. */
    @Test
    fun aBrokenNesFileIsRefused() {
        val b = demoBytes()
        b[4] = 8 // 128 KiB of PRG in a 24 KiB file
        val err = NativeBridge.loadRom(direct(b))
        assertNotEquals(0, err)
        assertNotEquals(NativeBridge.ERR_UNSUPPORTED, err)
        assertEquals(-1, NativeBridge.console())
    }

    @Test
    fun anUnsupportedNesCartridgeIsRefused() {
        assertEquals(0, NativeBridge.loadRom(demo())) // a session to replace
        val b = demoBytes()
        b[6] = (b[6].toInt() and 0x0F or 0x50).toByte() // mapper 5 (MMC5)
        assertEquals(NativeBridge.ERR_UNSUPPORTED, NativeBridge.loadRom(direct(b)))
        assertEquals("the previous session is gone", -1, NativeBridge.console())
        assertEquals(240, NativeBridge.frameWidth())
    }

    @Test
    fun theNesGameGetsOnlyItsEightButtons() {
        assertEquals(0, NativeBridge.loadRom(demo()))
        NativeBridge.start()
        NativeBridge.debugKeysSeen()
        NativeBridge.setKeys(KeyMap.L or KeyMap.R or KeyMap.A)
        val from = NativeBridge.debugFrameCount()
        while (NativeBridge.debugFrameCount() < from + 5) Thread.sleep(5)
        val seen = NativeBridge.debugKeysSeen()
        assertEquals(KeyMap.A, seen and KeyMap.A)
        assertEquals(0, seen and (KeyMap.L or KeyMap.R))
    }

    /** 19b Task 5: a raw code (tests/own_roms/nes_demo_cheat.txt) holds the demo's seconds counter at $6000. */
    @Test
    fun aRawCodeHoldsMemory() {
        assertEquals(0, NativeBridge.loadRom(demo()))
        val code = TestRoms.text("own_roms/nes_demo_cheat.txt").trim()
        assertEquals("6000:02", code)
        assertEquals(0, NativeBridge.setCheats(arrayOf(code), intArrayOf(2)))
        runFrames(200) // over three seconds of play: the counter would have gone past 2
        assertEquals(2.toByte(), NativeBridge.debugSaveRam()!![0])
    }

    @Test
    fun cheatsAreReadAsTheLoadedGamesConsoleReadsThem() {
        assertEquals(0, NativeBridge.loadRom(demo()))
        assertArrayEquals(intArrayOf(1, 0), NativeBridge.checkCheat("SXIOPO", NativeBridge.CHEAT_AUTO)) // 1 = Game Genie
        assertArrayEquals(intArrayOf(2, 0), NativeBridge.checkCheat("6000:02", NativeBridge.CHEAT_AUTO)) // 2 = raw
        assertEquals(1, NativeBridge.checkCheat("02000000:12", NativeBridge.CHEAT_AUTO)[1]) // a GBA code: line 1 is bad
        assertEquals(0, NativeBridge.loadRom(TestRoms.rom("tonc/m7_demo.gba")))
        assertEquals(1, NativeBridge.checkCheat("SXIOPO", NativeBridge.CHEAT_AUTO)[1]) // refused in a GBA game
    }

    @Test
    fun cheatsSurviveAStateLoad() {
        assertEquals(0, NativeBridge.loadRom(demo()))
        val state = File(dir, "cheat.state")
        assertTrue(NativeBridge.saveState(state.path))
        assertEquals(0, NativeBridge.setCheats(arrayOf("6000:02"), intArrayOf(2)))
        runFrames(10)
        assertEquals(0, NativeBridge.loadState(state.path))
        runFrames(200)
        assertEquals(2.toByte(), NativeBridge.debugSaveRam()!![0])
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
}
