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
        assertEquals(14, KeyMap.keyboard.size) // X and Y too (21d)
        assertEquals(13, KeyMap.gamepad.size) // (Button Y was given to fast-forward, so Y has none)
        assertEquals("—", KeyBindings.keyName(k.key(KeyMap.TURBO_A, KeyBindings.KEYBOARD)))
    }

    /** 21d, review focus 1: a keys store written by 1.6.x (its [KeyBindings] writes these names). */
    @Test
    fun aKeyStoreFrom16xReadsAsBefore() {
        val store = MemoryStore()
        store.put("kbd.${KeyMap.A}", KeyEvent.KEYCODE_SPACE)
        store.put("kbd.${KeyMap.START}", KeyEvent.KEYCODE_X)
        store.put("pad.${KeyMap.A}", KeyEvent.KEYCODE_BUTTON_B)
        store.put("pad.${KeyMap.B}", KeyBindings.NONE)
        val k = KeyBindings(store)
        val changed = mapOf(KeyMap.A to KeyEvent.KEYCODE_SPACE, KeyMap.START to KeyEvent.KEYCODE_X)
        val changedPad = mapOf(KeyMap.A to KeyEvent.KEYCODE_BUTTON_B, KeyMap.B to KeyBindings.NONE)
        for (b in KeyMap.bindings) { // every other button, and X and Y: the defaults
            assertEquals(b.button, changed[b.bit] ?: b.keyboard.keys.firstOrNull() ?: KeyBindings.NONE, k.key(b.bit, KeyBindings.KEYBOARD))
            assertEquals(b.button, changedPad[b.bit] ?: b.gamepad.keys.firstOrNull() ?: KeyBindings.NONE, k.key(b.bit, KeyBindings.CONTROLLER))
        }
    }

    /** 21d, review focus 1: X's and Y's new default keys never take a key the player gave to another button. */
    @Test
    fun aKeyAlreadyGivenAwayStaysWhereItIs() {
        val store = MemoryStore()
        store.put("pad.${KeyMap.FAST}", KeyEvent.KEYCODE_BUTTON_X)
        store.put("kbd.${KeyMap.L}", KeyEvent.KEYCODE_D)
        val k = KeyBindings(store)
        k.use()
        assertEquals(KeyMap.FAST, KeyMap.bitFor(KeyEvent.KEYCODE_BUTTON_X))
        assertEquals(KeyMap.L, KeyMap.bitFor(KeyEvent.KEYCODE_D))
        for (device in listOf(KeyBindings.KEYBOARD, KeyBindings.CONTROLLER)) assertEquals(KeyBindings.NONE, k.key(KeyMap.X, device))
        assertEquals(KeyMap.Y, KeyMap.bitFor(KeyEvent.KEYCODE_C)) // Y's are free
        assertEquals(KeyMap.Y, KeyMap.bitFor(KeyEvent.KEYCODE_BUTTON_Y))
        k.assign(KeyMap.L, KeyBindings.KEYBOARD, KeyEvent.KEYCODE_A) // given back: X has its default again
        assertEquals(KeyEvent.KEYCODE_D, k.key(KeyMap.X, KeyBindings.KEYBOARD))
    }

    /** The two columns are read as one ([KeyMap.bitFor]): a gamepad that sends letters, set up in the Controller column. */
    @Test
    fun aKeyGivenAwayInTheOtherColumnStaysWhereItIsToo() {
        val store = MemoryStore()
        store.put("pad.${KeyMap.UP}", KeyEvent.KEYCODE_C)
        store.put("pad.${KeyMap.DOWN}", KeyEvent.KEYCODE_D)
        store.put("kbd.${KeyMap.FAST}", KeyEvent.KEYCODE_BUTTON_X)
        val k = KeyBindings(store)
        k.use()
        assertEquals(KeyMap.UP, KeyMap.bitFor(KeyEvent.KEYCODE_C))
        assertEquals(KeyMap.DOWN, KeyMap.bitFor(KeyEvent.KEYCODE_D))
        assertEquals(KeyMap.FAST, KeyMap.bitFor(KeyEvent.KEYCODE_BUTTON_X))
        assertEquals(KeyBindings.NONE, k.key(KeyMap.Y, KeyBindings.KEYBOARD))
        assertEquals(KeyMap.Y, KeyMap.bitFor(KeyEvent.KEYCODE_BUTTON_Y)) // free
        store.put("pad.${KeyMap.UP}", KeyEvent.KEYCODE_X) // the older buttons keep to their own column, as in 1.6
        assertEquals(KeyEvent.KEYCODE_X, k.key(KeyMap.A, KeyBindings.KEYBOARD))
    }

    @Test
    fun assigningXMovesTheKeyAsForAnyButton() {
        val k = KeyBindings(MemoryStore())
        k.assign(KeyMap.X, KeyBindings.KEYBOARD, KeyEvent.KEYCODE_Z) // Z was B's
        assertEquals(KeyBindings.NONE, k.key(KeyMap.B, KeyBindings.KEYBOARD))
        k.assign(KeyMap.R, KeyBindings.CONTROLLER, KeyEvent.KEYCODE_BUTTON_X) // … and X's default can be given away
        k.use()
        assertEquals(KeyMap.X, KeyMap.bitFor(KeyEvent.KEYCODE_Z))
        assertEquals(0, KeyMap.bitFor(KeyEvent.KEYCODE_D))
        assertEquals(KeyMap.R, KeyMap.bitFor(KeyEvent.KEYCODE_BUTTON_X))
        assertEquals(KeyBindings.NONE, k.key(KeyMap.X, KeyBindings.CONTROLLER))
    }

    @Test
    fun resetGivesXAndYTheirDefaults() {
        val k = KeyBindings(MemoryStore())
        k.assign(KeyMap.L, KeyBindings.KEYBOARD, KeyEvent.KEYCODE_D)
        k.assign(KeyMap.Y, KeyBindings.CONTROLLER, KeyEvent.KEYCODE_BUTTON_A)
        k.reset()
        assertEquals(KeyEvent.KEYCODE_D, k.key(KeyMap.X, KeyBindings.KEYBOARD))
        assertEquals(KeyEvent.KEYCODE_C, k.key(KeyMap.Y, KeyBindings.KEYBOARD))
        assertEquals(KeyEvent.KEYCODE_BUTTON_Y, k.key(KeyMap.Y, KeyBindings.CONTROLLER))
        assertEquals(KeyEvent.KEYCODE_BUTTON_A, k.key(KeyMap.A, KeyBindings.CONTROLLER))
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
