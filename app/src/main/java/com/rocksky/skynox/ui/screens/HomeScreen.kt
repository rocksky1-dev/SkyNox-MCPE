package com.rocksky.skynox.ui.screens

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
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
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.rocksky.skynox.bridge.MinecraftLocator
import com.rocksky.skynox.launcher.SafeModeGuard
import com.rocksky.skynox.ui.AppState
import com.rocksky.skynox.ui.components.PulsingGlow
import com.rocksky.skynox.ui.theme.SkyNoxColors

/** Launcher home: SkyNox mark, the PLAY button (opens the Game Host), Minecraft status. */
@Composable
fun HomeScreen(onOpenHost: () -> Unit) {
    val context = LocalContext.current
    var install by remember { mutableStateOf(MinecraftLocator.find(context)) }
    var safeOn by remember { SafeModeGuard.isSafeMode() }

    LaunchedEffect(Unit) {
        AppState.refresh()
        install = MinecraftLocator.find(context)
        safeOn = SafeModeGuard.isSafeMode()
    }

    val mcReady = install != null

    Box(
        modifier = Modifier
            .fillMaxSize()
            .padding(horizontal = 34.dp),
        contentAlignment = Alignment.Center
    ) {
        Column(
            horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.spacedBy(22.dp)
        ) {
            // ---- mark ----
            Box(contentAlignment = Alignment.Center) {
                PulsingGlow(Modifier.size(120.dp))
                Box(
                    modifier = Modifier
                        .size(74.dp)
                        .clip(CircleShape)
                        .background(SkyNoxColors.AccentGradient),
                    contentAlignment = Alignment.Center
                ) {
                    Box(
                        modifier = Modifier
                            .size(62.dp)
                            .clip(CircleShape)
                            .background(Color(0xFF0D0A16)),
                        contentAlignment = Alignment.Center
                    ) {
                        Text("SX", color = SkyNoxColors.TextPrimary, fontWeight = FontWeight.Black, fontSize = 21.sp)
                    }
                }
            }

            // ---- wordmark ----
            Column(horizontalAlignment = Alignment.CenterHorizontally) {
                Text(
                    "SKYNOX",
                    color = SkyNoxColors.TextPrimary,
                    fontWeight = FontWeight.Black,
                    fontSize = 34.sp,
                    letterSpacing = 6.sp
                )
                Text(
                    "Minecraft Bedrock Client",
                    color = SkyNoxColors.TextSecondary,
                    fontSize = 12.sp,
                    letterSpacing = 2.sp
                )
            }

            // ---- PLAY ----
            Box(contentAlignment = Alignment.Center) {
                PulsingGlow(Modifier.size(260.dp), color = SkyNoxColors.Magenta)
                Box(
                    modifier = Modifier
                        .size(190.dp, 72.dp)
                        .alpha(if (mcReady) 1f else 0.45f)
                        .clip(RoundedCornerShape(36.dp))
                        .background(
                            Brush.horizontalGradient(
                                listOf(SkyNoxColors.Crimson, SkyNoxColors.Magenta, SkyNoxColors.Purple)
                            )
                        ),
                    contentAlignment = Alignment.Center
                ) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Icon(
                            Icons.Filled.PlayArrow,
                            contentDescription = null,
                            tint = Color.White,
                            modifier = Modifier.size(28.dp)
                        )
                        Spacer(Modifier.width(10.dp))
                        Text(
                            "PLAY",
                            color = Color.White,
                            fontWeight = FontWeight.Black,
                            fontSize = 22.sp,
                            letterSpacing = 3.sp
                        )
                    }
                }
            }

            // ---- one-line status ----
            if (mcReady) {
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(6.dp)
                ) {
                    Icon(
                        Icons.Filled.CheckCircle,
                        contentDescription = null,
                        tint = SkyNoxColors.Good,
                        modifier = Modifier.size(15.dp)
                    )
                    Text(
                        "Minecraft ${install?.versionName ?: ""} ready",
                        color = SkyNoxColors.TextSecondary,
                        fontSize = 12.sp
                    )
                }

                if (!safeOn) {
                    Text(
                        "PLAY starts the game with SkyNox: a floating button inside the game opens the mod menu, HUD editor and modules.",
                        color = SkyNoxColors.TextMuted,
                        fontSize = 10.5.sp,
                        lineHeight = 15.sp,
                        textAlign = TextAlign.Center,
                        modifier = Modifier.fillMaxWidth(0.8f)
                    )
                }
            } else {
                Text(
                    "Minecraft Bedrock not installed",
                    color = SkyNoxColors.Bad,
                    fontSize = 12.sp
                )
            }
        }
    }
}