package com.tengen.gbaemu

import android.content.ContentValues
import android.content.Context
import android.graphics.Bitmap
import android.media.MediaScannerConnection
import android.os.Build
import android.os.Environment
import android.provider.MediaStore
import java.io.File
import java.io.OutputStream
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/** Screenshots (milestone 18): the game picture as a PNG in the phone's Pictures/DreamBoy, where gallery apps find it. */
object Screenshots {
    const val FOLDER = "Pictures/DreamBoy"
    const val SAVED = "Screenshot saved to $FOLDER"
    const val FAILED = "Couldn't save the screenshot."
    const val NO_PERMISSION = "Can't save screenshots without storage permission."

    /** "<game> <yyyy-MM-dd HH-mm-ss>.png" in local time; characters a file name can't hold become "_", the name at most 100 long. */
    fun fileName(game: String, now: Long): String {
        val name = game.map { if (it.isISOControl() || it in "\\/:*?\"<>|") '_' else it }.joinToString("").take(100)
        return "$name ${SimpleDateFormat("yyyy-MM-dd HH-mm-ss", Locale.US).format(Date(now))}.png"
    }

    /** [argb] ([width] x [height], top row first) as a PNG named after [game] and now. False: nothing kept. */
    fun save(context: Context, game: String, argb: IntArray, width: Int, height: Int): Boolean {
        val bitmap = Bitmap.createBitmap(argb, width, height, Bitmap.Config.ARGB_8888)
        val name = fileName(game, System.currentTimeMillis())
        fun write(out: OutputStream?) = out?.use { bitmap.compress(Bitmap.CompressFormat.PNG, 100, it) } == true
        return try {
            if (Build.VERSION.SDK_INT >= 29) {
                val r = context.contentResolver
                val uri = r.insert(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, ContentValues().apply {
                    put(MediaStore.Images.Media.DISPLAY_NAME, name)
                    put(MediaStore.Images.Media.MIME_TYPE, "image/png")
                    put(MediaStore.Images.Media.RELATIVE_PATH, FOLDER)
                    put(MediaStore.Images.Media.IS_PENDING, 1)
                }) ?: return false
                val ok = try { write(r.openOutputStream(uri)) } catch (e: Exception) { false }
                if (ok) r.update(uri, ContentValues().apply { put(MediaStore.Images.Media.IS_PENDING, 0) }, null, null)
                else r.delete(uri, null, null) // no half-written picture left behind
                ok
            } else { // Android 8-9: the public folder itself (WRITE_EXTERNAL_STORAGE), then the gallery is told
                @Suppress("DEPRECATION")
                val dir = File(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_PICTURES), "DreamBoy")
                val file = File(dir.apply { mkdirs() }, name)
                val ok = write(file.outputStream())
                if (ok) MediaScannerConnection.scanFile(context, arrayOf(file.path), arrayOf("image/png"), null) else file.delete()
                ok
            }
        } catch (e: Exception) {
            false
        }
    }
}
