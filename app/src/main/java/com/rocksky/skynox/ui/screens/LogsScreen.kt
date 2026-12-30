package com.rocksky.skynox.ui.screens

import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import androidx.compose.foundation.horizontalScroll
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
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.ContentCopy
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.filled.Terminal
import androidx.compose.material3.Icon
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.rocksky.skynox.bridge.SkyNoxBridge
import com.rocksky.skynox.launcher.CrashReporter
import com.rocksky.skynox.ui.AppState
import com.rocksky.skynox.ui.components.GhostButton
import com.rocksky.skynox.ui.components.SectionTitle
import com.rocksky.skynox.ui.components.StatTile
import com.rocksky.skynox.ui.theme.SkyNoxColors

/**
 * Live view of the SkyNox log files: the tail of skynox.log plus the native crash tombstone when
 * one exists. Text is selectable and copyable; refresh pulls a fresh tail straight from native.
 */
@Composable
fun LogsScreen() {
    var logText by remember { mutableStateOf("") }
    var hasCrash by remember { mutableStateOf(false) }
    var refreshedAt by remember { mutableStateOf(0L) }
    val clipboard = LocalClipboardManager.current
    val context = LocalContext.current

    androidx.compose.runtime.LaunchedEffect(Unit) {
        AppState.refresh()
        val native = SkyNoxBridge.getLogTail(24576)
        val kotlinCrash = CrashReporter.lastCrash(context)
        logText = buildString {
            if (kotlinCrash != null) {
                append("== LAST JAVA/COMPOSE CRASH (also in Download/SkyNox-crash.txt) ==\n")
                append(kotlinCrash)
                append("\n\n")
            }
            append(native)
        }
        hasCrash = logText.contains("native_crash.log") || logText.contains("native crash") || kotlinCrash != null
        refreshedAt = System.currentTimeMillis()
    }

    Column(
        Modifier
            .fillMaxSize()
            .padding(20.dp),
        verticalArrangement = Arrangement.spacedBy(14.dp)
    ) {
        SectionTitle("Logs", "Native log tail and crash tombstones from the SkyNox engine")

        Row(horizontalArrangement = Arrangement.spacedBy(12.dp), modifier = Modifier.fillMaxWidth()) {
            StatTile("Log file", "skynox.log", SkyNoxColors.Magenta, modifier = Modifier.weight(1f))
            StatTile("Tombstone", if (hasCrash) "present" else "none", if (hasCrash) SkyNoxColors.Bad else SkyNoxColors.Good, modifier = Modifier.weight(1f))
            StatTile("Refreshed", if (refreshedAt == 0L) "-" else "just now", SkyNoxColors.Purple, modifier = Modifier.weight(1f))
        }

        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            GhostButton(
                text = "Refresh",
                icon = Icons.Filled.Refresh,
                onClick = {
                    val native = SkyNoxBridge.getLogTail(24576)
                    val kotlinCrash = CrashReporter.lastCrash(context)
                    logText = buildString {
                        if (kotlinCrash != null) {
                            append("== LAST JAVA/COMPOSE CRASH (also in Download/SkyNox-crash.txt) ==\n")
                            append(kotlinCrash)
                            append("\n\n")
                        }
                        append(native)
                    }
                    hasCrash = logText.contains("native_crash.log") || logText.contains("native crash") || kotlinCrash != null
                    refreshedAt = System.currentTimeMillis()
                }
            )
            GhostButton(
                text = "Copy log",
                icon = Icons.Filled.ContentCopy,
                onClick = {
                    clipboard.setText(AnnotatedString(logText))
                }
            )
            GhostButton(
                text = "Copy paths",
                icon = Icons.Filled.Terminal,
                onClick = {
                    val cm = context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
                    cm.setPrimaryClip(
                        ClipData.newPlainText(
                            "SkyNox paths",
                            AppState.paths.entries.joinToString("\n") { "${it.key}: ${it.value}" }
                        )
                    )
                }
            )
        }

        Surface(
            modifier = Modifier
                .weight(1f)
                .fillMaxWidth(),
            shape = RoundedCornerShape(16.dp),
            color = SkyNoxColors.Bg.copy(alpha = 0.92f)
        ) {
            Box(
                Modifier
                    .fillMaxSize()
                    .verticalScroll(rememberScrollState())
                    .horizontalScroll(rememberScrollState())
                    .padding(14.dp)
            ) {
                Text(
                    text = logText.ifBlank { "No log output yet. Open the Preview Host or play a session and come back." },
                    color = SkyNoxColors.TextSecondary,
                    fontFamily = FontFamily.Monospace,
                    fontSize = 11.sp,
                    lineHeight = 15.sp
                )
            }
        }
        Spacer(Modifier.height(4.dp))
    }
}
