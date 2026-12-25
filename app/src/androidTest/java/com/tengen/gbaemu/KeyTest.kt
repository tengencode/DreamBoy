package com.tengen.gbaemu

import android.view.KeyEvent
import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith

/** Buttons reach the game — even a tap shorter than a frame (the phone emulator sends letter keys that way). */
@RunWith(AndroidJUnit4::class)
class KeyTest {
    @After
    fun stopSession() = NativeBridge.stop()

    private fun startGame() {
        assertEquals(0, NativeBridge.loadRom(TestRoms.rom("tonc/m7_demo.gba")))
        NativeBridge.start()
        Thread.sleep(300)
    }

    @Test
    fun aTapShorterThanAFrameReachesTheGame() {
        startGame()
        repeat(20) {
            NativeBridge.debugKeysSeen() // forget what came before
            NativeBridge.setKeys(KeyMap.A)
            NativeBridge.setKeys(0)
            Thread.sleep(50) // three frames
            assertEquals("tap ${it + 1}", KeyMap.A, NativeBridge.debugKeysSeen())
        }
    }

    @Test
    fun aHeldButtonIsSeenAndAReleasedOneIsNot() {
        startGame()
        NativeBridge.setKeys(KeyMap.UP)
        Thread.sleep(100)
        NativeBridge.debugKeysSeen()
        Thread.sleep(100)
        assertEquals("held", KeyMap.UP, NativeBridge.debugKeysSeen())
        NativeBridge.setKeys(0)
        Thread.sleep(100)
        NativeBridge.debugKeysSeen()
        Thread.sleep(100)
        assertEquals("released", 0, NativeBridge.debugKeysSeen())
    }

    /** What the running game sees while a keyboard key is held, by the app's own path from the key to the game. */
    private fun seenWhileHeld(keyCode: Int): Int {
        NativeBridge.setKeys(KeyMap.update(0, keyCode, true))
        Thread.sleep(100)
        NativeBridge.debugKeysSeen()
        Thread.sleep(100)
        return NativeBridge.debugKeysSeen().also { NativeBridge.setKeys(0) }
    }

    @Test
    fun theDKeyReachesAnSnesGameAsX() { // 21d
        assertEquals(0, NativeBridge.loadGame(TestRoms.rom("../own_roms/snes_demo.sfc"), null, NativeBridge.CONSOLE_SNES))
        NativeBridge.start()
        Thread.sleep(300)
        assertEquals(1 shl 14, seenWhileHeld(KeyEvent.KEYCODE_D))
        assertEquals(1 shl 15, seenWhileHeld(KeyEvent.KEYCODE_BUTTON_Y))
    }

    @Test
    fun xDoesNothingInAGbaGame() { // 21d
        startGame()
        assertEquals(0, seenWhileHeld(KeyEvent.KEYCODE_D))
        assertEquals("the game still gets its own", KeyMap.L, seenWhileHeld(KeyEvent.KEYCODE_A))
    }

    @Test
    fun turboAReachesTheGameAsA() {
        startGame()
        NativeBridge.setKeys(KeyMap.TURBO_A)
        Thread.sleep(100) // six frames: on and off at every speed
        val seen = NativeBridge.debugKeysSeen()
        NativeBridge.setKeys(0)
        assertEquals("A pressed", KeyMap.A, seen and KeyMap.A)
        assertEquals("the turbo bit stays in the app", 0, seen and KeyMap.TURBO_A)
    }
}
