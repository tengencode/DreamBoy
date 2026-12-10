package com.tengen.gbaemu

import java.util.Calendar
import org.junit.Assert.assertEquals
import org.junit.Test

class ScreenshotsTest {
    /** 2026-12-09 14:03:22 in the phone's own time zone. */
    private val at = Calendar.getInstance().apply { set(2026, Calendar.DECEMBER, 9, 14, 3, 22) }.timeInMillis

    @Test
    fun aScreenshotNameIsCleaned() {
        assertEquals("A_B_ C_ 2026-12-09 14-03-22.png", Screenshots.fileName("A/B: C?", at))
        assertEquals("a_b_c_d_e_f_g_h 2026-12-09 14-03-22.png", Screenshots.fileName("a\\b*c\"d<e>f|g\nh", at))
    }

    @Test
    fun aLongNameIsCut() {
        assertEquals("x".repeat(100) + " 2026-12-09 14-03-22.png", Screenshots.fileName("x".repeat(300), at))
    }
}
