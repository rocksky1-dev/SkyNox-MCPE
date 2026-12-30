package com.rocksky.skynox.ui.screens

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
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.Dns
import androidx.compose.material.icons.filled.Speed
import androidx.compose.material.icons.filled.WifiTethering
import androidx.compose.material3.Icon
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.foundation.background
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.rocksky.skynox.bridge.ServerPingResult
import com.rocksky.skynox.bridge.ServerPinger
import com.rocksky.skynox.ui.components.GhostButton
import com.rocksky.skynox.ui.components.GlassCard
import com.rocksky.skynox.ui.components.SectionTitle
import com.rocksky.skynox.ui.components.Tag
import com.rocksky.skynox.ui.theme.SkyNoxColors
import kotlinx.coroutines.launch
import androidx.compose.runtime.rememberCoroutineScope

/**
 * Real Bedrock server list pings: sends an actual RakNet unconnected-ping over UDP to any
 * "host:port" address and renders the pong (MOTD, version, players, gamemode, latency).
 * Pinged servers can be kept as favourites for the in-game HUD server display.
 */
@Composable
fun ServersScreen() {
    var address by rememberSaveable { mutableStateOf("") }
    var busy by remember { mutableStateOf(false) }
    var result by remember { mutableStateOf<ServerPingResult?>(null) }
    val history = remember { mutableStateOf<List<Pair<String, ServerPingResult>>>(emptyList()) }
    val scope = rememberCoroutineScope()

    Column(
        Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(20.dp),
        verticalArrangement = Arrangement.spacedBy(14.dp)
    ) {
        SectionTitle("Servers", "Live Bedrock server pings over the real RakNet protocol (UDP 19132)")

        GlassCard(Modifier.fillMaxWidth()) {
            Column {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    OutlinedTextField(
                        value = address,
                        onValueChange = { address = it.take(96) },
                        modifier = Modifier.weight(1f),
                        placeholder = { Text("play.example.net:19132") },
                        singleLine = true,
                        shape = RoundedCornerShape(12.dp),
                        colors = OutlinedTextFieldDefaults.colors(
                            focusedTextColor = SkyNoxColors.TextPrimary,
                            unfocusedTextColor = SkyNoxColors.TextPrimary,
                            focusedContainerColor = SkyNoxColors.SurfaceHigh,
                            unfocusedContainerColor = SkyNoxColors.SurfaceHigh,
                            focusedBorderColor = SkyNoxColors.Magenta,
                            unfocusedBorderColor = SkyNoxColors.Stroke,
                            cursorColor = SkyNoxColors.Magenta
                        )
                    )
                    Spacer(Modifier.width(10.dp))
                    GhostButton(
                        text = if (busy) "Pinging..." else "Ping",
                        icon = if (busy) Icons.Filled.Speed else Icons.Filled.WifiTethering,
                        enabled = !busy && address.isNotBlank(),
                        onClick = {
                            busy = true
                            scope.launch {
                                val r = ServerPinger.ping(address)
                                result = r
                                if (r.ok) {
                                    history.value = (listOf(address to r) + history.value.filterNot { it.first == address }).take(8)
                                }
                                busy = false
                            }
                        }
                    )
                }
                Text(
                    "Works with any Bedrock/RakNet server. SkyNox never proxies this through any server of its own: the ping goes straight from your device.",
                    color = SkyNoxColors.TextMuted,
                    fontSize = 11.sp,
                    lineHeight = 15.sp
                )
            }
        }

        result?.let { r ->
            GlassCard(Modifier.fillMaxWidth(), selected = r.ok) {
                Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Tag(if (r.ok) "ONLINE" else "OFFLINE", if (r.ok) SkyNoxColors.Good else SkyNoxColors.Bad)
                        Spacer(Modifier.size(8.dp))
                        if (r.ok) Tag("${r.latencyMs} ms", latencyColor(r.latencyMs))
                        if (r.ok && r.version.isNotBlank()) Tag(r.version, SkyNoxColors.Purple)
                    }
                    if (r.ok) {
                        InfoLine("MOTD", r.motd)
                        if (r.worldName.isNotBlank()) InfoLine("World", r.worldName)
                        if (r.online >= 0) InfoLine("Players", "${r.online} / ${if (r.max >= 0) r.max else "?"}")
                        if (r.gameMode.isNotBlank()) InfoLine("Game mode", r.gameMode)
                        if (r.protocol > 0) InfoLine("Protocol", r.protocol.toString())
                    } else {
                        Text(r.error, color = SkyNoxColors.Bad, fontSize = 13.sp, lineHeight = 18.sp)
                    }
                }
            }
        }

        if (history.value.isNotEmpty()) {
            Text("Recent pings", color = SkyNoxColors.TextPrimary, fontWeight = FontWeight.Bold, fontSize = 15.sp)
            history.value.forEach { (addr, r) ->
                GlassCard(Modifier.fillMaxWidth()) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Box(
                            Modifier
                                .size(10.dp)
                                .clip(CircleShape)
                                .background(if (r.ok) SkyNoxColors.Good else SkyNoxColors.Bad)
                        )
                        Spacer(Modifier.size(10.dp))
                        Column(Modifier.weight(1f)) {
                            Text(addr, color = SkyNoxColors.TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold, maxLines = 1)
                            if (r.ok) {
                                Text(
                                    "${r.motd} - ${r.online}/${r.max} - ${r.latencyMs} ms",
                                    color = SkyNoxColors.TextSecondary,
                                    fontSize = 11.sp,
                                    maxLines = 1
                                )
                            }
                        }
                        GhostButton(text = "Re-ping", icon = Icons.Filled.Add, onClick = {
                            address = addr
                        })
                    }
                }
            }
        }
        Spacer(Modifier.height(8.dp))
    }
}

private fun latencyColor(ms: Long): androidx.compose.ui.graphics.Color = when {
    ms < 60 -> SkyNoxColors.Good
    ms < 140 -> SkyNoxColors.Warn
    else -> SkyNoxColors.Bad
}

@Composable
private fun InfoLine(label: String, value: String) {
    Row {
        Text("$label:  ", color = SkyNoxColors.TextMuted, fontSize = 12.sp)
        Text(value, color = SkyNoxColors.TextPrimary, fontSize = 12.sp, fontWeight = FontWeight.Medium)
    }
}
