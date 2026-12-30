package com.rocksky.skynox.launcher

import android.content.Intent
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.tween
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Description
import androidx.compose.material.icons.filled.Dns
import androidx.compose.material.icons.filled.Extension
import androidx.compose.material.icons.filled.Home
import androidx.compose.material.icons.filled.Layers
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material.icons.filled.WarningAmber
import androidx.compose.material.icons.outlined.Description
import androidx.compose.material.icons.outlined.Dns
import androidx.compose.material.icons.outlined.Extension
import androidx.compose.material.icons.outlined.Home
import androidx.compose.material.icons.outlined.Layers
import androidx.compose.material.icons.outlined.Settings
import androidx.compose.material3.Icon
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.scale
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.rocksky.skynox.bridge.CoreController
import com.rocksky.skynox.bridge.SkyNoxBridge
import com.rocksky.skynox.ui.AppState
import com.rocksky.skynox.ui.components.SkyNoxBackdrop
import com.rocksky.skynox.ui.screens.HomeScreen
import com.rocksky.skynox.ui.screens.LogsScreen
import com.rocksky.skynox.ui.screens.ModulesScreen
import com.rocksky.skynox.ui.screens.ProfilesScreen
import com.rocksky.skynox.ui.screens.ServersScreen
import com.rocksky.skynox.ui.screens.SettingsScreen
import com.rocksky.skynox.ui.theme.SkyNoxColors
import com.rocksky.skynox.ui.theme.SkyNoxTheme

/**
 * Layer 1: the Jetpack Compose launcher.
 *
 * Home / Modules / Profiles / Servers / Logs / Settings navigation rail on the left, animated
 * brand backdrop behind everything, and a crash-recovery dialog that appears when SafeModeGuard
 * detected that the previous session died before reaching a stable state.
 */
class MainActivity : ComponentActivity() {

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        CoreController.bind(this)
        SkyNoxBridge.attachActivity(this)
        SafeModeGuard.init(this)

