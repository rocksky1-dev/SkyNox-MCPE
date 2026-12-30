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
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.Check
import androidx.compose.material.icons.filled.Dns
import androidx.compose.material.icons.filled.Layers
import androidx.compose.material3.Icon
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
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
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.rocksky.skynox.ui.AppState
import com.rocksky.skynox.ui.components.GhostButton
import com.rocksky.skynox.ui.components.GlassCard
import com.rocksky.skynox.ui.components.SectionTitle
import com.rocksky.skynox.ui.components.Tag
import com.rocksky.skynox.ui.theme.SkyNoxColors

/**
 * Profile manager: list / load / create / delete the JSON profiles stored by the native
 * ConfigManager, apply the built-in presets, and show the per-server auto-profile bindings
 * (bindings themselves are edited in the in-game ClickGUI Profiles panel).
 */
@Composable
fun ProfilesScreen() {
    var newName by rememberSaveable { mutableStateOf("") }
    var confirmDelete by rememberSaveable { mutableStateOf<String?>(null) }

    LaunchedEffect(Unit) { AppState.refresh() }

    Column(
        Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(20.dp),
        verticalArrangement = Arrangement.spacedBy(14.dp)
    ) {
        SectionTitle("Profiles", "Module sets stored as JSON in the SkyNox config directory")

        // Create a new profile from the current state.
        GlassCard(Modifier.fillMaxWidth()) {
            Column {
                Text("Save the current module state as a new profile", color = SkyNoxColors.TextSecondary, fontSize = 13.sp)
                Spacer(Modifier.height(8.dp))
                Row(verticalAlignment = Alignment.CenterVertically) {
                    OutlinedTextField(
                        value = newName,
                        onValueChange = { newName = it.take(32) },
                        modifier = Modifier.weight(1f),
                        placeholder = { Text("Profile name") },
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
                        text = "Save as new",
                        icon = Icons.Filled.Add,
                        enabled = newName.isNotBlank(),
                        onClick = {
                            if (AppState.createProfile(newName.trim())) {
                                newName = ""
                            }
                        }
                    )
                }
                if (AppState.lastError != null) {
                    Spacer(Modifier.height(6.dp))
                    Text("Error: ${AppState.lastError}", color = SkyNoxColors.Bad, fontSize = 11.sp)
                }
            }
        }

        // Built-in presets.
        GlassCard(Modifier.fillMaxWidth()) {
            Column {
                Text("Built-in presets", color = SkyNoxColors.TextSecondary, fontSize = 13.sp)
                Spacer(Modifier.height(10.dp))
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    listOf("PvP", "Survival", "Low-End FPS", "Cinematic").forEach { preset ->
                        GhostButton(
                            text = preset,
                            accent = if (AppState.profiles.active == preset) SkyNoxColors.Good else SkyNoxColors.Magenta,
                            onClick = { AppState.applyProfile(preset) }
                        )
                    }
                }
                Text(
                    "Presets and user profiles share the same store; loading a preset switches the active profile.",
                    color = SkyNoxColors.TextMuted,
                    fontSize = 11.sp
                )
            }
        }

        // Profile list.
        Text("All profiles", color = SkyNoxColors.TextPrimary, fontWeight = FontWeight.Bold, fontSize = 15.sp)
        val names = AppState.profiles.names
        LazyColumn(Modifier.height(((names.size.coerceAtMost(6)) * 64 + 12).dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            items(names, key = { it }) { name ->
                val active = name == AppState.profiles.active
                GlassCard(Modifier.fillMaxWidth(), selected = active) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Icon(
                            if (active) Icons.Filled.Check else Icons.Filled.Layers,
                            contentDescription = null,
                            tint = if (active) SkyNoxColors.Good else SkyNoxColors.TextMuted,
                            modifier = Modifier.size(18.dp)
                        )
                        Spacer(Modifier.size(10.dp))
                        Column(Modifier.weight(1f)) {
                            Text(name, color = SkyNoxColors.TextPrimary, fontWeight = FontWeight.SemiBold, fontSize = 14.sp)
                            Text(
                                if (active) "Active - loaded into the module manager" else "Tap Load to activate",
                                color = SkyNoxColors.TextSecondary,
                                fontSize = 11.sp
                            )
                        }
                        if (!active && name != "Default") {
                            GhostButton(
                                text = if (confirmDelete == name) "Confirm?" else "Delete",
                                accent = if (confirmDelete == name) SkyNoxColors.Bad else SkyNoxColors.TextSecondary,
                                onClick = {
                                    if (confirmDelete == name) {
                                        AppState.deleteProfile(name)
                                        confirmDelete = null
                                    } else {
                                        confirmDelete = name
                                    }
                                }
                            )
                        }
                        Spacer(Modifier.width(8.dp))
                        if (!active) {
                            GhostButton(text = "Load", onClick = { AppState.applyProfile(name) })
                        } else {
                            Tag("ACTIVE", SkyNoxColors.Good)
                        }
                    }
                }
            }
        }

        // Per-server bindings (read-only here; edited in the in-game Profiles panel).
        GlassCard(Modifier.fillMaxWidth()) {
            Column {
                Text("Per-server auto profiles", color = SkyNoxColors.TextPrimary, fontWeight = FontWeight.SemiBold, fontSize = 14.sp)
                Spacer(Modifier.height(4.dp))
                val per = AppState.profiles.perServer
                if (per.isEmpty()) {
                    Text(
                        "No bindings yet. In the in-game ClickGUI (Profiles panel) you can assign a profile to a server address; it loads automatically when the engine reports that server.",
                        color = SkyNoxColors.TextSecondary,
                        fontSize = 12.sp,
                        lineHeight = 17.sp
                    )
                } else {
                    per.forEach { (server, profile) ->
                        Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.padding(vertical = 3.dp)) {
                            Icon(Icons.Filled.Dns, contentDescription = null, tint = SkyNoxColors.Purple, modifier = Modifier.size(14.dp))
                            Spacer(Modifier.size(8.dp))
                            Text("$server", color = SkyNoxColors.TextPrimary, fontSize = 13.sp)
                            Spacer(Modifier.size(6.dp))
                            Text("->", color = SkyNoxColors.TextMuted, fontSize = 13.sp)
                            Spacer(Modifier.size(6.dp))
                            Text(profile, color = SkyNoxColors.Magenta, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                        }
                    }
                }
            }
        }
        Spacer(Modifier.height(8.dp))
    }
}
