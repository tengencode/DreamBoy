package com.tengen.gbaemu

import android.view.KeyEvent
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class KeyMapTest {
    @Test
    fun everyMappedKeySetsItsButton() {
        val expected = mapOf(
            KeyEvent.KEYCODE_DPAD_UP to KeyMap.UP,
            KeyEvent.KEYCODE_DPAD_DOWN to KeyMap.DOWN,
            KeyEvent.KEYCODE_DPAD_LEFT to KeyMap.LEFT,
            KeyEvent.KEYCODE_DPAD_RIGHT to KeyMap.RIGHT,
            KeyEvent.KEYCODE_X to KeyMap.A,
            KeyEvent.KEYCODE_BUTTON_A to KeyMap.A,
            KeyEvent.KEYCODE_Z to KeyMap.B,
            KeyEvent.KEYCODE_BUTTON_B to KeyMap.B,
            KeyEvent.KEYCODE_A to KeyMap.L,
            KeyEvent.KEYCODE_BUTTON_L1 to KeyMap.L,
            KeyEvent.KEYCODE_S to KeyMap.R,
            KeyEvent.KEYCODE_BUTTON_R1 to KeyMap.R,
            KeyEvent.KEYCODE_ENTER to KeyMap.START,
            KeyEvent.KEYCODE_BUTTON_START to KeyMap.START,
            KeyEvent.KEYCODE_DEL to KeyMap.SELECT,
            KeyEvent.KEYCODE_BUTTON_SELECT to KeyMap.SELECT,
        )
        for ((key, bit) in expected) assertEquals("key $key", bit, KeyMap.bitFor(key))
    }

    @Test
    fun buttonBitsMatchTheCore() { /* GBA_KEY_* in core/include/gba.h */
        assertEquals(listOf(1, 2, 4, 8, 16, 32, 64, 128, 256, 512),
            listOf(KeyMap.A, KeyMap.B, KeyMap.SELECT, KeyMap.START, KeyMap.RIGHT, KeyMap.LEFT, KeyMap.UP, KeyMap.DOWN,
                KeyMap.R, KeyMap.L))
    }

    @Test
    fun pressAndReleaseChangeOnlyThatButton() {
        var mask = KeyMap.update(0, KeyEvent.KEYCODE_X, true)
        mask = KeyMap.update(mask, KeyEvent.KEYCODE_DPAD_UP, true)
        assertEquals(KeyMap.A or KeyMap.UP, mask)
        mask = KeyMap.update(mask, KeyEvent.KEYCODE_X, false)
        assertEquals(KeyMap.UP, mask)
    }

    @Test
    fun unmappedKeysChangeNothing() {
        assertEquals(0, KeyMap.bitFor(KeyEvent.KEYCODE_Q))
        assertEquals(KeyMap.UP, KeyMap.update(KeyMap.UP, KeyEvent.KEYCODE_Q, true))
    }

    @Test
    fun theControlsTableCoversEveryButtonOnceWithNames() {
        // every bit exactly once: 10 GBA buttons, fast-forward, rewind, Turbo A and Turbo B (18), X, Y and their turbos (21d)
        assertEquals(0x3FFFF, KeyMap.bindings.sumOf { it.bit })
        assertEquals(18, KeyMap.bindings.size)
        for (b in KeyMap.bindings) {
            val turbo = b.bit and KeyMap.TURBOS != 0 // unbound by default
            assertTrue(b.button, turbo || (b.keyboard.isNotEmpty() && b.gamepad.isNotEmpty()))
            for (code in b.keyboard.keys + b.gamepad.keys) assertTrue(b.button, KeyMap.bitFor(code) == b.bit)
        }
    }

    @Test
    fun xAndYHaveTheirDefaults() { // 21d
        assertEquals(KeyMap.X, KeyMap.bitFor(KeyEvent.KEYCODE_D))
        assertEquals(KeyMap.Y, KeyMap.bitFor(KeyEvent.KEYCODE_C))
        assertEquals(KeyMap.X, KeyMap.bitFor(KeyEvent.KEYCODE_BUTTON_X))
        assertEquals(KeyMap.Y, KeyMap.bitFor(KeyEvent.KEYCODE_BUTTON_Y))
    }

    @Test
    fun theTurbosOfXAndYAreUnbound() {
        for (bit in listOf(KeyMap.TURBO_X, KeyMap.TURBO_Y)) {
            val b = KeyMap.bindings.single { it.bit == bit }
            assertTrue(b.button, b.keyboard.isEmpty() && b.gamepad.isEmpty())
        }
    }

    /** 21d, review focus 1: 1.6.x's table, key for key. */
    @Test
    fun everyOldDefaultIsUnchanged() {
        val old = listOf(
            Triple(KeyMap.A, KeyEvent.KEYCODE_X, KeyEvent.KEYCODE_BUTTON_A), Triple(KeyMap.B, KeyEvent.KEYCODE_Z, KeyEvent.KEYCODE_BUTTON_B),
            Triple(KeyMap.TURBO_A, null, null), Triple(KeyMap.TURBO_B, null, null),
            Triple(KeyMap.L, KeyEvent.KEYCODE_A, KeyEvent.KEYCODE_BUTTON_L1), Triple(KeyMap.R, KeyEvent.KEYCODE_S, KeyEvent.KEYCODE_BUTTON_R1),
            Triple(KeyMap.START, KeyEvent.KEYCODE_ENTER, KeyEvent.KEYCODE_BUTTON_START),
            Triple(KeyMap.SELECT, KeyEvent.KEYCODE_DEL, KeyEvent.KEYCODE_BUTTON_SELECT),
            Triple(KeyMap.UP, KeyEvent.KEYCODE_DPAD_UP, KeyEvent.KEYCODE_DPAD_UP), Triple(KeyMap.DOWN, KeyEvent.KEYCODE_DPAD_DOWN, KeyEvent.KEYCODE_DPAD_DOWN),
            Triple(KeyMap.LEFT, KeyEvent.KEYCODE_DPAD_LEFT, KeyEvent.KEYCODE_DPAD_LEFT), Triple(KeyMap.RIGHT, KeyEvent.KEYCODE_DPAD_RIGHT, KeyEvent.KEYCODE_DPAD_RIGHT),
            Triple(KeyMap.FAST, KeyEvent.KEYCODE_F, KeyEvent.KEYCODE_BUTTON_R2), Triple(KeyMap.REWIND, KeyEvent.KEYCODE_R, KeyEvent.KEYCODE_BUTTON_L2))
        val snesOnly = KeyMap.X or KeyMap.Y or KeyMap.TURBO_X or KeyMap.TURBO_Y
        assertEquals(old, KeyMap.bindings.filter { it.bit and snesOnly == 0 }
            .map { Triple(it.bit, it.keyboard.keys.singleOrNull(), it.gamepad.keys.singleOrNull()) })
    }

    @Test
    fun theBitsAreTheCoresAndTheAppsOwn() { // SNES_KEY_X / SNES_KEY_Y (core_snes/include/snes.h), turbo.h
        assertEquals(listOf(0x4000, 0x8000, 0x10000, 0x20000), listOf(KeyMap.X, KeyMap.Y, KeyMap.TURBO_X, KeyMap.TURBO_Y))
        assertEquals(0xC3FF, KeyMap.CONSOLE_BUTTONS)
        assertEquals(0x33000, KeyMap.TURBOS)
    }

    @Test
    fun aBoundTurboKeyGivesItsBit() { // 18
        assertEquals(listOf("A", "B", "Turbo A", "Turbo B"), KeyMap.bindings.take(4).map { it.button })
        val k = KeyBindings(MemoryStore())
        try {
            k.assign(KeyMap.TURBO_A, KeyBindings.KEYBOARD, KeyEvent.KEYCODE_C)
            k.assign(KeyMap.TURBO_B, KeyBindings.CONTROLLER, KeyEvent.KEYCODE_BUTTON_Y)
            k.use()
            assertEquals(KeyMap.TURBO_A, KeyMap.bitFor(KeyEvent.KEYCODE_C))
            assertEquals(KeyMap.TURBO_B, KeyMap.bitFor(KeyEvent.KEYCODE_BUTTON_Y))
            assertEquals(KeyMap.TURBO_A or KeyMap.A, KeyMap.update(KeyMap.A, KeyEvent.KEYCODE_C, true))
        } finally {
            KeyBindings(MemoryStore()).use()
        }
    }

    @Test
    fun keyboardAndTouchButtonsAddUp() {
        assertEquals(KeyMap.A or KeyMap.UP or KeyMap.RIGHT, KeyMap.merge(KeyMap.A, KeyMap.UP or KeyMap.RIGHT))
        assertEquals(KeyMap.B, KeyMap.merge(KeyMap.B, KeyMap.B))
        assertEquals(0, KeyMap.merge(0, 0))
    }
}
