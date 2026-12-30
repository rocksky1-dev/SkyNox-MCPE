package com.rocksky.skynox.bridge

import android.content.Context
import android.content.pm.PackageManager
import android.os.Build
import java.io.File

/** Everything SkyNox needs to know about the installed Minecraft Bedrock build. */
data class MinecraftInstall(
    val packageName: String,
    val versionName: String,
    val versionCode: Long,
    val baseApk: String,
    val splitApks: List<String>,
    val nativeLibDir: String,
    val sourceDir: String
) {
    val mainNativeLib: String get() = File(nativeLibDir, "libminecraftpe.so").absolutePath
    val hasMainNativeLib: Boolean get() = File(nativeLibDir, "libminecraftpe.so").isFile
    val hasArm64Split: Boolean get() = splitApks.any { it.contains("arm64") }
    val splitNames: List<String> get() = splitApks.map { File(it).name }
}

/**
 * Resolves the installed Minecraft Bedrock package (com.mojang.minecraftpe), supporting both
 * universal APKs and App Bundle split APKs (split_config.arm64_v8a.apk, ...).
 */
object MinecraftLocator {
    const val MC_PACKAGE = "com.mojang.minecraftpe"

    fun find(context: Context): MinecraftInstall? {
        return try {
            val pm = context.packageManager
            val pkg = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                pm.getPackageInfo(MC_PACKAGE, PackageManager.PackageInfoFlags.of(0))
            } else {
                @Suppress("DEPRECATION")
                pm.getPackageInfo(MC_PACKAGE, 0)
            }
            val app = pkg.applicationInfo ?: return null
            val splits = app.splitSourceDirs?.toList() ?: emptyList()
            val versionCode = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
                pkg.longVersionCode
            } else {
                @Suppress("DEPRECATION")
                pkg.versionCode.toLong()
            }
            MinecraftInstall(
                packageName = MC_PACKAGE,
                versionName = pkg.versionName ?: "unknown",
                versionCode = versionCode,
                baseApk = app.sourceDir ?: "",
                splitApks = splits,
                nativeLibDir = app.nativeLibraryDir ?: "",
                sourceDir = app.sourceDir ?: ""
            )
        } catch (_: PackageManager.NameNotFoundException) {
            null
        } catch (_: Throwable) {
            null
        }
    }

    fun isInstalled(context: Context): Boolean = find(context) != null

    /** True when the installed build ships the ARM64 native library SkyNox hooks into. */
    fun isSupportedAbi(install: MinecraftInstall): Boolean {
        val primary = Build.SUPPORTED_64_BIT_ABIS.firstOrNull() ?: return false
        if (primary != "arm64-v8a") return false
        return install.nativeLibDir.contains("arm64") || install.splitApks.any { it.contains("arm64") } ||
            install.hasArm64Split || install.hasMainNativeLib
    }
}
