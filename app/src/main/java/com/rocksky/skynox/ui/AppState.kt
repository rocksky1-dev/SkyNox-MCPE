package com.rocksky.skynox.ui

import android.content.Context
import android.util.Log
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import com.rocksky.skynox.bridge.CoreController
import com.rocksky.skynox.bridge.SkyNoxBridge
import com.rocksky.skynox.launcher.SafeModeGuard
import org.json.JSONArray
import org.json.JSONObject

data class ModuleItem(
    val id: String,
    val name: String,
    val description: String,
    val category: String,
    val categoryIndex: Int,
    val enabled: Boolean,
    val engine: Boolean,
    val ready: Boolean,
    val requirement: String,
    val hud: Boolean,
    val hasAction: Boolean
)

data class ProfileInfo(
    val active: String = "Default",
    val names: List<String> = listOf("Default"),
    val perServer: Map<String, String> = emptyMap()
)

data class HostStats(
    val initialized: Boolean = false,
    val fps: Int = 0,
    val frameMs: Float = 0f,
    val fps1Low: Int = 0,
    val frames: Long = 0L,
    val screenW: Int = 0,
    val screenH: Int = 0,
    val modulesEnabled: Int = 0,
    val modulesTotal: Int = 0,
    val engineHooked: Boolean = false,
    val hooksInstalled: Int = 0,
    val eglHooked: Boolean = false,
    val inputHooked: Boolean = false,
    val postFxReady: Boolean = false,
    val postFxFailed: Boolean = false,
    val screenshots: Int = 0,
    val lastScreenshot: String = "",
    val signatures: String = "",
    val mcVersion: String = "",
    val device: String = "",
    val activeProfile: String = "Default",
    val batteryPct: Int = -1,
    val batteryTempC: Float = 0f,
    val memAvailableMb: Long = 0L,
    val appRssMb: Long = 0L
)

/** Single source of truth for the Compose launcher; mirrors the native core's JSON snapshots. */
object AppState {
    private const val TAG = "SkyNoxState"

    var modules by mutableStateOf<List<ModuleItem>>(emptyList())
        private set
    var profiles by mutableStateOf(ProfileInfo())
        private set
    var stats by mutableStateOf(HostStats())
        private set
    var paths by mutableStateOf<Map<String, String>>(emptyMap())
        private set
    var coreReady by mutableStateOf(false)
        private set
    var lastError by mutableStateOf<String?>(null)
        private set
    var lastRefreshMs by mutableStateOf(0L)
        private set

    val categories: List<String> get() = listOf("Visual", "HUD", "Performance", "PvP", "Utility")

    /** Loads module, profile, stats and path snapshots from native. Returns true on success. */
    fun refresh(): Boolean {
        if (!coreReady) {
            val ok = CoreController.ensureInitialized(CoreController.appContext)
            coreReady = ok
            if (!ok) {
                lastError = CoreController.lastInitError
                return false
            }
        }
        return try {
            parseModules(SkyNoxBridge.getModulesJson())
            parseProfiles(SkyNoxBridge.getProfilesJson())
            parseStats(SkyNoxBridge.getStatsJson())
            parsePaths(SkyNoxBridge.getPathsJson())
            lastError = null
            lastRefreshMs = System.currentTimeMillis()
            true
        } catch (t: Throwable) {
            lastError = t.message ?: t.javaClass.simpleName
            Log.w(TAG, "refresh failed", t)
            false
        }
    }

    private fun parseModules(json: String) {
        val arr = JSONArray(json)
        val list = ArrayList<ModuleItem>(arr.length())
        for (i in 0 until arr.length()) {
            val o = arr.getJSONObject(i)
            list.add(
                ModuleItem(
                    id = o.optString("id"),
                    name = o.optString("name"),
                    description = o.optString("description"),
                    category = o.optString("category"),
                    categoryIndex = o.optInt("categoryIndex"),
                    enabled = o.optBoolean("enabled"),
                    engine = o.optBoolean("engine"),
                    ready = o.optBoolean("ready"),
                    requirement = o.optString("requirement"),
                    hud = o.optBoolean("hud"),
                    hasAction = o.optBoolean("hasAction")
                )
            )
        }
        modules = list
    }

