package com.rocksky.skynox.bridge

import android.content.Context
import android.util.Log
import dalvik.system.DexClassLoader
import java.io.File

/**
 * Experimental in-process Minecraft Bedrock host.
 *
 * Android runs every application in its own Linux process with its own UID and its own
 * Application/ActivityThread. A third-party app therefore cannot make another package's Activity
 * run inside its process without root or patching the system. This object performs the parts that
 * *are* technically possible without root, reports precisely how far it got, and never loads
 * libminecraftpe.so into the SkyNox process (Minecraft's PairIP-protected JNI_OnLoad expects its
 * own Application, assets and activity and would abort the host process).
 *
 * When [attempt] returns false the caller launches Minecraft normally. The EGL/input hooks remain
 * installed in the SkyNox process and simply stay dormant: they only fire if a hooked library is
 * used in-process.
 */
object InProcessHost {
    private const val TAG = "SkyNoxHost"

    @Volatile
    var lastDetail: String = "In-process host not attempted yet."
        private set

    @Volatile
    var lastAttemptFailedAtStep: String = ""
        private set

    /**
     * Tries to prepare an in-process Minecraft host. Returns true only if the entry point could
     * be loaded into a merged class loader AND the process model would allow running it here.
     */
    fun attempt(context: Context): Boolean {
        val install = MinecraftLocator.find(context)
        if (install == null) {
            return fail("Minecraft Bedrock (${MinecraftLocator.MC_PACKAGE}) is not installed.")
        }
        if (!MinecraftLocator.isSupportedAbi(install)) {
            return fail("Minecraft is installed but its native library directory does not match ARM64: ${install.nativeLibDir}")
        }
        val lib = File(install.mainNativeLib)
        if (!lib.isFile || !lib.canRead()) {
            return fail("libminecraftpe.so not found or unreadable at ${lib.absolutePath}")
        }

        // Step 1: build a merged class loader across the base APK and every split (real work, also
        // useful diagnostics: it proves the DEX files are present and readable).
        val dexPath = (listOf(install.baseApk) + install.splitApks)
            .filter { it.endsWith(".apk") && File(it).isFile }
            .joinToString(File.pathSeparator)
        if (dexPath.isEmpty()) return fail("No readable Minecraft APK/DEX files found.")

        val loader = try {
            DexClassLoader(dexPath, context.codeCacheDir.absolutePath, install.nativeLibDir, InProcessHost::class.java.classLoader)
        } catch (t: Throwable) {
            return fail("Could not build merged class loader: ${t.javaClass.simpleName}: ${t.message}")
        }

        // Step 2: resolve Minecraft's launcher entry point from the merged loader without
        // initialising it (initialisation would run PairIP checks outside Minecraft's process).
        val entry = try {
            Class.forName("com.mojang.minecraftpe.MainActivity", false, loader)
        } catch (t: Throwable) {
            return fail("Minecraft entry point could not be resolved from the merged class loader: ${t.javaClass.simpleName}: ${t.message}")
        }

        // Step 3: the in-process launch itself. Android's ActivityManager always instantiates an
        // Activity in the process recorded for its package, so a SkyNox-owned process cannot host
        // Minecraft's MainActivity. Compare the two process names and report the real obstacle
        // instead of pretending the launch succeeded.
        val ourProcess = context.applicationInfo.processName
        val mcProcess = MinecraftLocator.find(context)?.packageName ?: ""
        if (ourProcess != mcProcess) {
            lastDetail = "Merged class loader resolved ${entry.name} from ${install.splitApks.size + 1} APK(s), " +
                "but Android binds activities to the process of their own package (SkyNox process '$ourProcess' != Minecraft process '$mcProcess'). " +
                "In-process hosting is not possible on this device without root; launching Minecraft normally instead."
            lastAttemptFailedAtStep = "process-isolation"
            Log.i(TAG, lastDetail)
            return false
        }
        lastDetail = "Minecraft entry point is hosted in this process."
        lastAttemptFailedAtStep = ""
        Log.i(TAG, lastDetail)
        return true
    }

    private fun fail(detail: String): Boolean {
        lastDetail = detail
        lastAttemptFailedAtStep = "precondition"
        Log.w(TAG, detail)
        return false
    }
}
