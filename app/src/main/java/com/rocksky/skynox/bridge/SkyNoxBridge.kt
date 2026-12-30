package com.rocksky.skynox.bridge

import android.app.Activity
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import android.os.Handler
import android.os.Looper
import android.util.Log
import android.view.WindowManager
import android.widget.Toast
import java.lang.ref.WeakReference
import java.util.concurrent.atomic.AtomicBoolean

/**
 * Bidirectional JNI bridge to libskynox.so.
 *
 * Every external function maps 1:1 to a JNI export in app/src/main/cpp/main.cpp. Functions marked
 * @JvmStatic are called *from* native code on the SkyNoxBridge class, so the JNI symbol names are
 * stable (Java_com_rocksky_skynox_bridge_SkyNoxBridge_<name>).
 */
object SkyNoxBridge {
    private const val TAG = "SkyNoxBridge"

    @Volatile
    private var loadError: String? = null
    private val loaded = AtomicBoolean(false)

    init {
        ensureLoaded()
    }

    /** Loads libskynox.so once. Returns true when the native library is available. */
    @Synchronized
    fun ensureLoaded(): Boolean {
        if (loaded.get()) return true
        return try {
            System.loadLibrary("skynox")
            loaded.set(true)
            true
        } catch (t: Throwable) {
            loadError = t.message ?: t.javaClass.simpleName
            Log.e(TAG, "Failed to load libskynox.so: $loadError", t)
            false
        }
    }

    val isLibraryLoaded: Boolean get() = loaded.get()
    val loadFailure: String? get() = loadError

    // ---- native core lifecycle ----------------------------------------------------------------

    @JvmStatic external fun initCore(
        filesDir: String,
        assetManager: android.content.res.AssetManager,
        configDir: String,
        logDir: String,
        picturesDir: String,
        mcVersionCode: Int
    ): Boolean

    @JvmStatic external fun installHooks(): Boolean
    @JvmStatic external fun isInitialized(): Boolean
    @JvmStatic external fun onSurfaceResized(width: Int, height: Int)
    @JvmStatic external fun shutdown()

    // ---- modules & profiles -------------------------------------------------------------------

    @JvmStatic external fun setModuleEnabled(moduleId: String, enabled: Boolean): Boolean
    @JvmStatic external fun getModulesJson(): String
    @JvmStatic external fun getStatsJson(): String
    @JvmStatic external fun getProfilesJson(): String
    @JvmStatic external fun loadProfile(name: String): Boolean
    @JvmStatic external fun createProfile(name: String): Boolean
    @JvmStatic external fun saveProfileAs(name: String): Boolean
    @JvmStatic external fun deleteProfile(name: String): Boolean
    @JvmStatic external fun saveActiveProfile()
    @JvmStatic external fun applyPreset(name: String)
    @JvmStatic external fun applyRenderPreset(name: String)
    @JvmStatic external fun clearPostFx()

    // ---- utilities ----------------------------------------------------------------------------

    @JvmStatic external fun captureScreenshot(): Boolean
    @JvmStatic external fun setToast(text: String)
    @JvmStatic external fun getLogTail(maxBytes: Int): String
    @JvmStatic external fun getPathsJson(): String

    // ---- preview host (real GLES3 surface owned by SkyNox) ------------------------------------

    /** Marks the calling GL thread as the frame host; other threads' EGL swaps pass through. */
    @JvmStatic external fun hostSetForeground(active: Boolean)

    /** Preview-host teardown: uninstalls hooks, frees GL resources, keeps module state. GL thread. */
    @JvmStatic external fun releaseHooks()

    /** Preview-host touch routing: phase 0 = down, 1 = move, 2 = up, 3 = cancel. */
    @JvmStatic external fun hostPointer(x: Float, y: Float, phase: Int)

    /** Preview-host key routing (hardware/gamepad keyboards) into ImGui + keybinds. */
    @JvmStatic external fun hostKey(keyCode: Int, shift: Boolean, down: Boolean)

    // ---- callbacks invoked from C++ (must stay @JvmStatic) -------------------------------------

    /** Called by C++ bridge::minecraftVersionName() during initCore. */
    @JvmStatic
    fun nativeMinecraftVersion(): String {
        val install = MinecraftLocator.find(CoreController.appContext) ?: return "not installed"
        return "${install.versionName} (${install.versionCode})"
    }

    /** Called by C++ bridge::deviceSummary() during initCore. */
    @JvmStatic
    fun nativeDeviceSummary(): String = DeviceStats.summary(CoreController.appContext)

    /** Called by the Fullbright fallback to raise the window brightness (or restore with < 0). */
    @JvmStatic
    fun nativeBrightness(value: Float) {
        CoreController.onMain {
            val activity = CoreController.currentActivity?.get() ?: return@onMain
            if (activity.isFinishing) return@onMain
            try {
                val attrs = activity.window.attributes
                attrs.screenBrightness = if (value < 0f) {
                    WindowManager.LayoutParams.BRIGHTNESS_OVERRIDE_NONE
                } else {
                    value.coerceIn(0.01f, 1f)
                }
                activity.window.attributes = attrs
            } catch (t: Throwable) {
                Log.w(TAG, "Unable to change window brightness", t)
            }
        }
    }

    /** Called by the ClickGUI "Copy" actions and profile export. */
    @JvmStatic
    fun nativeCopyToClipboard(text: String) {
        val ctx = CoreController.appContext
        CoreController.onMain {
            try {
                val cm = ctx.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
                cm.setPrimaryClip(ClipData.newPlainText("SkyNox", text))
                Toast.makeText(ctx, "Copied to clipboard", Toast.LENGTH_SHORT).show()
            } catch (t: Throwable) {
                Log.w(TAG, "Clipboard write failed", t)
            }
        }
    }

    /** Called when the in-process host attempt failed and Minecraft must be started normally. */
    @JvmStatic
    fun nativeLaunchMinecraft() {
        CoreController.launchMinecraftNormally()
    }

    /** Called by the launcher flow to try hosting Minecraft inside the SkyNox process. */
    @JvmStatic
    fun nativeLaunchInProcess(): Boolean = InProcessHost.attempt(CoreController.appContext)

    // ---- helpers for the Kotlin side (not JNI) -------------------------------------------------

    fun attachActivity(activity: Activity) {
        CoreController.currentActivity = WeakReference(activity)
    }

    fun detachActivity(activity: Activity) {
        if (CoreController.currentActivity?.get() === activity) CoreController.currentActivity = null
    }

    fun launchMinecraftIntent(context: Context): Boolean {
        val intent = context.packageManager.getLaunchIntentForPackage(MinecraftLocator.MC_PACKAGE) ?: return false
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_RESET_TASK_IF_NEEDED)
        return try {
            context.startActivity(intent)
            true
        } catch (t: Throwable) {
            Log.e(TAG, "Could not launch Minecraft", t)
            false
        }
    }

    fun toastOnMain(context: Context, message: String) {
        Handler(Looper.getMainLooper()).post {
            Toast.makeText(context.applicationContext, message, Toast.LENGTH_SHORT).show()
        }
    }
}
