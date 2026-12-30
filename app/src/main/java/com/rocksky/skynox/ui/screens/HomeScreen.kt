package com.rocksky.skynox.ui.screens

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.CheckCircle
import androidx.compose.material.icons.filled.ErrorOutline
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.ui.draw.clip
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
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
import com.rocksky.skynox.bridge.DeviceStats
import com.rocksky.skynox.bridge.MinecraftLocator
import com.rocksky.skynox.bridge.SkyNoxBridge
import com.rocksky.skynox.ui.AppState
import com.rocksky.skynox.ui.components.GlassCard
import com.rocksky.skynox.ui.components.GradientButton
import com.rocksky.skynox.ui.components.PulsingGlow
import com.rocksky.skynox.ui.components.SectionTitle
import com.rocksky.skynox.ui.components.StatTile
import com.rocksky.skynox.ui.components.Tag
import com.rocksky.skynox.ui.theme.SkyNoxColors

/**
 * Launcher home: SkyNox mark, detected Minecraft badge, the PLAY button (opens the Game Host),
 * live device stats and an honest architecture status card.
 */
@Composable
fun HomeScreen(onOpenHost: () -> Unit) {
    val context = LocalContext.current
    var install by remember { mutableStateOf(MinecraftLocator.find(context)) }
    var battery by remember { mutableStateOf(DeviceStats.BatteryInfo(-1, 0f, false)) }

    LaunchedEffect(Unit) {
        AppState.refresh()
        battery = DeviceStats.battery(context)
        install = MinecraftLocator.find(context)
    }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(26.dp),
        verticalArrangement = Arrangement.spacedBy(18.dp)
    ) {
        // ---- brand header ----
        Column(horizontalAlignment = Alignment.CenterHorizontally, modifier = Modifier.fillMaxWidth()) {
            Box(
                Modifier
                    .size(64.dp)
                    .padding(0.dp),
                contentAlignment = Alignment.Center
            ) {
                PulsingGlow(Modifier.size(84.dp))
                Box(
                    Modifier
                        .size(56.dp),
                    contentAlignment = Alignment.Center
                ) {
                    // Gradient ring with the SX mark.
                    Box(
                        Modifier
                            .size(56.dp)
                            .clip(androidx.compose.foundation.shape.CircleShape)
                            .background(SkyNoxColors.AccentGradient),
                        contentAlignment = Alignment.Center
                    ) {
                        Box(
                            Modifier
                                .size(46.dp)
                                .clip(androidx.compose.foundation.shape.CircleShape)
                                .background(SkyNoxColors.Bg),
                            contentAlignment = Alignment.Center
                        ) {
                            Text("SX", color = SkyNoxColors.TextPrimary, fontWeight = FontWeight.Black, fontSize = 17.sp)
                        }
                    }
                }
            }
            Spacer(Modifier.height(10.dp))
            Text(
                "SKYNOX",
                color = SkyNoxColors.TextPrimary,
                fontWeight = FontWeight.Black,
                fontSize = 30.sp,
                letterSpacing = 4.sp
            )
            Text(
                "MCPE CLIENT  |  v1.0.0  |  RockSky1",
                color = SkyNoxColors.TextSecondary,
                fontSize = 12.sp,
                letterSpacing = 1.5.sp
            )
        }

        // ---- Minecraft detection badge ----
        GlassCard(Modifier.fillMaxWidth()) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                val ok = install != null
                Icon(
                    if (ok) Icons.Filled.CheckCircle else Icons.Filled.ErrorOutline,
                    contentDescription = null,
                    tint = if (ok) SkyNoxColors.Good else SkyNoxColors.Bad,
                    modifier = Modifier.size(20.dp)
                )
                Spacer(Modifier.size(10.dp))
                Column(Modifier.weight(1f)) {
                    Text(
                        if (install != null) {
                            "Minecraft Bedrock ${install!!.versionName} - installed"
                        } else {
                            "Minecraft Bedrock - not installed"
                        },
                        color = SkyNoxColors.TextPrimary,
                        fontWeight = FontWeight.SemiBold,
                        fontSize = 14.sp
                    )
                    Text(
                        if (install != null) {
                            "${install!!.splitNames.size} split APK(s) - native libs: ${install!!.nativeLibDir.substringAfterLast('/')}"
                        } else {
                            "Install Minecraft from the Play Store, then return here"
                        },
                        color = SkyNoxColors.TextSecondary,
                        fontSize = 12.sp
                    )
                }
                Tag(if (install != null) "READY" else "MISSING", if (install != null) SkyNoxColors.Good else SkyNoxColors.Bad)
            }
        }

        // ---- play ----
        Box(Modifier.fillMaxWidth(), contentAlignment = Alignment.Center) {
            Column(horizontalAlignment = Alignment.CenterHorizontally) {
                Box(contentAlignment = Alignment.Center) {
                    PulsingGlow(Modifier.size(220.dp))
                    GradientButton(
                        text = "PLAY",
                        icon = Icons.Filled.PlayArrow,
                        fontSize = 18,
                        height = 62.dp,
                        modifier = Modifier
                            .fillMaxWidth()
                            .padding(horizontal = 10.dp)
                    ) {
                        onOpenHost()
                    }
                }
                Spacer(Modifier.height(8.dp))
                Text(
                    "Opens the Game Host: in-process hosting check, live Preview Host, or a normal Minecraft launch",
                    color = SkyNoxColors.TextMuted,
                    fontSize = 11.sp
                )
            }
        }

        // ---- live stats ----
        Row(horizontalArrangement = Arrangement.spacedBy(12.dp), modifier = Modifier.fillMaxWidth()) {
            StatTile(
                label = "Modules enabled",
                value = "${AppState.stats.modulesEnabled}/${AppState.stats.modulesTotal}",
                accent = SkyNoxColors.Magenta,
                modifier = Modifier.weight(1f)
            )
            StatTile(
                label = "Active profile",
                value = AppState.stats.activeProfile,
                accent = SkyNoxColors.Purple,
                modifier = Modifier.weight(1f)
            )
            StatTile(
                label = "Core",
                value = if (SkyNoxBridge.isLibraryLoaded) "loaded" else "unavailable",
                accent = if (SkyNoxBridge.isLibraryLoaded) SkyNoxColors.Good else SkyNoxColors.Bad,
                modifier = Modifier.weight(1f)
            )
        }
        Row(horizontalArrangement = Arrangement.spacedBy(12.dp), modifier = Modifier.fillMaxWidth()) {
            StatTile(
                label = "Battery",
                value = if (battery.percent >= 0) "${battery.percent}%" else "n/a",
                accent = if (battery.charging) SkyNoxColors.Good else SkyNoxColors.Crimson,
                caption = if (battery.temperatureC > 0f) "${"%.1f".format(battery.temperatureC)} C" else null,
                modifier = Modifier.weight(1f)
            )
            StatTile(
                label = "Free RAM",
                value = "${DeviceStats.availableRamMb(context)} MB",
                accent = SkyNoxColors.Crimson,
                modifier = Modifier.weight(1f)
            )
            StatTile(
                label = "Signatures",
                value = if (AppState.stats.signatures.isBlank()) "none" else "registry",
                accent = SkyNoxColors.Warn,
                caption = AppState.stats.signatures.ifBlank { "no engine patterns bundled yet" },
                modifier = Modifier.weight(1f)
            )
        }

        // ---- engine status (honest) ----
        GlassCard(Modifier.fillMaxWidth()) {
            Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                SectionTitle("Engine status")
                Text(
                    if (AppState.stats.engineHooked) {
                        "Engine hooked: game memory signatures resolved. Engine modules are active."
                    } else {
                        "Engine-gated: no verified signatures for this Minecraft build are bundled, so modules that " +
                            "need game memory stay visible but inactive. Visual post-FX, HUD, performance and utility " +
                            "modules run fully inside the SkyNox-owned surface. This is reported honestly - no fake offsets."
                    },
                    color = SkyNoxColors.TextSecondary,
                    fontSize = 13.sp,
                    lineHeight = 19.sp
                )
                Text(
                    "Device: ${AppState.stats.device.ifBlank { "unknown" }}",
                    color = SkyNoxColors.TextMuted,
                    fontSize = 11.sp
                )
            }
        }
        Spacer(Modifier.height(8.dp))
    }
}
