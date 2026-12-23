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

/** SNES games in the app's native layer (milestone 21d), with the project's own ROMs (tools/build_snes_test_roms.py). */
@RunWith(AndroidJUnit4::class)
class SnesDeviceTest {
    private lateinit var dir: File

    @Before
    fun freshFolder() {
        dir = File(InstrumentationRegistry.getInstrumentation().targetContext.filesDir, "test_snes")
        dir.deleteRecursively()
        dir.mkdirs()
    }

    @After
    fun stopSession() {
        NativeBridge.stop()
        NativeBridge.setGameName(null)
        NativeBridge.setGameOverrides(-1, -1, -1)
    }

    private fun own(name: String) = TestRoms.rom("../own_roms/$name")
    private fun demo() = own("snes_demo.sfc")
    private fun nes() = own("nes_demo.nes")
    private fun gba() = TestRoms.rom("tonc/m7_demo.gba")

    private fun direct(bytes: ByteArray): ByteBuffer = ByteBuffer.allocateDirect(bytes.size).put(bytes).also { it.flip() }

    private fun demoBytes() = demo().let { b -> ByteArray(b.remaining()).also { b.get(it) } }

    /** The demo with one byte of its internal header (at $7FC0) changed and the checksum pair made right again. */
    private fun demoWith(at: Int, value: Int): ByteBuffer {
        val rom = demoBytes()
        rom[at] = value.toByte()
        rom[0x7FDC] = -1
        rom[0x7FDD] = -1
        rom[0x7FDE] = 0
        rom[0x7FDF] = 0
        val sum = rom.sumOf { it.toInt() and 0xFF } and 0xFFFF
        val pair = (sum xor 0xFFFF) or (sum shl 16)
        for (i in 0 until 4) rom[0x7FDC + i] = (pair shr 8 * i).toByte()
        return direct(rom)
    }

    /** The demo with a European country byte. */
    private fun europeanDemo() = demoWith(0x7FD9, 0x02)

