package com.rocksky.skynox

import android.app.Application
import android.content.Context
import android.util.Log
import com.rocksky.skynox.bridge.CoreController
import com.rocksky.skynox.launcher.CrashReporter
import com.rocksky.skynox.launcher.SafeModeGuard

/**
 * Process-wide entry point. Binds [CoreController] to the application context (native needs it for
 * clipboard, toasts, brightness and version lookups) and reads the crash guard state before any
 * Activity runs.
 *
 * No ads, no telemetry, no analytics initialisers - SkyNox phones nobody home.
 */
class SkyNoxApp : Application() {

    override fun attachBaseContext(base: Context) {
        super.attachBaseContext(base)
        // Never touch base.applicationContext here: it is null on Android until onCreate().
    }

    override fun onCreate() {
        super.onCreate()
        try {
            CoreController.bind(this)
        } catch (t: Throwable) {
            Log.e("SkyNoxApp", "CoreController bind failed", t)
        }
        // First: capture every uncaught exception as a readable text file (Download/SkyNox-crash.txt)
        // so crashes on any device can be diagnosed without adb/logcat.
        try {
            CrashReporter.install(this)
        } catch (t: Throwable) {
            Log.w("SkyNoxApp", "CrashReporter install failed", t)
        }
        try {
            SafeModeGuard.init(this)
        } catch (t: Throwable) {
            Log.w("SkyNoxApp", "SafeModeGuard init failed", t)
        }
        // The native core is loaded lazily by CoreController.ensureInitialized() so the launcher
        // opens instantly even on slow storage.
        Log.i(
            "SkyNoxApp",
            "SkyNox 1.0.0 starting | safeMode=${SafeModeGuard.isSafeMode()} crashes=${SafeModeGuard.crashCount()}"
        )
    }
}