    private fun parseProfiles(json: String) {
        if (json.isBlank()) return
        val o = JSONObject(json)
        val namesArr = o.optJSONArray("names") ?: JSONArray()
        val names = ArrayList<String>(namesArr.length())
        for (i in 0 until namesArr.length()) names.add(namesArr.optString(i))
        if (names.isEmpty()) names.add("Default")
        val per = LinkedHashMap<String, String>()
        val perObj = o.optJSONObject("perServer")
        if (perObj != null) {
            for (key in perObj.keys()) per[key] = perObj.optString(key)
        }
        profiles = ProfileInfo(
            active = o.optString("active", "Default").ifBlank { "Default" },
            names = names,
            perServer = per
        )
    }

    private fun parseStats(json: String) {
        if (json.isBlank()) return
        val o = JSONObject(json)
        stats = HostStats(
            initialized = o.optBoolean("initialized"),
            fps = o.optInt("fps"),
            frameMs = o.optDouble("frameMs", 0.0).toFloat(),
            fps1Low = o.optInt("fps1Low"),
            frames = o.optLong("frames"),
            screenW = o.optInt("screenW"),
            screenH = o.optInt("screenH"),
            modulesEnabled = o.optInt("modulesEnabled"),
            modulesTotal = o.optInt("modulesTotal"),
            engineHooked = o.optBoolean("engineHooked"),
            hooksInstalled = o.optInt("hooksInstalled"),
            eglHooked = o.optBoolean("eglHooked"),
            inputHooked = o.optBoolean("inputHooked"),
            postFxReady = o.optBoolean("postFxReady"),
            postFxFailed = o.optBoolean("postFxFailed"),
            screenshots = o.optInt("screenshots"),
            lastScreenshot = o.optString("lastScreenshot"),
            signatures = o.optString("signatures"),
            mcVersion = o.optString("mcVersion"),
            device = o.optString("device"),
            activeProfile = o.optString("activeProfile", "Default"),
            batteryPct = o.optInt("batteryPct", -1),
            batteryTempC = o.optDouble("batteryTempDeciC", 0.0).toFloat() / 10f,
            memAvailableMb = o.optLong("memAvailableMb"),
            appRssMb = o.optLong("appRssMb")
        )
    }

    private fun parsePaths(json: String) {
        if (json.isBlank()) return
        val o = JSONObject(json)
        val map = LinkedHashMap<String, String>()
        for (key in o.keys()) map[key] = o.optString(key)
        paths = map
    }

    // ---- mutations -----------------------------------------------------------------------------

    fun setModuleEnabled(id: String, enabled: Boolean): Boolean {
        val ok = try {
            SkyNoxBridge.setModuleEnabled(id, enabled)
        } catch (t: Throwable) {
            lastError = t.message
            false
        }
        refresh()
        return ok
    }

    fun applyProfile(name: String): Boolean {
        val ok = try {
            SkyNoxBridge.loadProfile(name)
        } catch (t: Throwable) {
            lastError = t.message
            false
        }
        refresh()
        return ok
    }

    fun saveActiveProfile() {
        CoreController.runCatchingNative { SkyNoxBridge.saveActiveProfile() }
        refresh()
    }

    fun createProfile(name: String): Boolean {
        val ok = try {
            SkyNoxBridge.saveProfileAs(name)
        } catch (t: Throwable) {
            lastError = t.message
            false
        }
        refresh()
        return ok
    }

    fun deleteProfile(name: String): Boolean {
        val ok = try {
            SkyNoxBridge.deleteProfile(name)
        } catch (t: Throwable) {
            lastError = t.message
            false
        }
        refresh()
        return ok
    }

    fun applyRenderPreset(preset: String) {
        CoreController.runCatchingNative { SkyNoxBridge.applyRenderPreset(preset) }
        refresh()
    }

    fun clearPostFx() {
        CoreController.runCatchingNative { SkyNoxBridge.clearPostFx() }
        refresh()
    }

    fun setSafeMode(context: Context, enabled: Boolean) {
        SafeModeGuard.setSafeMode(context.applicationContext, enabled)
        if (enabled) clearPostFx()
        refresh()
    }

    fun toast(message: String) {
        CoreController.runCatchingNative { SkyNoxBridge.setToast(message) }
    }

    fun moduleById(id: String): ModuleItem? = modules.firstOrNull { it.id == id }

    fun modulesIn(category: String): List<ModuleItem> =
        if (category == "All") modules else modules.filter { it.category == category }
}