    private fun load(rom: ByteBuffer, savePath: String? = null) =
        assertEquals(0, NativeBridge.loadGame(rom, savePath, NativeBridge.CONSOLE_SNES))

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
        val until = SystemClock.elapsedRealtime() + 20_000
        while (NativeBridge.debugFrameCount() < from + n && SystemClock.elapsedRealtime() < until) Thread.sleep(5)
        NativeBridge.pause()
        assertTrue("the game ran on", NativeBridge.debugFrameCount() >= from + n)
    }

    /** What the game was given while [keys] were held for a few frames. */
    private fun seenWhile(keys: Int): Int {
        NativeBridge.start()
        NativeBridge.debugKeysSeen()
        NativeBridge.setKeys(keys)
        val from = NativeBridge.debugFrameCount()
        val until = SystemClock.elapsedRealtime() + 10_000
        while (NativeBridge.debugFrameCount() < from + 6 && SystemClock.elapsedRealtime() < until) Thread.sleep(5)
        return NativeBridge.debugKeysSeen().also { NativeBridge.setKeys(0) }
    }

    // The demo's PAL block: row 5, column 12 of the background (green on PAL, red on NTSC).
    private fun palBlock() = NativeBridge.frameBgr555()!![43 * 256 + 100].toInt() and 0x7FFF
    private val green = 4 or (26 shl 5) or (6 shl 10)
    private val red = 28 or (4 shl 5) or (4 shl 10)

    @Test
    fun anSnesGameLoadsWithItsOwnPicture() {
        load(demo())
        assertEquals(7, NativeBridge.console())
        assertEquals(256, NativeBridge.frameWidth())
        assertEquals(224, NativeBridge.frameHeight())
        assertEquals(57344, NativeBridge.frameBgr555()!!.size)
    }

    @Test
    fun itRunsAtItsOwnSpeedWithSound() {
        load(demo())
        assertEquals(60.0988, NativeBridge.fps(), 0.001)
        NativeBridge.start()
        assertOwnSpeed()
        val audio = NativeBridge.debugAudioStats()
        if (audio[0] == 1L) assertTrue("sound played: ${audio[3]} frames", audio[3] > 0)
    }

    @Test
    fun withoutSoundTheClockPacesAtItsSpeed() {
        load(demo())
        NativeBridge.debugSetAudioEnabled(false)
        NativeBridge.start()
        assertOwnSpeed()
        assertEquals(0L, NativeBridge.debugAudioStats()[0])
    }

    @Test
    fun aEuropeanHeaderRunsAt50Hz() {
        load(europeanDemo())
        assertEquals(1, NativeBridge.tvSystem())
        assertEquals(50.0070, NativeBridge.fps(), 0.001)
        runFrames(10)
        assertEquals(green, palBlock())
        NativeBridge.setGameOverrides(-1, -1, 0) // the override wins over the header
        load(europeanDemo())
        assertEquals(0, NativeBridge.tvSystem())
        assertEquals(60.0988, NativeBridge.fps(), 0.001)
        runFrames(10)
        assertEquals(red, palBlock())
    }

    /** Review focus 2. */
    @Test
    fun aHeaderedGameLoadsAndPlaysTheSame() {
        val headered = direct(ByteArray(512) + demoBytes())
        val plain = NativeBridge.debugRunFrames(demo(), 120)
        assertNotNull(plain)
        assertEquals(plain, NativeBridge.debugRunFrames(headered, 120))
        load(headered)
        runFrames(10)
        assertEquals(red, palBlock())
    }

    @Test
    fun xAndYAndTheShouldersReachAnSnesGame() {
        load(demo())
        val keys = KeyMap.X or KeyMap.Y or KeyMap.L or KeyMap.R or KeyMap.A
        assertEquals(keys, seenWhile(keys))
    }

    @Test
    fun turboXPressesX() {
        load(demo())
        NativeBridge.setTurbo(3) // three frames on, three off: easy to tell apart when sampled once a frame
        NativeBridge.start()
        NativeBridge.setKeys(KeyMap.TURBO_X)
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
        assertTrue("pressed in some frames", samples.any { it == KeyMap.X })
        assertTrue("released in others", samples.any { it == 0 })
        assertTrue("nothing but X: $samples", samples.all { it == KeyMap.X || it == 0 })
    }

    /** Review focus 3: the SNES's own buttons and their turbos press nothing in another console's game. */
    @Test
    fun otherConsolesNeverSeeXOrY() {
        val snesOnly = KeyMap.X or KeyMap.Y or KeyMap.TURBO_X or KeyMap.TURBO_Y
        for (rom in listOf(gba(), nes(), own("sms_demo.sms"))) {
            assertEquals(0, NativeBridge.loadGame(rom, null, -1))
            val seen = seenWhile(snesOnly or KeyMap.L or KeyMap.R or KeyMap.START)
            assertEquals("console ${NativeBridge.console()}", 0, seen and snesOnly)
            assertEquals(KeyMap.START, seen and KeyMap.START)
            assertEquals(if (NativeBridge.console() == 0) KeyMap.L or KeyMap.R else 0, seen and (KeyMap.L or KeyMap.R))
        }
    }

    @Test
    fun anSnesGameSavesToItsFileAndFindsItAgain() {
        val save = File(dir, "demo.sav")
        load(demo(), save.path)
        assertEquals(NativeBridge.SAVE_EMPTY, NativeBridge.saveStatus())
        runFrames(120) // the demo counts seconds in its battery RAM
        NativeBridge.stop()
        assertEquals(2048L, save.length())
        val saved = save.readBytes()
        load(demo(), save.path)
        assertEquals(NativeBridge.SAVE_LOADED, NativeBridge.saveStatus())
        assertArrayEquals(saved, NativeBridge.debugSaveRam())
        runFrames(70)
        assertNotEquals("it counts on", saved[0], NativeBridge.debugSaveRam()!![0])
    }

    @Test
    fun aPausedSnesGameSavesAndLoadsItsMoment() {
        load(demo())
        runFrames(20)
        val state = File(dir, "slot1.state")
        assertTrue("save", NativeBridge.saveState(state.path))
        val saved = NativeBridge.frameBgr555()!!
        runFrames(20) // the stripes scroll a pixel a frame
        assertFalse("the picture moved on", saved.contentEquals(NativeBridge.frameBgr555()!!))
        assertEquals(0, NativeBridge.loadState(state.path))
        assertArrayEquals("back at the saved moment", saved, NativeBridge.frameBgr555())
    }

    @Test
    fun anSnesGameRewinds() {
        load(demo())
        NativeBridge.start()
        Thread.sleep(1500)
        NativeBridge.setRewinding(true)
        Thread.sleep(500)
        NativeBridge.setRewinding(false)
        NativeBridge.pause()
        assertTrue("steps back were taken: ${NativeBridge.debugRewindStats()[2]}", NativeBridge.debugRewindStats()[2] > 5)
    }

    /** Review focus 4. */
    @Test
    fun statesAreRefusedAcrossConsoles() {
        assertEquals(0, NativeBridge.loadRom(nes()))
        val nesState = File(dir, "nes.state")
        assertTrue(NativeBridge.saveState(nesState.path))
        load(demo())
        val demoState = File(dir, "demo.state")
        assertTrue(NativeBridge.saveState(demoState.path))
        assertEquals(NativeBridge.ERR_STATE, NativeBridge.loadState(nesState.path))
        runFrames(10)
        load(own("snes_hirom.sfc"))
        assertEquals(NativeBridge.ERR_STATE, NativeBridge.loadState(demoState.path))
        runFrames(10)
    }

    /** Review focus 4. */
    @Test
    fun aStateFromTheOtherTvSystemIsRefused() {
        load(demo())
        val state = File(dir, "ntsc.state")
        assertTrue(NativeBridge.saveState(state.path))
        NativeBridge.setGameOverrides(-1, -1, 1)
        load(demo())
        assertEquals(1, NativeBridge.tvSystem())
        assertEquals(NativeBridge.ERR_STATE, NativeBridge.loadState(state.path))
        assertEquals(NativeBridge.CONSOLE_SNES, NativeBridge.console())
        runFrames(10)
    }

    @Test
    fun autoIsRemembered() {
        val settings = GameSettings(MemoryStore())
        load(europeanDemo())
        settings.rememberTv("dddd0007", NativeBridge.tvSystem()) // as MainActivity.openRead does
        assertEquals(1, settings.detectedTv("dddd0007"))
    }

    @Test
    fun theChipCartridgesRun() {
        for (name in listOf("snes_dsp1.sfc", "snes_superfx.sfc", "snes_sa1.sfc")) {
            load(own(name))
            runFrames(300)
            assertTrue("$name shows a picture", NativeBridge.frameBgr555()!!.distinct().size > 1)
        }
    }

    @Test
    fun theNextGameHasItsOwnPictureAndSpeed() {
        fun shape() = NativeBridge.frameWidth() to NativeBridge.frameHeight()
        load(europeanDemo())
        assertEquals(256 to 224, shape())
        assertEquals(50.0070, NativeBridge.fps(), 0.001)
        assertEquals(1, NativeBridge.tvSystem())
        assertEquals(0, NativeBridge.loadGame(own("gg_demo.gg"), null, NativeBridge.CONSOLE_GG))
        assertEquals(160 to 144, shape())
        assertEquals(59.9227, NativeBridge.fps(), 0.001)
        assertEquals(-1, NativeBridge.tvSystem())
        assertEquals(0, NativeBridge.loadRom(nes()))
        assertEquals(256 to 224, shape())
        assertEquals(60.0988, NativeBridge.fps(), 0.001)
        assertEquals(0, NativeBridge.tvSystem())
        assertEquals(0, NativeBridge.loadRom(gba()))
        assertEquals(240 to 160, shape())
        assertEquals(59.7275, NativeBridge.fps(), 0.001)
        assertEquals(-1, NativeBridge.tvSystem())
    }

    @Test
    fun aBrokenSnesFileIsRefused() {
        load(demo()) // a session to replace
        val err = NativeBridge.loadGame(direct(ByteArray(4096)), null, NativeBridge.CONSOLE_SNES)
        assertNotEquals(0, err)
        assertNotEquals(NativeBridge.ERR_UNSUPPORTED, err)
        assertEquals("the previous session is gone", -1, NativeBridge.console())
    }

    @Test
    fun anUnsupportedChipIsRefusedWithItsOwnError() {
        assertEquals(NativeBridge.ERR_UNSUPPORTED, NativeBridge.loadGame(demoWith(0x7FD6, 0x43), null, NativeBridge.CONSOLE_SNES))
    }

    /** 20b Task 6's lesson: with no memory view of its own, a signed-in player's game crashed the app. */
    @Test
    fun aSignedInPlayersSnesGameDoesNotCrash() {
        fun until(what: () -> Boolean) {
            val end = SystemClock.elapsedRealtime() + 5000
            while (!what()) {
                assertTrue("in time", SystemClock.elapsedRealtime() < end)
                Thread.sleep(20)
            }
        }
        RaService.worker.send = FakeRaServer::reply
        RaService.worker.start()
        FakeRaServer.console = 3
        try {
            NativeRa.loginPassword("Tester", "secret")
            until { NativeBridge.raLoginStatus()[0] == NativeBridge.RA_OK }
            load(demo())
            NativeBridge.raLoadGame(demo(), NativeBridge.CONSOLE_SNES)
            until { NativeBridge.raPoll(); NativeBridge.raGameStatus()[0] != NativeBridge.RA_BUSY }
            runFrames(60)
        } finally {
            NativeBridge.stop()
            NativeBridge.raLogout()
            FakeRaServer.console = Console.GBA.raId
        }
    }

    /** The demo's seconds counter as it shows it: eight blocks in row 5 from column 2, green for a 1. */
    private fun counterShown(): Int {
        val frame = NativeBridge.frameBgr555()!!
        return (0 until 8).fold(0) { v, i -> v * 2 + if (frame[43 * 256 + 20 + 8 * i].toInt() and 0x7FFF == green) 1 else 0 }
    }

    /** 21d Task 6: a raw code (tests/own_roms/snes_demo_cheat.txt) on the demo's seconds counter in battery RAM. Outside
     *  work RAM and a chip's RAM a code changes what the game reads, not the byte: the demo reads $2A and keeps $2B. */
    @Test
    fun aRawCodeHoldsTheBatteryRam() {
        load(demo())
        assertEquals(0, NativeBridge.setCheats(arrayOf("700000:2A"), intArrayOf(3)))
        runFrames(200) // three seconds: the counter would have gone on
        assertEquals(0x2A, counterShown())
        assertEquals(0x2B.toByte(), NativeBridge.debugSaveRam()!![0])
    }

    /** Work RAM is not readable from here: a code that holds the demo's frames-to-a-second count at 0 stops its seconds. */
    @Test
    fun aProActionReplayCodeHoldsWorkRam() {
        load(demo())
        val fresh = NativeBridge.debugSaveRam()!![0]
        runFrames(200)
        assertNotEquals("the counter runs without the code", fresh, NativeBridge.debugSaveRam()!![0])
        load(demo())
        assertEquals(0, NativeBridge.setCheats(arrayOf("7E000100"), intArrayOf(1)))
        runFrames(200)
        assertEquals(fresh, NativeBridge.debugSaveRam()!![0])
    }

    @Test
    fun cheatsAreReadAsTheLoadedGamesConsoleReadsThem() {
        load(demo())
        assertArrayEquals(intArrayOf(1, 0), NativeBridge.checkCheat("7E0010FF", NativeBridge.CHEAT_AUTO)) // 1 = Pro Action Replay
        assertArrayEquals(intArrayOf(2, 0), NativeBridge.checkCheat("9CBD-DDDD", NativeBridge.CHEAT_AUTO)) // 2 = Game Genie
        assertArrayEquals(intArrayOf(3, 0), NativeBridge.checkCheat("700000:2A", NativeBridge.CHEAT_AUTO)) // 3 = raw
        assertArrayEquals(intArrayOf(1, 0), NativeBridge.checkCheat("7E0010FF 7E001102", NativeBridge.CHEAT_AUTO)) // (an imported pair)
        assertEquals(1, NativeBridge.checkCheat("7E0010XX", NativeBridge.CHEAT_AUTO)[1])
        assertEquals(0, NativeBridge.loadRom(gba()))
        assertEquals(1, NativeBridge.checkCheat("9CBD-DDDD", NativeBridge.CHEAT_AUTO)[1]) // refused in a GBA game
    }

    @Test
    fun cheatsSurviveAStateLoad() {
        load(demo())
        val state = File(dir, "cheat.state")
        assertTrue(NativeBridge.saveState(state.path))
        assertEquals(0, NativeBridge.setCheats(arrayOf("700000:2A"), intArrayOf(3)))
        runFrames(10)
        assertEquals(0, NativeBridge.loadState(state.path))
        runFrames(200)
        assertEquals(0x2A, counterShown())
    }
}
