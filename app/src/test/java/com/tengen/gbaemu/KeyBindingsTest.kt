package com.tengen.gbaemu

import android.view.KeyEvent
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Test

class KeyBindingsTest {
    @After
    fun backToTheDefaults() = KeyBindings(MemoryStore()).use() // KeyMap is shared by every test

    @Test
    fun theDefaultsAreTheKeysOfMilestone4() {
        val k = KeyBindings(MemoryStore())
        for (b in KeyMap.bindings) {
            assertEquals(b.button, b.keyboard.keys.firstOrNull() ?: KeyBindings.NONE, k.key(b.bit, KeyBindings.KEYBOARD))
            assertEquals(b.button, b.gamepad.keys.firstOrNull() ?: KeyBindings.NONE, k.key(b.bit, KeyBindings.CONTROLLER))
        }
    }

    @Test
    fun oldBindingsStayAndTurboIsUnbound() { // 18: a keys store written by 1.3.0
        val store = MemoryStore()
        store.put("kbd.${KeyMap.A}", KeyEvent.KEYCODE_SPACE)
        store.put("pad.${KeyMap.FAST}", KeyEvent.KEYCODE_BUTTON_Y)
        val k = KeyBindings(store)
        assertEquals(KeyEvent.KEYCODE_SPACE, k.key(KeyMap.A, KeyBindings.KEYBOARD))
        assertEquals(KeyEvent.KEYCODE_BUTTON_Y, k.key(KeyMap.FAST, KeyBindings.CONTROLLER))
        assertEquals(KeyEvent.KEYCODE_Z, k.key(KeyMap.B, KeyBindings.KEYBOARD))
        assertEquals(KeyEvent.KEYCODE_ENTER, k.key(KeyMap.START, KeyBindings.KEYBOARD))
        assertEquals(KeyEvent.KEYCODE_BUTTON_A, k.key(KeyMap.A, KeyBindings.CONTROLLER))
        for (bit in listOf(KeyMap.TURBO_A, KeyMap.TURBO_B)) for (device in listOf(KeyBindings.KEYBOARD, KeyBindings.CONTROLLER)) {
            assertEquals(KeyBindings.NONE, k.key(bit, device))
        }
        k.use()
        assertEquals(KeyMap.A, KeyMap.bitFor(KeyEvent.KEYCODE_SPACE))
        assertEquals(0, KeyMap.bitFor(KeyBindings.NONE)) // an unbound button is in neither map
        assertEquals(12, KeyMap.keyboard.size)
        assertEquals(12, KeyMap.gamepad.size)
        assertEquals("—", KeyBindings.keyName(k.key(KeyMap.TURBO_A, KeyBindings.KEYBOARD)))
    }

    @Test
    fun turboCanBeBoundAndTakesTheKeyFromAnother() { // 18
        val store = MemoryStore()
        val k = KeyBindings(store)
        k.assign(KeyMap.TURBO_A, KeyBindings.KEYBOARD, KeyEvent.KEYCODE_X) // X was A's
        assertEquals(KeyEvent.KEYCODE_X, k.key(KeyMap.TURBO_A, KeyBindings.KEYBOARD))
        assertEquals(KeyBindings.NONE, k.key(KeyMap.A, KeyBindings.KEYBOARD))
        k.assign(KeyMap.B, KeyBindings.KEYBOARD, KeyEvent.KEYCODE_X) // and back from Turbo A
        assertEquals(KeyBindings.NONE, k.key(KeyMap.TURBO_A, KeyBindings.KEYBOARD))
        k.assign(KeyMap.TURBO_B, KeyBindings.CONTROLLER, KeyEvent.KEYCODE_BUTTON_X)
        KeyBindings(store).use()
        assertEquals(KeyMap.TURBO_B, KeyMap.bitFor(KeyEvent.KEYCODE_BUTTON_X))
        assertEquals(KeyMap.B, KeyMap.bitFor(KeyEvent.KEYCODE_X))
        k.reset()
        assertEquals(KeyBindings.NONE, k.key(KeyMap.TURBO_B, KeyBindings.CONTROLLER))
    }

    @Test
    fun aKeyAlreadyUsedMovesAndLeavesItsOldButtonEmpty() {
        val k = KeyBindings(MemoryStore())
        k.assign(KeyMap.B, KeyBindings.KEYBOARD, KeyEvent.KEYCODE_X) // X was A's
        assertEquals(KeyEvent.KEYCODE_X, k.key(KeyMap.B, KeyBindings.KEYBOARD))
        assertEquals(KeyBindings.NONE, k.key(KeyMap.A, KeyBindings.KEYBOARD))
        assertEquals(KeyEvent.KEYCODE_BUTTON_A, k.key(KeyMap.A, KeyBindings.CONTROLLER)) // the other column untouched
        k.assign(KeyMap.A, KeyBindings.CONTROLLER, KeyEvent.KEYCODE_BUTTON_Y) // a new key: nothing else changes
        assertEquals(KeyEvent.KEYCODE_BUTTON_Y, k.key(KeyMap.A, KeyBindings.CONTROLLER))
        assertEquals(KeyEvent.KEYCODE_BUTTON_B, k.key(KeyMap.B, KeyBindings.CONTROLLER))
    }

    @Test
    fun theKeysAreSavedResetAndUsedByKeyMap() {
        val store = MemoryStore()
        val k = KeyBindings(store)
        k.assign(KeyMap.START, KeyBindings.KEYBOARD, KeyEvent.KEYCODE_SPACE)
        k.assign(KeyMap.FAST, KeyBindings.CONTROLLER, KeyEvent.KEYCODE_BUTTON_Y)
        val again = KeyBindings(store)
        assertEquals(KeyEvent.KEYCODE_SPACE, again.key(KeyMap.START, KeyBindings.KEYBOARD))
        again.use()
        assertEquals(KeyMap.START, KeyMap.bitFor(KeyEvent.KEYCODE_SPACE))
        assertEquals(0, KeyMap.bitFor(KeyEvent.KEYCODE_ENTER)) // no longer Start
        assertEquals(KeyMap.FAST, KeyMap.bitFor(KeyEvent.KEYCODE_BUTTON_Y))
        assertEquals(0, KeyMap.bitFor(KeyEvent.KEYCODE_BUTTON_R2))
        again.reset()
        again.use()
        assertEquals(KeyEvent.KEYCODE_ENTER, KeyBindings(store).key(KeyMap.START, KeyBindings.KEYBOARD))
        assertEquals(KeyMap.START, KeyMap.bitFor(KeyEvent.KEYCODE_ENTER))
    }

    @Test
    fun onlyKeyboardKeysForFastForwardAndRewindGoThroughTheRepeatFilter() {
        val k = KeyBindings(MemoryStore())
        k.use()
        assertEquals(true, KeyMap.isKeyboardExtra(KeyEvent.KEYCODE_F))
        k.assign(KeyMap.FAST, KeyBindings.KEYBOARD, KeyEvent.KEYCODE_G)
        k.use()
        assertEquals(false, KeyMap.isKeyboardExtra(KeyEvent.KEYCODE_F))
        assertEquals(true, KeyMap.isKeyboardExtra(KeyEvent.KEYCODE_G))
        assertEquals(false, KeyMap.isKeyboardExtra(KeyEvent.KEYCODE_BUTTON_R2))
    }
}
