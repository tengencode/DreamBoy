package com.tengen.gbaemu

import android.view.WindowInsets
import androidx.compose.ui.test.junit4.createAndroidComposeRule
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.filters.SdkSuppress
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith

/** The layout editor opened from the app's own Settings, with no game open. */
@RunWith(AndroidJUnit4::class)
@SdkSuppress(minSdkVersion = 30) // WindowInsets.isVisible
class LayoutEditorScreenTest {
    @get:Rule
    val compose = createAndroidComposeRule<MainActivity>()

    private fun waitFor(sideways: Boolean, statusBar: Boolean) = compose.waitUntil(10_000) { // the turn takes a while
        val view = compose.activity.window.decorView
        (view.width > view.height) == sideways && view.rootWindowInsets.isVisible(WindowInsets.Type.statusBars()) == statusBar
    }

    /** The screen as in play: the phone's bars covered L and R sideways. They come back with the settings. */
    @Test
    fun theEditorHidesThePhonesBars() {
        compose.onNodeWithContentDescription("Settings").performClick()
        compose.onNodeWithText("Touch buttons").performScrollTo().performClick()
        compose.onNodeWithText("Edit SNES sideways layout").performScrollTo().performClick()
        waitFor(sideways = true, statusBar = false)
        compose.onNodeWithText("Cancel").performClick()
        waitFor(sideways = false, statusBar = true)
    }
}
