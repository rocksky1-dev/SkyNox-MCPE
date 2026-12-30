package com.rocksky.skynox.launcher

import android.content.Context
import android.content.SharedPreferences
import java.io.File

/**
 * Crash-proof launch guard.
 *
 * A `launch_guard.flag` file is written before Minecraft is started and removed once the session
 * is known to be stable (100 rendered frames with hooks active, or a clean hand-off to the
 * external Minecraft process). If SkyNox starts again while the flag is still present, the last
 * session died early: the launcher raises [Status.pendingRecovery] and offers Safe Mode,
 * "Disable Post-FX" and "View Crash Log".
 */
object SafeModeGuard {
    private const val PREFS = "skynox_guard"
    private const val KEY_CLEAN = "last_exit_clean"
    private const val KEY_CRASHES = "consecutive_crashes"
    private const val KEY_SAFE = "safe_mode"
    private const val KEY_LAUNCHES = "launch_count"
    private const val KEY_LAST_LAUNCH = "last_launch_ms"
    private const val KEY_LAST_RESULT = "last_result"
    private const val FLAG_NAME = "launch_guard.flag"

    data class Status(
        val safeMode: Boolean = false,
        val pendingRecovery: Boolean = false,
        val consecutiveCrashes: Int = 0,
        val launchCount: Int = 0,
        val lastLaunchMs: Long = 0L,
        val lastResult: String = ""
    )

    private lateinit var prefs: SharedPreferences

    @Volatile
    var status: Status = Status()
        private set

    private fun flagFile(context: Context): File = File(context.filesDir, FLAG_NAME)

    @Synchronized
    fun init(context: Context) {
        if (::prefs.isInitialized) return
        val app = context.applicationContext ?: context
        prefs = app.getSharedPreferences(PREFS, Context.MODE_PRIVATE)

        val clean = prefs.getBoolean(KEY_CLEAN, true)
        var crashes = prefs.getInt(KEY_CRASHES, 0)
        val launches = prefs.getInt(KEY_LAUNCHES, 0)
        val flagPresent = flagFile(app).exists()

        // A missing flag with "not clean" still indicates the process died mid-session.
        val crashed = !clean && (launches > 0 || flagPresent)
        if (crashed) crashes += 1
        val safe = prefs.getBoolean(KEY_SAFE, false) || crashes >= 2
        prefs.edit()
            .putBoolean(KEY_CLEAN, crashed)
            .putInt(KEY_CRASHES, crashes)
            .putBoolean(KEY_SAFE, safe)
            .apply()

        status = Status(
            safeMode = safe,
            pendingRecovery = crashed,
            consecutiveCrashes = crashes,
            launchCount = launches,
            lastLaunchMs = prefs.getLong(KEY_LAST_LAUNCH, 0L),
            lastResult = prefs.getString(KEY_LAST_RESULT, "") ?: ""
        )
    }

    fun isSafeMode(): Boolean = status.safeMode
    fun isRecoveryPending(): Boolean = status.pendingRecovery
    fun crashCount(): Int = status.consecutiveCrashes

    /** Marks the beginning of a launch (flag file + "not clean" state). */
    @Synchronized
    fun beginLaunch(context: Context, detail: String) {
        if (!::prefs.isInitialized) init(context)
        try {
            flagFile(context).writeText("${System.currentTimeMillis()}\n$detail\n")
        } catch (_: Throwable) {
        }
        prefs.edit()
            .putBoolean(KEY_CLEAN, false)
            .putInt(KEY_LAUNCHES, prefs.getInt(KEY_LAUNCHES, 0) + 1)
            .putLong(KEY_LAST_LAUNCH, System.currentTimeMillis())
            .putString(KEY_LAST_RESULT, detail)
            .apply()
        status = status.copy(
            pendingRecovery = false,
            launchCount = prefs.getInt(KEY_LAUNCHES, 0),
            lastLaunchMs = prefs.getLong(KEY_LAST_LAUNCH, 0L),
            lastResult = detail
        )
    }

    /** The launch completed safely (stable frames reached or clean hand-off to Minecraft). */
    @Synchronized
    fun markStable(context: Context) {
        if (!::prefs.isInitialized) init(context)
        try {
            flagFile(context).delete()
        } catch (_: Throwable) {
        }
        prefs.edit()
            .putBoolean(KEY_CLEAN, true)
            .putInt(KEY_CRASHES, 0)
            .apply()
        status = status.copy(
            pendingRecovery = false,
            consecutiveCrashes = 0,
            safeMode = if (status.safeMode) prefs.getBoolean(KEY_SAFE, true) else false
        )
    }

    /** User-toggled safe mode. Safe mode disables hooks and post-processing effects. */
    @Synchronized
    fun setSafeMode(context: Context, enabled: Boolean) {
        if (!::prefs.isInitialized) init(context)
        prefs.edit().putBoolean(KEY_SAFE, enabled).apply()
        status = status.copy(safeMode = enabled)
    }

    @Synchronized
    fun clearCrashes(context: Context) {
        if (!::prefs.isInitialized) init(context)
        prefs.edit().putInt(KEY_CRASHES, 0).putBoolean(KEY_CLEAN, true).apply()
        try {
            flagFile(context).delete()
        } catch (_: Throwable) {
        }
        status = status.copy(pendingRecovery = false, consecutiveCrashes = 0)
    }

    /** True while a launch guard flag is on disk (i.e. a launch is in flight). */
    fun hasPendingFlag(context: Context): Boolean = flagFile(context).exists()

    /** Crash report the guard can hand to the recovery dialog. */
    fun recoverySummary(): String {
        val s = status
        return "Consecutive early exits: ${s.consecutiveCrashes}\nLast launch: ${s.lastResult.ifEmpty { "unknown" }}\n" +
            "Safe mode: ${if (s.safeMode) "ON" else "off"}"
    }
}
