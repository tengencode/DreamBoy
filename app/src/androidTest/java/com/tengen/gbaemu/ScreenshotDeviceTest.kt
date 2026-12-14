package com.tengen.gbaemu

import android.content.ContentUris
import android.graphics.BitmapFactory
import android.provider.MediaStore
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith

/** Screenshots (milestone 18): the frame drawn by the real shader at 4x, saved to Pictures/DreamBoy. */
@RunWith(AndroidJUnit4::class)
class ScreenshotDeviceTest {
    /** A made-up frame where neighbouring pixels differ in every channel. */
    private fun frame(w: Int, h: Int) = ShortArray(w * h) { i ->
        val x = i % w
        val y = i / w
        ((x * 7 + y * 3) and 31 or (((x + y * 5) and 31) shl 5) or (((x * 3 + y) and 31) shl 10)).toShort()
    }

    /** glReadPixels' RGBA (r | g<<8 | b<<16 | a<<24) as Android's ARGB. */
    private fun argb(p: Int) = (p and 0xFF00FF00.toInt()) or ((p and 0xFF) shl 16) or ((p shr 16) and 0xFF)

    private fun checkTimesFour(w: Int, h: Int, colour: Int) {
        val f = frame(w, h)
        val one = NativeBridge.debugDrawFrameLook(f, w, h, Settings.SIZE_STRETCH, false, 0xFF shl 24, colour, NativeBridge.FILTER_NONE)
        val shot = NativeBridge.screenshot(f, colour)
        assertNotNull("offscreen OpenGL ES 3 drawing failed", one)
        assertNotNull("no screenshot", shot)
        assertEquals(w * 4 * h * 4, shot!!.size)
        for (y in 0 until h) for (x in 0 until w) for (j in 0..3) for (i in 0..3) {
            assertEquals("pixel (${4 * x + i}, ${4 * y + j})", argb(one!![y * w + x]), shot[(4 * y + j) * w * 4 + 4 * x + i])
        }
    }

    @Test
    fun aScreenshotIsTheFrameTimesFourWithItsCorrection() {
        checkTimesFour(240, 160, NativeBridge.COLOUR_GBA)
        checkTimesFour(160, 144, NativeBridge.COLOUR_GBC)
        checkTimesFour(160, 144, NativeBridge.COLOUR_NONE)
    }

    @Test
    fun anNesScreenshotIs1024By896() {
        checkTimesFour(256, 224, NativeBridge.COLOUR_NONE)
    }

    @Test
    fun aMasterSystemScreenshotIs1024By768() {
        checkTimesFour(256, 192, NativeBridge.COLOUR_NONE)
    }

    @Test
    fun aGameGearScreenshotIs640By576() {
        checkTimesFour(160, 144, NativeBridge.COLOUR_NONE)
    }

    @Test
    fun aScreenshotLandsInPicturesDreamBoy() {
        val context = InstrumentationRegistry.getInstrumentation().targetContext
        val game = "Screenshot test ${System.nanoTime()}"
        val shot = NativeBridge.screenshot(frame(240, 160), NativeBridge.COLOUR_GBA)!!
        assertTrue(Screenshots.save(context, game, shot, 960, 640))
        val r = context.contentResolver
        val columns = arrayOf(MediaStore.Images.Media._ID, MediaStore.Images.Media.RELATIVE_PATH)
        val found = r.query(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, columns,
            "${MediaStore.Images.Media.DISPLAY_NAME} LIKE ?", arrayOf("$game %"), null)!!.use { c ->
            assertTrue("not in MediaStore", c.moveToFirst())
            assertEquals("Pictures/DreamBoy/", c.getString(1))
            ContentUris.withAppendedId(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, c.getLong(0))
        }
        try {
            val b = r.openInputStream(found)!!.use(BitmapFactory::decodeStream)
            assertEquals(960, b.width)
            assertEquals(640, b.height)
            assertEquals(shot[123 * 960 + 456], b.getPixel(456, 123))
        } finally {
            r.delete(found, null, null)
        }
    }
}
