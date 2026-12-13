package com.tengen.gbaemu

import java.util.Locale

/**
 * The Show speed label (Settings → Picture): "60 fps · 1.0×" from the frames the emulator ran in about the last
 * second — fast-forward shows more, rewinding (no frames run) less. [sample] it every so often with the time and
 * the frame count (NativeBridge.debugFrameCount); the label changes once a second.
 */
class SpeedMeter {
    private var lastNanos = 0L
    private var lastFrames = -1L

    /** null until a second has been measured. */
    var label: String? = null
        private set

    /** [fps]: the game's own frame rate (NativeBridge.fps), which "1.0×" means. */
    fun sample(nanos: Long, frames: Long, fps: Double): String? {
        if (lastFrames < 0 || frames < lastFrames) { // the first sample, or a new game (the count restarted)
            lastNanos = nanos
            lastFrames = frames
            return label
        }
        val elapsed = nanos - lastNanos
        if (elapsed < SECOND) return label
        val ran = (frames - lastFrames) * SECOND.toDouble() / elapsed
        label = String.format(Locale.US, "%.0f fps · %.1f×", ran, ran / fps)
        lastNanos = nanos
        lastFrames = frames
        return label
    }

    companion object {
        private const val SECOND = 1_000_000_000L
    }
}
