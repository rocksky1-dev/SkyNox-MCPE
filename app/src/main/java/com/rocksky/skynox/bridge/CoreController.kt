package com.rocksky.skynox.bridge

import android.app.Activity
import android.content.Context
import android.os.Environment
import android.os.Handler
import android.os.Looper
import android.util.Log
import java.io.File
import java.lang.ref.WeakReference

/**
 * Owns the native core for the lifetime of the SkyNox process.
 *
 * initCore() only loads configuration and registers modules; it installs no hooks, so it is safe
 * to call from the launcher to list/toggle modules and edit profiles. installHooks() is called
 * only from [com.rocksky.skynox.launcher.GameHostActivity] right before Minecraft is started.
 */
object CoreController {
    private const val TAG = "SkyNoxCore"

    lateinit var appContext: Context
        private set

    @Volatile
    var currentActivity: WeakReference<Activity>? = null

    private val mainHandler = Handler(Looper.getMainLooper())
    private val initLock = Any()

    @Volatile
    private var coreInitialized = false

    @Volatile
    private var hooksInstalled = false

    @Volatile
    var lastInitError: String? = null
        private set

    val isCoreInitialized: Boolean get() = coreInitialized
    val areHooksInstalled: Boolean get() = hooksInstalled

    private fun configDir(ctx: Context): File = File(ctx.filesDir, "config")
    private fun logDir(ctx: Context): File = File(ctx.filesDir, "logs")

    /** Picks a writable screenshot folder: public Pictures/SkyNox when allowed, else app-specific. */
    private fun picturesDir(ctx: Context): File {
        val public = File(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_PICTURES), "SkyNox")
        if (canWrite(public)) return public
        val external = ctx.getExternalFilesDir(Environment.DIRECTORY_PICTURES)
        val fallback = File(external ?: ctx.filesDir, "SkyNox")
        fallback.mkdirs()
        return fallback
    }

    private fun canWrite(dir: File): Boolean {
        return try {
            if (!dir.exists() && !dir.mkdirs()) return false
            val probe = File(dir, ".skynox_probe")
            probe.writeText("ok")
            probe.delete()
            true
        } catch (_: Throwable) {
            false
        }
    }

    fun bind(context: Context) {
        val resolved = context.applicationContext ?: context
        if (!::appContext.isInitialized || (appContext !== resolved && context.applicationContext != null)) {
            appContext = resolved
        }
    }

    /** Loads libskynox and initialises the native core once. Safe to call from any thread. */
    fun ensureInitialized(context: Context): Boolean {
        bind(context)
        if (coreInitialized) return true
        synchronized(initLock) {
            if (coreInitialized) return true
            if (!SkyNoxBridge.ensureLoaded()) {
                lastInitError = "libskynox.so could not be loaded: ${SkyNoxBridge.loadFailure ?: "unknown error"}"
                return false
            }
            val ctx = appContext
            val cfg = configDir(ctx).apply { mkdirs() }
            val logs = logDir(ctx).apply { mkdirs() }
            val pics = picturesDir(ctx)
            val versionCode = MinecraftLocator.find(ctx)?.versionCode ?: 0L
            return try {
                val ok = SkyNoxBridge.initCore(
                    ctx.filesDir.absolutePath,
                    ctx.assets,
                    cfg.absolutePath,
                    logs.absolutePath,
                    pics.absolutePath,
                    versionCode.toInt()
                )
                coreInitialized = ok && SkyNoxBridge.isInitialized()
                if (!coreInitialized) lastInitError = "Native core refused to initialise (see logcat tag SkyNox)"
                ok && coreInitialized
            } catch (t: Throwable) {
                lastInitError = t.message ?: t.javaClass.simpleName
                Log.e(TAG, "initCore failed", t)
                false
            }
        }
    }

    /** Installs the EGL + input hooks. Must happen in the process that renders Minecraft. */
    fun installHooks(): Boolean {
        if (!coreInitialized) return false
        if (hooksInstalled) return true
        return try {
            hooksInstalled = SkyNoxBridge.installHooks()
            hooksInstalled
        } catch (t: Throwable) {
            Log.e(TAG, "installHooks failed", t)
            false
        }
    }

    fun shutdown() {
        if (!coreInitialized) return
        try {
            SkyNoxBridge.shutdown()
        } catch (t: Throwable) {
            Log.w(TAG, "shutdown failed", t)
        }
        coreInitialized = false
        hooksInstalled = false
    }

    /** Launches Minecraft in its own process (fallback when the in-process host is unavailable). */
    fun launchMinecraftNormally(): Boolean {
        val ctx = appContext
        val ok = SkyNoxBridge.launchMinecraftIntent(ctx)
        if (!ok) SkyNoxBridge.toastOnMain(ctx, "Minecraft Bedrock is not installed")
        return ok
    }

    fun onMain(block: () -> Unit) {
        if (Looper.myLooper() == Looper.getMainLooper()) block() else mainHandler.post(block)
    }

    fun runCatchingNative(block: () -> Unit) {
        try {
            block()
        } catch (t: Throwable) {
            Log.w(TAG, "Native bridge call failed", t)
        }
    }
}
