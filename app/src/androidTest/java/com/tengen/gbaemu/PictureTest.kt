package com.tengen.gbaemu

import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith

/** The real OpenGL drawing code, read back pixel by pixel. */
@RunWith(AndroidJUnit4::class)
class PictureTest {
    /** A frame where neighbouring pixels differ in every channel; white and black included. */
    private val frame = ShortArray(240 * 160) { i ->
        val x = i % 240
        val y = i / 240
        ((x * 7 + y * 3) and 31 or (((x + y * 5) and 31) shl 5) or (((x * 3 + y) and 31) shl 10)).toShort()
    }.also {
        it[0] = 0x7FFF
        it[1] = 0
    }

    /** BGR555 → the RGBA int glReadPixels gives: each 5-bit channel c becomes (c << 3) | (c >> 2). */
    private fun rgba(p: Short): Int {
        val v = p.toInt() and 0x7FFF
        fun ch(c: Int) = (c shl 3) or (c shr 2)
        return ch(v and 31) or (ch((v shr 5) and 31) shl 8) or (ch((v shr 10) and 31) shl 16) or (0xFF shl 24)
    }

    private val black = 0xFF shl 24

    @Test
    fun doubleSizeGivesEachGbaPixelA2x2Block() {
        val out = NativeBridge.debugDrawFrame(frame, 480, 320)
        assertNotNull("offscreen OpenGL ES 3 drawing failed", out)
        for (y in 0 until 320) for (x in 0 until 480) {
            assertEquals("pixel ($x, $y)", rgba(frame[(y / 2) * 240 + x / 2]), out!![y * 480 + x])
        }
    }

    @Test
    fun wideSurfaceGetsBlackBarsAndACentredPicture() {
        val out = NativeBridge.debugDrawFrame(frame, 720, 320)
        assertNotNull("offscreen OpenGL ES 3 drawing failed", out)
        for (y in 0 until 320) for (x in 0 until 720) {
            val want = if (x < 120 || x >= 600) black else rgba(frame[(y / 2) * 240 + (x - 120) / 2])
            assertEquals("pixel ($x, $y)", want, out!![y * 720 + x])
        }
    }

    @Test
    fun theBarsAreTheSkinsBodyColour() { // 8b: Ice's body A9D3EA round the picture
        val ice = Skins.byId("ice").body
        val out = NativeBridge.debugDrawFrameOn(frame, 720, 320, Settings.SIZE_FIT, false, ice)
        assertNotNull("offscreen OpenGL ES 3 drawing failed", out)
        val iceRgba = 0xA9 or (0xD3 shl 8) or (0xEA shl 16) or (0xFF shl 24)
        for (y in 0 until 320) for (x in 0 until 720) {
            val want = if (x < 120 || x >= 600) iceRgba else rgba(frame[(y / 2) * 240 + (x - 120) / 2])
            assertEquals("pixel ($x, $y)", want, out!![y * 720 + x])
        }
    }

    // ---- colour correction and screen filters (milestone 18) ----

    /** Every BGR555 colour once (0..32767), then black, in one 240x160 frame. */
    private val allColours = ShortArray(240 * 160) { i -> if (i < 32768) i.toShort() else 0 }

    private fun look(pixels: ShortArray, w: Int, h: Int, colour: Int, filter: Int): IntArray {
        val out = NativeBridge.debugDrawFrameLook(pixels, w, h, Settings.SIZE_FIT, false, black, colour, filter)
        assertNotNull("offscreen OpenGL ES 3 drawing failed", out)
        return out!!
    }

    private fun ch(p: Int, shift: Int) = (p shr shift) and 0xFF

    /** ares' GBA screen (gba/ppu/color.cpp): the plan's "Decisions settled here", 0..1 per channel. */
    private fun gbaModel(p: Int): DoubleArray {
        fun lin(c: Int) = Math.pow(c / 31.0, 4.0)
        val r = lin(p and 31); val g = lin((p shr 5) and 31); val b = lin((p shr 10) and 31)
        val k = 59683.0 / 65535.0
        fun out(v: Double) = (Math.pow(v / 255.0, 1 / 2.2) * k).coerceIn(0.0, 1.0)
        return doubleArrayOf(out(240 * r + 50 * g), out(10 * r + 230 * g + 30 * b), out(50 * r + 10 * g + 220 * b))
    }

