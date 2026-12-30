package com.rocksky.skynox.ui.screens

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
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
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Extension
import androidx.compose.material.icons.filled.Search
import androidx.compose.material.icons.outlined.Bolt
import androidx.compose.material.icons.outlined.Gamepad
import androidx.compose.material.icons.outlined.Handyman
import androidx.compose.material.icons.outlined.Monitor
import androidx.compose.material.icons.outlined.Visibility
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
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.rocksky.skynox.ui.AppState
import com.rocksky.skynox.ui.components.AccentSwitch
import com.rocksky.skynox.ui.components.EmptyState
import com.rocksky.skynox.ui.components.SectionTitle
import com.rocksky.skynox.ui.components.Tag
import com.rocksky.skynox.ui.theme.SkyNoxColors
import com.rocksky.skynox.ui.ModuleItem

private fun categoryIcon(category: String): ImageVector = when (category) {
    "Visual" -> Icons.Outlined.Visibility
    "HUD" -> Icons.Outlined.Monitor
    "Performance" -> Icons.Outlined.Bolt
    "PvP" -> Icons.Outlined.Gamepad
    else -> Icons.Outlined.Handyman
}

/**
 * Launcher-side module manager: search, category tabs and every module with a real toggle wired to
 * the native ModuleManager. The full settings drawer lives in the in-game ClickGUI; this screen
 * covers quick on/off while you are not in game.
 */
@Composable
fun ModulesScreen() {
    var search by rememberSaveable { mutableStateOf("") }
    var category by rememberSaveable { mutableStateOf("All") }
    var enabledOnly by rememberSaveable { mutableStateOf(false) }

    LaunchedEffect(Unit) { AppState.refresh() }

    val all = AppState.modules
    val filtered = remember(all, search, category, enabledOnly) {
        all.filter { m ->
            (category == "All" || m.category == category) &&
                (!enabledOnly || m.enabled) &&
                (search.isBlank() ||
                    m.name.contains(search, ignoreCase = true) ||
                    m.description.contains(search, ignoreCase = true) ||
                    m.id.contains(search, ignoreCase = true))
        }
    }

    Column(Modifier.fillMaxSize().padding(20.dp), verticalArrangement = Arrangement.spacedBy(14.dp)) {
        SectionTitle("Modules", "${AppState.stats.modulesEnabled} of ${AppState.stats.modulesTotal} enabled")

        OutlinedTextField(
            value = search,
            onValueChange = { search = it },
            modifier = Modifier.fillMaxWidth(),
            placeholder = { Text("Search ${AppState.stats.modulesTotal} modules...") },
            leadingIcon = { Icon(Icons.Filled.Search, contentDescription = null) },
            singleLine = true,
            shape = RoundedCornerShape(14.dp),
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

        // Category tabs + Enabled Only toggle.
        Row(
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(8.dp),
            modifier = Modifier.horizontalScroll(rememberScrollState())
        ) {
            (listOf("All") + AppState.categories).forEach { cat ->
                val selected = category == cat
                Box(
                    Modifier
                        .clip(RoundedCornerShape(20.dp))
                        .background(
                            if (selected) SkyNoxColors.AccentGradientHorizontal
                            else Brush.horizontalGradient(listOf(SkyNoxColors.SurfaceHigh, SkyNoxColors.SurfaceHigh))
                        )
                        .border(
                            1.dp,
                            if (selected) Color.Transparent else SkyNoxColors.Stroke,
                            RoundedCornerShape(20.dp)
                        )
                        .clickable { category = cat }
                        .padding(horizontal = 16.dp, vertical = 8.dp)
                ) {
                    Text(
                        cat,
                        color = if (selected) Color.White else SkyNoxColors.TextSecondary,
                        fontWeight = if (selected) FontWeight.Bold else FontWeight.Medium,
                        fontSize = 13.sp
                    )
                }
            }
            Spacer(Modifier.width(6.dp))
            Row(
                verticalAlignment = Alignment.CenterVertically,
                modifier = Modifier
                    .clip(RoundedCornerShape(20.dp))
                    .background(SkyNoxColors.SurfaceHigh)
                    .border(1.dp, SkyNoxColors.Stroke, RoundedCornerShape(20.dp))
                    .padding(horizontal = 14.dp)
            ) {
                Text("Enabled only", color = SkyNoxColors.TextSecondary, fontSize = 13.sp)
                AccentSwitch(checked = enabledOnly, onCheckedChange = { enabledOnly = it })
            }
        }

        if (filtered.isEmpty()) {
            EmptyState(
                icon = Icons.Filled.Extension,
                title = "No modules match",
                detail = "Try another category or clear the search."
            )
        } else {
            LazyColumn(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                items(filtered, key = { it.id }) { m -> ModuleRow(m) }
            }
        }
    }
}

@Composable
private fun ModuleRow(m: ModuleItem) {
    val shape = RoundedCornerShape(16.dp)
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clip(shape)
            .background(SkyNoxColors.SurfaceHigh.copy(alpha = if (m.enabled) 0.95f else 0.7f))
            .border(
                1.dp,
                if (m.enabled) SkyNoxColors.Magenta.copy(alpha = 0.5f) else SkyNoxColors.Stroke,
                shape
            )
            .padding(horizontal = 14.dp, vertical = 10.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Box(
            Modifier
                .size(38.dp)
                .clip(CircleShape)
                .background(if (m.enabled) SkyNoxColors.Magenta.copy(alpha = 0.2f) else SkyNoxColors.Bg),
            contentAlignment = Alignment.Center
        ) {
            Icon(
                categoryIcon(m.category),
                contentDescription = m.category,
                tint = if (m.enabled) SkyNoxColors.Magenta else SkyNoxColors.TextMuted,
                modifier = Modifier.size(19.dp)
            )
        }
        Spacer(Modifier.size(12.dp))
        Column(Modifier.weight(1f)) {
            Text(
                m.name,
                color = SkyNoxColors.TextPrimary,
                fontWeight = FontWeight.SemiBold,
                fontSize = 14.sp,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis
            )
            Text(
                m.description,
                color = SkyNoxColors.TextSecondary,
                fontSize = 12.sp,
                lineHeight = 16.sp,
                maxLines = 2,
                overflow = TextOverflow.Ellipsis
            )
            if (m.engine) {
                Spacer(Modifier.height(4.dp))
                Row {
                    Tag("ENGINE", SkyNoxColors.Warn)
                    Spacer(Modifier.size(6.dp))
                    if (m.requirement.isNotBlank()) {
                        Text(
                            m.requirement,
                            color = SkyNoxColors.TextMuted,
                            fontSize = 10.sp,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis
                        )
                    }
                }
            }
        }
        Spacer(Modifier.size(10.dp))
        AccentSwitch(
            checked = m.enabled,
            onCheckedChange = { on -> AppState.setModuleEnabled(m.id, on) }
        )
    }
}
