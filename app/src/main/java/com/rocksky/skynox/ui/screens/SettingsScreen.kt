package com.rocksky.skynox.ui.screens

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Bolt
import androidx.compose.material.icons.filled.DeleteSweep
import androidx.compose.material.icons.filled.Shield
import androidx.compose.material.icons.filled.Info
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.rocksky.skynox.bridge.MinecraftLocator
import com.rocksky.skynox.launcher.SafeModeGuard
import com.rocksky.skynox.ui.AppState
import com.rocksky.skynox.ui.components.AccentSwitch
import com.rocksky.skynox.ui.components.GhostButton
import com.rocksky.skynox.ui.components.GlassCard
import com.rocksky.skynox.ui.components.InfoRow
import com.rocksky.skynox.ui.components.SectionTitle
import com.rocksky.skynox.ui.theme.SkyNoxColors

/**
 * Pre-launch settings: safe mode, post-FX reset, memory / render-scale presets, storage paths and
 * the honest engine/host status block.
 */
@Composable
fun SettingsScreen() {
    val context = LocalContext.current
    var safeMode by remember { mutableStateOf(SafeModeGuard.isSafeMode()) }
    var install by remember { mutableStateOf(MinecraftLocator.find(context)) }
    var confirmClearCrashes by remember { mutableStateOf(false) }

    androidx.compose.runtime.LaunchedEffect(Unit) {
        AppState.refresh()
        safeMode = SafeModeGuard.isSafeMode()
        install = MinecraftLocator.find(context)
    }

    Column(
        Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(20.dp),
        verticalArrangement = Arrangement.spacedBy(14.dp)
    ) {
        SectionTitle("Settings", "Pre-launch switches and client status")

        // ---- safe mode ----
        GlassCard(Modifier.fillMaxWidth(), selected = safeMode) {
            Column {
                InfoRow(
                    icon = Icons.Filled.Shield,
                    title = "Safe mode",
                    detail = "Disables all hooks and post-processing until the next clean run. Turns itself on after two unstable sessions.",
                    tint = if (safeMode) SkyNoxColors.Warn else SkyNoxColors.TextSecondary
                )
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text(
                        if (safeMode) "Safe mode is ON" else "Safe mode is off",
                        color = if (safeMode) SkyNoxColors.Warn else SkyNoxColors.TextSecondary,
                        fontSize = 13.sp,
                        modifier = Modifier.weight(1f)
                    )
                    AccentSwitch(
                        checked = safeMode,
                        onCheckedChange = { on ->
                            SafeModeGuard.setSafeMode(context, on)
                            if (on) AppState.clearPostFx()
                            safeMode = on
                        }
                    )
                }
                Spacer(Modifier.height(4.dp))
                Text(
                    "Crash counter: ${SafeModeGuard.crashCount()} consecutive early exits",
                    color = SkyNoxColors.TextMuted,
                    fontSize = 11.sp
                )
            }
        }

        // ---- render / memory presets ----
        GlassCard(Modifier.fillMaxWidth()) {
            Column {
                InfoRow(
                    icon = Icons.Filled.Bolt,
                    title = "Memory & render preset",
                    detail = "Applies a profile of FPS caps, thermal guard, memory cleaner and render scale.",
                    tint = SkyNoxColors.Magenta
                )
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    listOf("Ultra", "Balanced", "Vivo-Lite FPS").forEach { preset ->
                        GhostButton(text = preset, onClick = { AppState.applyRenderPreset(preset) })
                    }
                }
                Text(
                    "Ultra: no caps, no guards, full render scale. Balanced: 60 FPS cap, guards on. Vivo-Lite FPS: FPS Boost preset with a lower render scale.",
                    color = SkyNoxColors.TextMuted,
                    fontSize = 11.sp,
                    lineHeight = 15.sp
                )
            }
        }

        // ---- maintenance ----
        GlassCard(Modifier.fillMaxWidth()) {
            Column {
                InfoRow(
                    icon = Icons.Filled.DeleteSweep,
                    title = "Maintenance",
                    detail = "Disable every post-processing module at once, or clear the crash counter.",
                    tint = SkyNoxColors.Crimson
                )
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    GhostButton(text = "Disable Post-FX", onClick = { AppState.clearPostFx() })
                    GhostButton(
                        text = if (confirmClearCrashes) "Confirm" else "Clear crash counter",
                        accent = if (confirmClearCrashes) SkyNoxColors.Bad else SkyNoxColors.TextSecondary,
                        onClick = {
                            if (confirmClearCrashes) {
                                SafeModeGuard.clearCrashes(context)
                                safeMode = SafeModeGuard.isSafeMode()
                                confirmClearCrashes = false
                            } else {
                                confirmClearCrashes = true
                            }
                        }
                    )
                }
            }
        }

        // ---- status ----
        GlassCard(Modifier.fillMaxWidth()) {
            Column {
                InfoRow(
                    icon = Icons.Filled.Info,
                    title = "Client status",
                    detail = "Runtime facts straight from the native core - nothing is simulated.",
                )
                val stats = AppState.stats
                Text(
                    buildString {
                        appendLine("Native core: ${if (stats.initialized) "initialised" else "not initialised"}")
                        appendLine("Modules: ${stats.modulesEnabled}/${stats.modulesTotal} enabled, active profile '${stats.activeProfile}'")
                        appendLine("Engine hooked: ${if (stats.engineHooked) "yes" else "no - engine-gated modules inactive"}")
                        appendLine("Signatures: ${stats.signatures.ifBlank { "none loaded" }}")
                        appendLine("Minecraft: ${stats.mcVersion.ifBlank { "not detected" }}")
                        appendLine("Screenshots saved: ${stats.screenshots}")
                    },
                    color = SkyNoxColors.TextSecondary,
                    fontSize = 12.sp,
                    lineHeight = 17.sp
                )
            }
        }

        // ---- paths ----
        GlassCard(Modifier.fillMaxWidth()) {
            Column {
                Text("Storage paths", color = SkyNoxColors.TextPrimary, fontWeight = FontWeight.SemiBold, fontSize = 14.sp)
                Spacer(Modifier.height(6.dp))
                AppState.paths.forEach { (key, value) ->
                    Text(
                        "$key: $value",
                        color = SkyNoxColors.TextMuted,
                        fontSize = 11.sp,
                        lineHeight = 15.sp
                    )
                }
            }
        }

        // ---- about ----
        GlassCard(Modifier.fillMaxWidth()) {
            Column {
                Text("About SkyNox", color = SkyNoxColors.TextPrimary, fontWeight = FontWeight.Bold, fontSize = 15.sp)
                Spacer(Modifier.height(4.dp))
                Text(
                    "SkyNox 1.0.0 by RockSky1. A Minecraft Bedrock utility client: 100+ modules across Visual, HUD, " +
                        "Performance, PvP and Utility, a Dear ImGui ClickGUI and a GLES3 post-processing chain, " +
                        "rendered inside the game's own EGL frame - no overlay windows, no root, no ads, no telemetry. " +
                        "Engine-memory features are gated behind verified signature files and stay honestly disabled " +
                        "when no signature matches your game build.",
                    color = SkyNoxColors.TextSecondary,
                    fontSize = 12.sp,
                    lineHeight = 18.sp
                )
                Spacer(Modifier.height(6.dp))
                Text(
                    "Minecraft detected: ${install?.versionName ?: "not installed"}",
                    color = SkyNoxColors.TextMuted,
                    fontSize = 11.sp
                )
            }
        }
        Spacer(Modifier.height(8.dp))
    }
}