    /** ares' Game Boy Color screen (gb/ppu/color.cpp). */
    private fun gbcModel(p: Int): DoubleArray {
        val r = p and 31; val g = (p shr 5) and 31; val b = (p shr 10) and 31
        fun out(v: Int) = minOf(960, v) / 1023.0
        return doubleArrayOf(out(26 * r + 4 * g + 2 * b), out(24 * g + 8 * b), out(6 * r + 4 * g + 22 * b))
    }

    private fun assertNear(what: String, want: DoubleArray, got: Int) {
        for (i in 0..2) {
            val w = Math.round(want[i] * 255).toInt()
            assertTrue("$what channel $i: want $w got ${ch(got, i * 8)}", Math.abs(w - ch(got, i * 8)) <= 2)
        }
    }

    @Test
    fun withBothOffTheOutputIsAsBefore() {
        val out = look(allColours, 240, 160, NativeBridge.COLOUR_NONE, NativeBridge.FILTER_NONE)
        for (i in 0 until 240 * 160) assertEquals("pixel $i", rgba(allColours[i]), out[i])
    }

    @Test
    fun gbaCorrectionFollowsTheModel() {
        val out = look(allColours, 240, 160, NativeBridge.COLOUR_GBA, NativeBridge.FILTER_NONE)
        for (i in 0 until 32768) assertNear("colour $i", gbaModel(i), out[i])
    }

    @Test
    fun gbcCorrectionFollowsTheModel() {
        val out = look(allColours, 240, 160, NativeBridge.COLOUR_GBC, NativeBridge.FILTER_NONE)
        for (i in 0 until 32768) assertNear("colour $i", gbcModel(i), out[i])
    }

    private val grey = 132 or (132 shl 8) or (132 shl 16) or black // 0x4210: each channel 16 → 132
    private val greyGrid = 99 or (99 shl 8) or (99 shl 16) or black // round(132 × 0.75)

    @Test
    fun lcdGridDarkensTheFirstRowAndColumnOfEachCell() {
        for ((fw, fh) in listOf(240 to 160, 160 to 144)) { // GBA at 960x640, Game Boy at 640x576: 4 screen pixels a cell
            val w = fw * 4; val h = fh * 4
            val out = look(ShortArray(fw * fh) { 0x4210 }, w, h, NativeBridge.COLOUR_NONE, NativeBridge.FILTER_GRID)
            for (y in 0 until h) for (x in 0 until w) {
                val want = if (x % 4 == 0 || y % 4 == 0) greyGrid else grey
                assertEquals("${fw}x$fh pixel ($x, $y)", want, out[y * w + x])
            }
        }
    }

    @Test
    fun scanlinesDarkenTheLowerHalfOfEachRow() {
        val out = look(ShortArray(240 * 160) { 0x4210 }, 960, 640, NativeBridge.COLOUR_NONE, NativeBridge.FILTER_SCANLINES)
        val dark = 92 or (92 shl 8) or (92 shl 16) or black // round(132 × 0.70)
        for (y in 0 until 640) for (x in 0 until 960) {
            assertEquals("pixel ($x, $y)", if (y % 4 >= 2) dark else grey, out[y * 960 + x])
        }
    }

    @Test
    fun filtersFadeOutWhenPixelsAreSmall() { // 2 screen pixels a game pixel: no filter, no moiré
        val none = look(frame, 480, 320, NativeBridge.COLOUR_NONE, NativeBridge.FILTER_NONE)
        for (f in listOf(NativeBridge.FILTER_GRID, NativeBridge.FILTER_SCANLINES)) {
            assertArrayEquals("filter $f", none, look(frame, 480, 320, NativeBridge.COLOUR_NONE, f))
        }
    }

    @Test
    fun correctionComesBeforeTheFilter() {
        val out = look(ShortArray(240 * 160) { 0x4210 }, 960, 640, NativeBridge.COLOUR_GBA, NativeBridge.FILTER_GRID)
        val corrected = gbaModel(0x4210)
        assertNear("cell corner", DoubleArray(3) { corrected[it] * 0.75 }, out[0])
        assertNear("cell inside", corrected, out[960 + 1])
    }
}