        try {
            setContent {
                SkyNoxTheme {
                    LauncherRoot()
                }
            }
        } catch (t: Throwable) {
            // Never hard-crash on a composition error: save the report and show it on screen.
            CrashReporter.saveNow(this, t)
            showErrorScreen(t)
        }
    }

    @Composable
    private fun ErrorScreen(report: String) {
        // Deliberately minimal Compose (no custom theme/components) so the report always renders.
        Column(
            modifier = Modifier
                .fillMaxSize()
                .verticalScroll(rememberScrollState())
                .padding(16.dp)
        ) {
            Text("SkyNox could not start", color = Color(0xFFFF606C), fontSize = 20.sp, fontWeight = FontWeight.Bold)
            Text("Full crash report (also saved to Download/SkyNox-crash.txt):", color = Color(0xFFA9A2BE), fontSize = 12.sp)
            Spacer(Modifier.height(8.dp))
            Text(report, color = Color(0xFFF8F7FC), fontSize = 11.sp, lineHeight = 15.sp)
        }
    }

    private fun showErrorScreen(t: Throwable) {
        val sw = java.io.StringWriter()
        t.printStackTrace(java.io.PrintWriter(sw))
        val report = "SkyNox 1.0.0 startup error\n${sw}"
        setContent {
            ErrorScreen(report)
        }
    }

    override fun onDestroy() {
        SkyNoxBridge.detachActivity(this)
        super.onDestroy()
    }

    @Composable
    private fun LauncherRoot() {
        val context = LocalContext.current
        var current by rememberSaveable { mutableStateOf("Home") }
        var recoveryVisible by remember { mutableStateOf(SafeModeGuard.isRecoveryPending()) }

        // Boot the native core once so the module list is available immediately.
        LaunchedEffect(Unit) {
            CoreController.ensureInitialized(context)
            AppState.refresh()
        }

        Box(Modifier.fillMaxSize()) {
            SkyNoxBackdrop(Modifier.fillMaxSize())
            Row(Modifier.fillMaxSize()) {
                NavigationRail(
                    current = current,
                    onSelect = { current = it },
                    modifier = Modifier
                        .fillMaxHeight()
                        .width(84.dp)
                )
                Box(
                    Modifier
                        .weight(1f)
                        .fillMaxHeight()
                        .padding(top = 8.dp, end = 12.dp)
                ) {
                    Surface(
                        modifier = Modifier.fillMaxSize(),
                        shape = RoundedCornerShape(26.dp),
                        color = SkyNoxColors.Surface.copy(alpha = 0.92f)
                    ) {
                        when (current) {
                            "Home" -> HomeScreen(onOpenHost = {
                                context.startActivity(Intent(context, GameHostActivity::class.java))
                            })
                            "Modules" -> ModulesScreen()
                            "Profiles" -> ProfilesScreen()
                            "Servers" -> ServersScreen()
                            "Logs" -> LogsScreen()
                            else -> SettingsScreen()
                        }
                    }
                }
            }

            if (recoveryVisible) {
                RecoveryDialog(
                    onSafeMode = {
                        SafeModeGuard.setSafeMode(context, true)
                        recoveryVisible = false
                    },
                    onDisablePostFx = {
                        SafeModeGuard.setSafeMode(context, false)
                        AppState.clearPostFx()
                        recoveryVisible = false
                    },
                    onViewLog = {
                        SafeModeGuard.setSafeMode(context, false)
                        current = "Logs"
                        recoveryVisible = false
                    },
                    onDismiss = {
                        SafeModeGuard.setSafeMode(context, false)
                        recoveryVisible = false
                    }
                )
            }
        }
    }

    // ---- navigation rail -----------------------------------------------------------------------

    @Composable
    private fun NavigationRail(current: String, onSelect: (String) -> Unit, modifier: Modifier = Modifier) {
        Column(
            modifier = modifier.padding(vertical = 18.dp, horizontal = 10.dp),
            verticalArrangement = Arrangement.spacedBy(6.dp),
            horizontalAlignment = Alignment.CenterHorizontally
        ) {
            // SkyNox logo mark.
            Box(
                Modifier
                    .size(46.dp)
                    .clip(CircleShape)
                    .background(SkyNoxColors.AccentGradient),
                contentAlignment = Alignment.Center
            ) {
                Box(
                    Modifier
                        .size(38.dp)
                        .clip(CircleShape)
                        .background(Color(0xFF0E0B18)),
                    contentAlignment = Alignment.Center
                ) {
                    Text("SX", color = SkyNoxColors.TextPrimary, fontWeight = FontWeight.Black, fontSize = 14.sp)
                }
            }
            Spacer(Modifier.height(18.dp))

            val items = listOf(
                NavItem("Home", Icons.Filled.Home, Icons.Outlined.Home),
                NavItem("Modules", Icons.Filled.Extension, Icons.Outlined.Extension),
                NavItem("Profiles", Icons.Filled.Layers, Icons.Outlined.Layers),
                NavItem("Servers", Icons.Filled.Dns, Icons.Outlined.Dns),
                NavItem("Logs", Icons.Filled.Description, Icons.Outlined.Description),
                NavItem("Settings", Icons.Filled.Settings, Icons.Outlined.Settings)
            )
            items.forEach { item ->
                RailButton(
                    label = item.label,
                    icon = if (current == item.label) item.activeIcon else item.icon,
                    selected = current == item.label,
                    onClick = { onSelect(item.label) },
                    modifier = Modifier.weight(1f, fill = false)
                )
            }
        }
    }

    @Composable
    private fun RailButton(label: String, icon: ImageVector, selected: Boolean, onClick: () -> Unit, modifier: Modifier = Modifier) {
        val scale by animateFloatAsState(if (selected) 1.06f else 1f, tween(160), label = "rail")
        Column(
            modifier = modifier
                .clip(RoundedCornerShape(16.dp))
                .background(if (selected) SkyNoxColors.Magenta.copy(alpha = 0.16f) else Color.Transparent)
                .clickable(onClick = onClick)
                .padding(horizontal = 10.dp, vertical = 10.dp)
                .scale(scale),
            horizontalAlignment = Alignment.CenterHorizontally
        ) {
            Icon(icon, contentDescription = label, tint = if (selected) SkyNoxColors.Magenta else SkyNoxColors.TextSecondary, modifier = Modifier.size(22.dp))
            Spacer(Modifier.height(4.dp))
            Text(
                label,
                color = if (selected) SkyNoxColors.TextPrimary else SkyNoxColors.TextSecondary,
                fontSize = 10.sp,
                fontWeight = if (selected) FontWeight.Bold else FontWeight.Medium,
                maxLines = 1
            )
        }
    }

    // ---- crash recovery ------------------------------------------------------------------------

    @Composable
    private fun RecoveryDialog(onSafeMode: () -> Unit, onDisablePostFx: () -> Unit, onViewLog: () -> Unit, onDismiss: () -> Unit) {
        val crashes = SafeModeGuard.crashCount()
        Box(
            Modifier
                .fillMaxSize()
                .background(Color(0xB2000000))
                .clickable(enabled = false) {},
            contentAlignment = Alignment.Center
        ) {
            Surface(
                shape = RoundedCornerShape(24.dp),
                color = SkyNoxColors.SurfaceHigh,
                modifier = Modifier.padding(28.dp)
            ) {
                Column(Modifier.padding(24.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
                    Icon(Icons.Filled.WarningAmber, contentDescription = null, tint = SkyNoxColors.Warn)
                    Text(
                        "SkyNox did not exit cleanly last time",
                        color = SkyNoxColors.TextPrimary,
                        fontWeight = FontWeight.Bold,
                        fontSize = 18.sp
                    )
                    Text(
                        if (crashes > 1) {
                            "This happened $crashes times in a row. Safe mode turns off all hooks and post-processing until the next clean run."
                        } else {
                            "The last session ended before it was stable. You can relaunch in safe mode, disable the post-FX shaders, or continue normally and check the crash log."
                        },
                        color = SkyNoxColors.TextSecondary,
                        fontSize = 13.sp,
                        lineHeight = 19.sp
                    )
                    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                        com.rocksky.skynox.ui.components.GradientButton("Launch in Safe Mode", onClick = onSafeMode, modifier = Modifier.fillMaxWidth())
                        com.rocksky.skynox.ui.components.GhostButton("Disable Post-FX", onClick = onDisablePostFx, modifier = Modifier.fillMaxWidth())
                        com.rocksky.skynox.ui.components.GhostButton("View Crash Log", onClick = onViewLog, modifier = Modifier.fillMaxWidth())
                        com.rocksky.skynox.ui.components.GhostButton("Continue Normally", accent = SkyNoxColors.TextSecondary, onClick = onDismiss, modifier = Modifier.fillMaxWidth())
                    }
                }
            }
        }
    }

    private data class NavItem(val label: String, val activeIcon: ImageVector, val icon: ImageVector)
}
