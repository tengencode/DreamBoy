package com.tengen.gbaemu

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class TouchLayoutTest {
    @Test
    fun aGameBoyGameHasItsOwnPictureShapeAndNoShoulderButtons() {
        val gb = TouchLayout(1080f, 1700f, 3f, sideways = false, console = Console.GB)
        assertEquals(TouchLayout.Box(0f, 0f, 1080f, 972f), gb.picture) // full width, 10:9
        assertEquals(TouchLayout.Box(0f, 0f, 1080f, 972f), gb.game)
        assertEquals(6, gb.buttons.size) // rewind, fast-forward, A, B, Select, Start
        assertTrue(gb.buttons.none { it.bit == KeyMap.L || it.bit == KeyMap.R })
        assertEquals(listOf(LayoutItem.PICTURE, LayoutItem.DPAD, LayoutItem.REWIND, LayoutItem.FAST, LayoutItem.A, LayoutItem.B,
            LayoutItem.SELECT, LayoutItem.START), gb.items)
        // where a GBA game has its L button, a finger presses nothing
        val gba = TouchLayout(1080f, 1700f, 3f, sideways = false)
        val l = gba.box(LayoutItem.L)
        assertEquals(KeyMap.L, gba.buttonsAt(l.cx, l.cy))
        assertEquals(8, gba.buttons.size)
        assertEquals(10, gba.items.size)
        val gbcSide = TouchLayout(2400f, 1080f, 3f, sideways = true, console = Console.GBC)
        assertEquals(0, gbcSide.buttonsAt(48f * 3, 20f * 3 + 16 * 3)) // L's place sideways
        assertEquals(TouchLayout.Box(600f, 0f, 1800f, 1080f), gbcSide.game) // 10:9 by the height
        val whole = TouchLayout(2400f, 1080f, 3f, true, fitMode = Settings.SIZE_INTEGER, console = Console.GB)
        assertEquals(TouchLayout.Box(640f, 36f, 1760f, 1044f), whole.game) // 7 x 160 by 7 x 144
        // every item of a Game Boy layout can be found, moved and is kept
        val moved = gb.with(LayoutItem.A, Place(0.5f, 0.8f, 1.5f))
        assertEquals(Console.GB, moved.console)
        assertEquals(LayoutItem.A, moved.itemAt(540f, 0.8f * 1700f))
        for (item in gb.items) assertEquals(item, gb.itemAt(gb.box(item).cx, gb.box(item).cy).takeIf { item != LayoutItem.PICTURE } ?: item)
    }

    private val density = 2.625f // Pixel 9
    private val upright = TouchLayout(1080f, 1700f, density, sideways = false)
    private val sideways = TouchLayout(2400f, 1080f, density, sideways = true)
    private val delta = 0.01f

    @Test
    fun sidewaysAGameBoyGameHasNoButtonOverTheGame() { // its picture is narrow: Select and Start go to the side bars
        val gb = TouchLayout(2400f, 1080f, 3f, sideways = true, console = Console.GB)
        assertTrue(gb.buttons.none { gb.overGame(it) })
        assertTrue(gb.box(LayoutItem.SELECT).right < gb.game.left && gb.box(LayoutItem.START).left > gb.game.right)
    }

    private fun TouchLayout.button(bit: Int) = buttons.first { it.bit == bit }

    @Test
    fun dpadGivesEightDirections() {
        val d = TouchLayout.Companion
        assertEquals(KeyMap.RIGHT, d.dpadDirection(10f, 0f))
        assertEquals(KeyMap.RIGHT or KeyMap.UP, d.dpadDirection(10f, -10f))
        assertEquals(KeyMap.UP, d.dpadDirection(0f, -10f))
        assertEquals(KeyMap.UP or KeyMap.LEFT, d.dpadDirection(-10f, -10f))
        assertEquals(KeyMap.LEFT, d.dpadDirection(-10f, 0f))
        assertEquals(KeyMap.LEFT or KeyMap.DOWN, d.dpadDirection(-10f, 10f))
        assertEquals(KeyMap.DOWN, d.dpadDirection(0f, 10f))
        assertEquals(KeyMap.DOWN or KeyMap.RIGHT, d.dpadDirection(10f, 10f))
        assertEquals(KeyMap.UP, d.dpadDirection(3f, -10f)) // 17° off up: still up
    }

    @Test
    fun dpadMiddleIsDeadAndItsEdgeWorks() {
        for (l in listOf(upright, sideways)) {
            assertEquals(0, l.buttonsAt(l.dpadX, l.dpadY))
            assertEquals(0, l.buttonsAt(l.dpadX + l.dpadRadius * 0.2f, l.dpadY))
            assertEquals(KeyMap.RIGHT, l.buttonsAt(l.dpadX + l.dpadRadius * 0.9f, l.dpadY))
            assertEquals(KeyMap.UP, l.buttonsAt(l.dpadX, l.dpadY - l.dpadRadius))
        }
    }

    @Test
    fun theMiddleOfEveryButtonPressesIt() {
        for (l in listOf(upright, sideways)) {
            assertEquals(8, l.buttons.size) // 6 GBA buttons, rewind, fast-forward
            for (b in l.buttons) assertEquals("${b.label} sideways=${l.sideways}", b.bit, l.buttonsAt(b.cx, b.cy))
        }
    }

    @Test
    fun theGapBetweenAAndBPressesNothing() {
        for (l in listOf(upright, sideways)) {
            val a = l.button(KeyMap.A)
            val b = l.button(KeyMap.B)
            assertEquals("sideways=${l.sideways}", 0, l.buttonsAt((a.cx + b.cx) / 2, (a.cy + b.cy) / 2))
        }
    }

    @Test
    fun buttonsStayInsideTheScreen() {
        for (l in listOf(upright, sideways)) {
            for (b in l.buttons) {
                assertTrue("${b.label}", b.left >= 0f && b.top >= 0f && b.right <= l.width && b.bottom <= l.height)
            }
            assertTrue(l.dpadX - l.dpadRadius >= 0f && l.dpadY + l.dpadRadius <= l.height)
        }
    }

    @Test
    fun farFromEverythingPressesNothing() {
        assertEquals(0, upright.buttonsAt(upright.width / 2, upright.picture.bottom / 2)) // the middle of the game
        assertEquals(0, sideways.buttonsAt(sideways.width / 2, sideways.height / 2))
    }

    @Test
    fun withNothingEditedTheLayoutIsTodays() {
        // upright: the picture full width at the top (3:2), the buttons where 4c put them in the area below it
        assertEquals(TouchLayout.Box(0f, 0f, 1080f, 720f), upright.picture)
        val a = upright.button(KeyMap.A) // 4c: area 1080×980, A at (1080 − 16dp − 36dp, dpadY − 28dp)
        assertEquals(943.5f, a.cx, delta)
        assertEquals(720f + 427f, a.cy, delta)
        assertEquals(189f, a.right - a.left, delta) // 72 dp
        // sideways: the picture's box is the whole screen (the game is fitted inside it), the buttons as in 4c
        assertEquals(TouchLayout.Box(0f, 0f, 2400f, 1080f), sideways.picture)
        val sa = sideways.button(KeyMap.A)
        assertEquals(2400f - 42f - 78.75f, sa.cx, delta)
        assertEquals(1080f * 0.45f, sa.cy, delta)
    }

    @Test
    fun aMovedButtonIsPressedAtItsNewPlaceAndNotTheOld() {
        val old = upright.button(KeyMap.A)
        val moved = upright.with(LayoutItem.A, Place(0.25f, 0.9f))
        val a = moved.button(KeyMap.A)
        assertEquals(270f, a.cx, delta)
        assertEquals(1530f, a.cy, delta)
        assertEquals(KeyMap.A, moved.buttonsAt(a.cx, a.cy))
        assertEquals(0, moved.buttonsAt(old.cx, old.cy))
    }

    @Test
    fun aMovedDpadWorksWhereItIs() {
        val moved = sideways.with(LayoutItem.DPAD, Place(0.5f, 0.5f, 1.5f))
        assertEquals(1200f, moved.dpadX, delta)
        assertEquals(540f, moved.dpadY, delta)
        assertEquals(sideways.dpadRadius * 1.5f, moved.dpadRadius, delta)
        assertEquals(KeyMap.UP, moved.buttonsAt(1200f, 540f - moved.dpadRadius * 0.8f))
    }

    @Test
    fun movingKeepsThingsInsideTheScreenAndTheSizeWithinHalfToDouble() {
        val edge = upright.with(LayoutItem.A, Place(1.3f, -0.4f))
        val a = edge.button(KeyMap.A)
        assertEquals(1080f, a.right, delta)
        assertEquals(0f, a.top, delta)
        val big = upright.with(LayoutItem.B, Place(0.5f, 0.8f, 5f))
        assertEquals(2f, big.place(LayoutItem.B).scale, delta)
        assertEquals(378f, big.button(KeyMap.B).right - big.button(KeyMap.B).left, delta) // 2 × 72 dp, still round
        val small = upright.with(LayoutItem.START, Place(0.5f, 0.8f, 0.1f))
        val s = small.button(KeyMap.START)
        assertEquals(0.5f, small.place(LayoutItem.START).scale, delta)
        assertEquals(105f, s.right - s.left, delta) // half of 80 dp
        assertEquals(42f, s.bottom - s.top, delta) // half of 32 dp: the shape kept
    }

    @Test
    fun thePictureCanBeMovedAndShrunk() {
        val l = upright.with(LayoutItem.PICTURE, Place(0.5f, 0.25f, 0.5f))
        assertEquals(TouchLayout.Box(270f, 245f, 810f, 605f), l.picture)
        val tooBig = sideways.with(LayoutItem.PICTURE, Place(0.9f, 0.5f, 1.5f)) // bigger than the screen: no bigger
        assertEquals(TouchLayout.Box(0f, 0f, 2400f, 1080f), tooBig.picture)
    }

    @Test
    fun buttonsOverThePictureAreSeeThrough() {
        assertTrue(upright.buttons.none { upright.overPicture(it) }) // on black below the picture: solid
        assertFalse(upright.dpadOverPicture)
        assertTrue(sideways.buttons.all { sideways.overPicture(it) }) // over the whole-screen box: see-through
        val moved = upright.with(LayoutItem.A, Place(0.5f, 0.2f))
        assertTrue(moved.overPicture(moved.button(KeyMap.A)))
        assertFalse(moved.overPicture(moved.button(KeyMap.B)))
    }

    @Test
    fun theEditorFindsTheItemUnderAFinger() {
        val a = upright.button(KeyMap.A)
        assertEquals(LayoutItem.A, upright.itemAt(a.cx, a.cy))
        assertEquals(LayoutItem.DPAD, upright.itemAt(upright.dpadX, upright.dpadY))
        assertEquals(LayoutItem.PICTURE, upright.itemAt(540f, 300f))
        assertNull(upright.itemAt(540f, 1690f)) // black, below Select and Start
        assertEquals(LayoutItem.A, sideways.itemAt(sideways.button(KeyMap.A).cx, sideways.button(KeyMap.A).cy)) // buttons before the picture
    }

    @Test
    fun aPlaceIsWhereTheItemIsNow() {
        val a = upright.button(KeyMap.A)
        val p = upright.place(LayoutItem.A)
        assertEquals(a.cx / 1080f, p.x, 0.0001f)
        assertEquals(a.cy / 1700f, p.y, 0.0001f)
        assertEquals(1f, p.scale, 0.0001f)
        val again = upright.with(LayoutItem.A, p).button(KeyMap.A) // nothing moves
        assertEquals(a.cx, again.cx, delta)
        assertEquals(a.cy, again.cy, delta)
        assertEquals(a.right - a.left, again.right - again.left, delta)
    }

    @Test
    fun theGameInsideThePicturesBoxFollowsTheSizeMode() { // 8b: which buttons are over the game itself
        assertEquals(TouchLayout.Box(390f, 0f, 2010f, 1080f), sideways.game) // 2400 x 1080: the height is the limit
        assertEquals(TouchLayout.Box(480f, 60f, 1920f, 1020f), TouchLayout(2400f, 1080f, density, true, fitMode = Settings.SIZE_INTEGER).game)
        assertEquals(sideways.picture, TouchLayout(2400f, 1080f, density, true, fitMode = Settings.SIZE_STRETCH).game)
        assertEquals(upright.picture, upright.game) // upright the box is 3:2 already
    }

    @Test
    fun sidewaysOnlySelectAndStartAreOverTheGame() {
        assertFalse(sideways.dpadOverGame)
        for (b in sideways.buttons) {
            assertEquals(b.label, b.bit == KeyMap.SELECT || b.bit == KeyMap.START, sideways.overGame(b))
            assertTrue(sideways.overPicture(b)) // the box is the whole screen: Plain draws them all see-through
        }
        val moved = sideways.with(LayoutItem.A, Place(0.5f, 0.5f))
        assertTrue(moved.overGame(moved.button(KeyMap.A)))
    }

    @Test
    fun turboButtonsOnlyWhenSwitchedOn() {
        for (console in listOf(Console.GBA, Console.GB)) for (side in listOf(false, true)) {
            val w = if (side) 2400f else 1080f
            val h = if (side) 1080f else 2400f
            val off = TouchLayout(w, h, density, side, console = console)
            assertTrue(off.buttons.none { it.bit == KeyMap.TURBO_A || it.bit == KeyMap.TURBO_B })
            assertFalse(LayoutItem.TURBO_A in off.items || LayoutItem.TURBO_B in off.items)
            val on = TouchLayout(w, h, density, side, console = console, turbo = true)
            assertEquals(off.buttons.size + 2, on.buttons.size)
            assertEquals(off.items + listOf(LayoutItem.TURBO_A, LayoutItem.TURBO_B), on.items)
            for (b in off.buttons) assertEquals(b, on.button(b.bit)) // nothing else moves
        }
    }

    @Test
    fun turboButtonsSitNearAAndBAndOverlapNothing() {
        val screens = listOf(Triple(1080f, 2400f, 2.625f), Triple(720f, 1280f, 2f), Triple(2400f, 1080f, 2.625f))
        for ((w, h, d) in screens) for (console in listOf(Console.GBA, Console.GB)) {
            val l = TouchLayout(w, h, d, sideways = w > h, console = console, turbo = true)
            val what = "${w}x$h $console"
            val a = l.button(KeyMap.A)
            val aRadius = (a.right - a.left) / 2
            for ((turbo, near) in listOf(KeyMap.TURBO_A to KeyMap.A, KeyMap.TURBO_B to KeyMap.B)) {
                val t = l.button(turbo)
                val n = l.button(near)
                assertTrue(what, t.round)
                assertEquals(what, 0.7f * aRadius, (t.right - t.left) / 2, delta)
                assertTrue(what, kotlin.math.hypot(t.cx - n.cx, t.cy - n.cy) <= 2.5f * aRadius)
                assertTrue(what, t.left >= 0f && t.top >= 0f && t.right <= w && t.bottom <= h)
            }
            val boxes = (l.items - LayoutItem.PICTURE).map { it to l.box(it) }
            for ((i, x) in boxes.withIndex()) for ((y, yb) in boxes.drop(i + 1)) {
                assertFalse("$what ${x.first} overlaps $y", x.second.overlaps(yb))
            }
            if (!l.sideways) assertFalse(what, l.box(LayoutItem.TURBO_A).overlaps(l.picture))
        }
    }

    @Test
    fun aTurboButtonPressesItsBit() {
        for (l in listOf(TouchLayout(1080f, 2400f, density, false, turbo = true), TouchLayout(2400f, 1080f, density, true, turbo = true))) {
            val ta = l.button(KeyMap.TURBO_A)
            val tb = l.button(KeyMap.TURBO_B)
            assertEquals(KeyMap.TURBO_A, l.buttonsAt(ta.cx, ta.cy))
            assertEquals(KeyMap.TURBO_B, l.buttonsAt(tb.cx, tb.cy))
            assertEquals(KeyMap.A, l.buttonsAt(l.button(KeyMap.A).cx, l.button(KeyMap.A).cy)) // A is still A
        }
    }

    @Test
    fun turboItemsCanBeEdited() {
        val l = TouchLayout(1080f, 2400f, density, false, console = Console.GB, turbo = true)
        assertEquals(LayoutItem.TURBO_A, l.itemAt(l.box(LayoutItem.TURBO_A).cx, l.box(LayoutItem.TURBO_A).cy))
        val moved = l.with(LayoutItem.TURBO_B, Place(0.5f, 0.6f, 2f))
        assertTrue(moved.turbo) // with() keeps the switch
        val tb = moved.button(KeyMap.TURBO_B)
        assertEquals(540f, tb.cx, delta)
        assertEquals(1440f, tb.cy, delta)
        assertEquals(2f, moved.place(LayoutItem.TURBO_B).scale, 0.0001f)
        assertEquals(KeyMap.TURBO_B, moved.buttonsAt(540f, 1440f))
        // switched off, an edit for them is kept but nothing is drawn
        assertTrue(TouchLayout(1080f, 2400f, density, false, moved.edits).buttons.none { it.bit == KeyMap.TURBO_B })
    }

    /** 19b: the NES layout's defaults on common screens: no shoulders, inside the screen, nothing overlapping, 8:7. */
    @Test
    fun nesDefaultsFitAndHaveNoShoulders() {
        val screens = listOf(Triple(1080f, 2400f, 2.625f), Triple(720f, 1280f, 2f), Triple(2400f, 1080f, 2.625f))
        for ((w, h, d) in screens) for (turbo in listOf(false, true)) {
            val l = TouchLayout(w, h, d, sideways = w > h, console = Console.NES, turbo = turbo)
            val what = "${w}x$h turbo $turbo"
            assertFalse(what, LayoutItem.L in l.items || LayoutItem.R in l.items)
            assertTrue(what, l.buttons.none { it.bit == KeyMap.L || it.bit == KeyMap.R })
            val boxes = (l.items - LayoutItem.PICTURE).map { it to l.box(it) }
            for ((item, b) in boxes) assertTrue("$what $item", b.left >= 0f && b.top >= 0f && b.right <= w && b.bottom <= h)
            for ((i, x) in boxes.withIndex()) for ((y, yb) in boxes.drop(i + 1)) {
                assertFalse("$what ${x.first} overlaps $y", x.second.overlaps(yb))
            }
            assertEquals(what, 256f / 224f, (l.game.right - l.game.left) / (l.game.bottom - l.game.top), 0.01f)
            if (!l.sideways) {
                assertEquals(what, TouchLayout.Box(0f, 0f, w, (w * 224 / 256).toInt().toFloat()), l.game)
            }
        }
    }

    @Test
    fun aWholeStepNesPictureIs4x() {
        val l = TouchLayout(1080f, 2400f, density, false, fitMode = Settings.SIZE_INTEGER, console = Console.NES)
        assertEquals(1024f, l.game.right - l.game.left)
        assertEquals(896f, l.game.bottom - l.game.top)
    }

    @Test
    fun segaDefaultsFitAndHaveNoSelectOrShoulders() {
        val screens = listOf(Triple(1080f, 2400f, 2.625f), Triple(720f, 1280f, 2f), Triple(2400f, 1080f, 2.625f))
        for (console in listOf(Console.SMS, Console.GG)) for ((w, h, d) in screens) for (turbo in listOf(false, true)) {
            val l = TouchLayout(w, h, d, sideways = w > h, console = console, turbo = turbo)
            val what = "$console ${w}x$h turbo $turbo"
            for (gone in listOf(LayoutItem.L, LayoutItem.R, LayoutItem.SELECT)) assertFalse("$what $gone", gone in l.items)
            assertTrue(what, l.buttons.none { it.bit == KeyMap.L || it.bit == KeyMap.R || it.bit == KeyMap.SELECT })
            val boxes = (l.items - LayoutItem.PICTURE).map { it to l.box(it) }
            for ((item, b) in boxes) assertTrue("$what $item", b.left >= 0f && b.top >= 0f && b.right <= w && b.bottom <= h)
            for ((i, x) in boxes.withIndex()) for ((y, yb) in boxes.drop(i + 1)) {
                assertFalse("$what ${x.first} overlaps $y", x.second.overlaps(yb))
            }
            if (!l.sideways) {
                val tall = (w * console.frameHeight / console.frameWidth).toInt().toFloat()
                assertEquals(what, TouchLayout.Box(0f, 0f, w, tall), l.game)
            }
        }
    }

    @Test
    fun segaButtonsAreLabelled1And2() {
        for (console in listOf(Console.SMS, Console.GG, Console.SG)) {
            val l = TouchLayout(1080f, 2400f, 2.625f, false, console = console, turbo = true)
            assertEquals(listOf("2", "2"), l.buttons.filter { it.bit == KeyMap.A || it.bit == KeyMap.TURBO_A }.map { it.label })
            assertEquals(listOf("1", "1"), l.buttons.filter { it.bit == KeyMap.B || it.bit == KeyMap.TURBO_B }.map { it.label })
            assertEquals("START", l.buttons.single { it.bit == KeyMap.START }.label)
            assertEquals(listOf("Button 2", "Button 1", "Turbo 2", "Turbo 1"),
                listOf(LayoutItem.A, LayoutItem.B, LayoutItem.TURBO_A, LayoutItem.TURBO_B).map { it.label(console) })
        }
    }

    @Test
    fun nintendoLabelsAreUnchanged() {
        for (console in listOf(Console.GBA, Console.GB, Console.GBC, Console.NES)) {
            val l = TouchLayout(1080f, 2400f, 2.625f, false, console = console, turbo = true)
            assertEquals(listOf("A", "A"), l.buttons.filter { it.bit == KeyMap.A || it.bit == KeyMap.TURBO_A }.map { it.label })
            assertEquals(listOf("B", "B"), l.buttons.filter { it.bit == KeyMap.B || it.bit == KeyMap.TURBO_B }.map { it.label })
            assertEquals("SELECT", l.buttons.single { it.bit == KeyMap.SELECT }.label)
            assertEquals(LayoutItem.entries.map { it.label }, LayoutItem.entries.map { it.label(console) })
        }
    }

    @Test
    fun aWholeStepMasterSystemPictureIs4x() {
        val l = TouchLayout(1080f, 2400f, density, false, fitMode = Settings.SIZE_INTEGER, console = Console.SMS)
        assertEquals(1024f, l.game.right - l.game.left)
        assertEquals(768f, l.game.bottom - l.game.top)
    }
}
