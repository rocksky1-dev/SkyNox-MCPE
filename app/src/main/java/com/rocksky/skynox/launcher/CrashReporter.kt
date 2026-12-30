package com.rocksky.skynox.launcher

import android.content.ContentValues
import android.content.Context
import android.content.SharedPreferences
import android.os.Build
import android.provider.MediaStore
import android.util.Log
import java.io.File
import java.io.PrintWriter
import java.io.StringWriter
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * Crash-to-text reporter. SkyNox runs complex native + Compose code on wildly different Android
 * builds, so when something dies this captures the FULL stack trace and stores it in three
 * places the user can actually reach:
 *
 *  1. SharedPreferences        -> surfaced in the launcher Logs screen
 *  2. getExternalFilesDir      -> Android/data/com.rocksky.skynox/files/last_crash.txt
 *  3. MediaStore Downloads     -> Download/SkyNox-crash.txt (visible in any file manager)
 *
 * The default uncaught-exception handler still runs afterwards, so the system crash dialog
 * behaves normally.
 */
object CrashReporter {
    private const val TAG = "SkyNoxCrash"
    private const val PREFS = "skynox_crash"
    private const val KEY_CRASH = "last_crash"
    private const val DOWNLOAD_NAME = "SkyNox-crash.txt"

    private fun prefs(context: Context): SharedPreferences =
        (context.applicationContext ?: context).getSharedPreferences(PREFS, Context.MODE_PRIVATE)

    fun install(context: Context) {
        val app = context.applicationContext ?: context
        val previous = Thread.getDefaultUncaughtExceptionHandler()
        Thread.setDefaultUncaughtExceptionHandler { thread, throwable ->
            try {
                saveNow(app, throwable)
            } catch (_: Throwable) {
            }
            previous?.uncaughtException(thread, throwable)
        }
    }

    fun saveNow(context: Context, t: Throwable) {
        val sw = StringWriter()
        sw.write("SkyNox 1.0.0 (com.rocksky.skynox) crash report\n")
        sw.write("Android ${Build.VERSION.RELEASE} (SDK ${Build.VERSION.SDK_INT}) ${Build.MANUFACTURER} ${Build.MODEL}\n")
        sw.write("Time: ${SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.US).format(Date())}\n\n")
        t.printStackTrace(PrintWriter(sw))
        val text = sw.toString()
        Log.e(TAG, text)

        // 1. SharedPreferences (launcher Logs screen reads this).
        prefs(context).edit().putString(KEY_CRASH, text).apply()

        // 2. App external files dir (no permission needed).
        try {
            val dir = context.getExternalFilesDir(null) ?: context.filesDir
            File(dir, "last_crash.txt").writeText(text)
        } catch (_: Throwable) {
        }

        // 3. Downloads via MediaStore so the user can find it with any file manager.
        try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                val resolver = context.contentResolver
                // Replace any previous report so there is exactly one file.
                resolver.delete(
                    MediaStore.Downloads.EXTERNAL_CONTENT_URI,
                    "${MediaStore.Downloads.DISPLAY_NAME} = ?",
                    arrayOf(DOWNLOAD_NAME)
                )
                val values = ContentValues().apply {
                    put(MediaStore.Downloads.DISPLAY_NAME, DOWNLOAD_NAME)
                    put(MediaStore.Downloads.MIME_TYPE, "text/plain")
                    put(MediaStore.Downloads.RELATIVE_PATH, "Download")
                }
                val uri = resolver.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, values)
                if (uri != null) resolver.openOutputStream(uri)?.use { it.write(text.toByteArray()) }
            } else {
                @Suppress("DEPRECATION")
                File("/storage/emulated/0/Download/$DOWNLOAD_NAME").writeText(text)
            }
        } catch (_: Throwable) {
        }
    }

    fun lastCrash(context: Context): String? {
        val saved = prefs(context).getString(KEY_CRASH, null)
        if (saved != null) return saved
        // Fallback: the file may exist from a crash before prefs were available.
        return try {
            val dir = context.getExternalFilesDir(null) ?: return null
            val f = File(dir, "last_crash.txt")
            if (f.isFile) f.readText() else null
        } catch (_: Throwable) {
            null
        }
    }

    fun clear(context: Context) {
        prefs(context).edit().remove(KEY_CRASH).apply()
        try {
            val dir = context.getExternalFilesDir(null) ?: return
            File(dir, "last_crash.txt").delete()
        } catch (_: Throwable) {
        }
    }
}
