package com.rocksky.skynox.ui.components

import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.rocksky.skynox.ui.theme.SkyNoxColors

/**
 * Brand backdrop: an obsidian field with slowly drifting crimson / magenta / purple radial
 * glows clipped by a vertical gradient. Drawn entirely with Compose Canvas primitives.
 */
@Composable
fun SkyNoxBackdrop(modifier: Modifier = Modifier) {
    val transition = rememberInfiniteTransition(label = "backdrop")
    val phase by transition.animateFloat(
        initialValue = 0f,
        targetValue = 1f,
        animationSpec = infiniteRepeatable(tween(14000, easing = LinearEasing), RepeatMode.Reverse),
        label = "phase"
    )
    Canvas(modifier = modifier.fillMaxSize()) {
        val w = size.width
        val h = size.height
        drawRect(
            brush = Brush.verticalGradient(
                listOf(Color(0xFF0E0A18), SkyNoxColors.Bg, Color(0xFF08070D)),
                startY = 0f,
                endY = h
            )
        )
        // Crimson glow, top-left.
        drawCircle(
            brush = Brush.radialGradient(
                colors = listOf(SkyNoxColors.Crimson.copy(alpha = 0.34f), Color.Transparent),
                center = Offset(w * (0.16f + 0.05f * phase), h * 0.10f),
                radius = w * 0.55f
            ),
            radius = w * 0.55f,
            center = Offset(w * (0.16f + 0.05f * phase), h * 0.10f)
        )
        // Magenta glow, centre.
        drawCircle(
            brush = Brush.radialGradient(
                colors = listOf(SkyNoxColors.Magenta.copy(alpha = 0.22f), Color.Transparent),
                center = Offset(w * (0.52f + 0.06f * (1f - phase)), h * 0.46f),
                radius = w * 0.42f
            ),
            radius = w * 0.42f,
            center = Offset(w * (0.52f + 0.06f * (1f - phase)), h * 0.46f)
        )
        // Purple glow, bottom-right.
        drawCircle(
            brush = Brush.radialGradient(
                colors = listOf(SkyNoxColors.Purple.copy(alpha = 0.36f), Color.Transparent),
                center = Offset(w * (0.90f - 0.05f * phase), h * 0.92f),
                radius = w * 0.60f
            ),
            radius = w * 0.60f,
            center = Offset(w * (0.90f - 0.05f * phase), h * 0.92f)
        )
        // Fine scanline texture for an obsidian-glass feel.
        val lines = 46
        val step = h / lines
        var y = 0f
        while (y < h) {
            drawRect(color = Color.White.copy(alpha = 0.012f), topLeft = Offset(0f, y), size = Size(w, 1f))
            y += step
        }
    }
}

/** Frosted obsidian card with a hairline border and optional gradient rim when selected. */
@Composable
fun GlassCard(
    modifier: Modifier = Modifier,
    selected: Boolean = false,
    onClick: (() -> Unit)? = null,
    padding: PaddingValues = PaddingValues(16.dp),
    content: @Composable () -> Unit
) {
    val shape = RoundedCornerShape(20.dp)
    val base = modifier
        .shadow(if (selected) 14.dp else 6.dp, shape, ambientColor = SkyNoxColors.Magenta, spotColor = SkyNoxColors.Purple)
        .clip(shape)
        .background(
            Brush.linearGradient(
                listOf(
                    SkyNoxColors.SurfaceHigh.copy(alpha = 0.92f),
                    SkyNoxColors.Surface.copy(alpha = 0.88f)
                )
            )
        )
        .border(
            width = if (selected) 1.4.dp else 1.dp,
            brush = if (selected) {
                Brush.horizontalGradient(listOf(SkyNoxColors.Crimson, SkyNoxColors.Magenta, SkyNoxColors.Purple))
            } else {
                Brush.horizontalGradient(listOf(SkyNoxColors.Stroke, SkyNoxColors.Stroke.copy(alpha = 0.55f)))
            },
            shape = shape
        )
    Box(modifier = if (onClick != null) base.clickable(onClick = onClick) else base) {
        Box(Modifier.padding(padding)) { content() }
    }
}

/** Solid gradient call-to-action button (crimson -> magenta -> purple). */
@Composable
fun GradientButton(
    text: String,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    icon: ImageVector? = null,
    enabled: Boolean = true,
    height: Dp = 58.dp,
    fontSize: Int = 16
) {
    val shape = RoundedCornerShape(height / 2)
    Box(
        modifier = modifier
            .height(height)
            .alpha(if (enabled) 1f else 0.45f)
            .shadow(if (enabled) 18.dp else 0.dp, shape, ambientColor = SkyNoxColors.Magenta, spotColor = SkyNoxColors.Crimson)
            .clip(shape)
            .background(SkyNoxColors.AccentGradientHorizontal)
            .clickable(enabled = enabled, onClick = onClick),
        contentAlignment = Alignment.Center
    ) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.Center) {
            if (icon != null) {
                Icon(icon, contentDescription = null, tint = Color.White, modifier = Modifier.size(22.dp))
                Spacer(Modifier.width(10.dp))
            }
            Text(
                text = text,
                color = Color.White,
                fontWeight = FontWeight.Bold,
                fontSize = fontSize.sp,
                letterSpacing = 0.6.sp,
                maxLines = 1
            )
        }
    }
}

/** Outlined secondary button with glass background. */
@Composable
fun GhostButton(
    text: String,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    icon: ImageVector? = null,
    enabled: Boolean = true,
    height: Dp = 46.dp,
    accent: Color = SkyNoxColors.Magenta
) {
    val shape = RoundedCornerShape(height / 2)
    Row(
        modifier = modifier
            .height(height)
            .alpha(if (enabled) 1f else 0.4f)
            .clip(shape)
            .background(SkyNoxColors.SurfaceHigh.copy(alpha = 0.85f))
            .border(1.dp, accent.copy(alpha = 0.55f), shape)
            .clickable(enabled = enabled, onClick = onClick)
            .padding(horizontal = 18.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.Center
    ) {
        if (icon != null) {
            Icon(icon, contentDescription = null, tint = accent, modifier = Modifier.size(18.dp))
            Spacer(Modifier.width(8.dp))
        }
        Text(text, color = SkyNoxColors.TextPrimary, fontWeight = FontWeight.SemiBold, fontSize = 14.sp, maxLines = 1)
    }
}

/** Small rounded status tag. */
@Composable
fun Tag(text: String, color: Color, modifier: Modifier = Modifier) {
    Box(
        modifier = modifier
            .clip(RoundedCornerShape(8.dp))
            .background(color.copy(alpha = 0.16f))
            .border(1.dp, color.copy(alpha = 0.45f), RoundedCornerShape(8.dp))
            .padding(horizontal = 8.dp, vertical = 3.dp)
    ) {
        Text(text, color = color, fontSize = 10.sp, fontWeight = FontWeight.Bold, letterSpacing = 0.5.sp, maxLines = 1)
    }
}

/** Material3 switch tinted with the SkyNox gradient endpoints. */
@Composable
fun AccentSwitch(checked: Boolean, onCheckedChange: (Boolean) -> Unit, enabled: Boolean = true) {
    Switch(
        checked = checked,
        onCheckedChange = onCheckedChange,
        enabled = enabled,
        colors = SwitchDefaults.colors(
            checkedThumbColor = Color.White,
            checkedTrackColor = SkyNoxColors.Magenta,
            checkedBorderColor = Color.Transparent,
            uncheckedThumbColor = SkyNoxColors.TextSecondary,
            uncheckedTrackColor = SkyNoxColors.SurfaceHigh,
            uncheckedBorderColor = SkyNoxColors.Stroke
        )
    )
}

/** Numeric KPI tile used on the dashboard. */
@Composable
fun StatTile(label: String, value: String, accent: Color, modifier: Modifier = Modifier, caption: String? = null) {
    GlassCard(modifier = modifier, padding = PaddingValues(14.dp)) {
        Column {
            Box(
                Modifier
                    .width(26.dp)
                    .height(3.dp)
                    .clip(CircleShape)
                    .background(accent)
            )
            Spacer(Modifier.height(10.dp))
            Text(value, color = SkyNoxColors.TextPrimary, fontWeight = FontWeight.Bold, fontSize = 20.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
            Spacer(Modifier.height(2.dp))
            Text(label, color = SkyNoxColors.TextSecondary, fontSize = 12.sp, fontWeight = FontWeight.Medium, maxLines = 1)
            if (caption != null) {
                Text(caption, color = SkyNoxColors.TextMuted, fontSize = 10.sp, maxLines = 2, overflow = TextOverflow.Ellipsis)
            }
        }
    }
}

/** Section heading with optional supporting copy. */
@Composable
fun SectionTitle(title: String, subtitle: String? = null, modifier: Modifier = Modifier) {
    Column(modifier = modifier) {
        Text(title, color = SkyNoxColors.TextPrimary, fontWeight = FontWeight.Bold, fontSize = 20.sp)
        if (subtitle != null) {
            Spacer(Modifier.height(2.dp))
            Text(subtitle, color = SkyNoxColors.TextSecondary, fontSize = 13.sp, lineHeight = 18.sp)
        }
    }
}

/** Horizontal gradient rule. */
@Composable
fun GradientRule(modifier: Modifier = Modifier, height: Dp = 2.dp) {
    Box(
        modifier
            .height(height)
            .clip(RoundedCornerShape(height))
            .background(SkyNoxColors.AccentGradientHorizontal)
    )
}

/** Centered status row used while native data loads. */
@Composable
fun InfoRow(icon: ImageVector, title: String, detail: String, tint: Color = SkyNoxColors.TextSecondary, trailing: (@Composable () -> Unit)? = null) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .padding(vertical = 8.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Box(
            Modifier
                .size(38.dp)
                .clip(RoundedCornerShape(12.dp))
                .background(tint.copy(alpha = 0.14f)),
            contentAlignment = Alignment.Center
        ) {
            Icon(icon, contentDescription = null, tint = tint, modifier = Modifier.size(20.dp))
        }
        Spacer(Modifier.width(12.dp))
        Column(Modifier.weight(1f)) {
            Text(title, color = SkyNoxColors.TextPrimary, fontWeight = FontWeight.SemiBold, fontSize = 14.sp)
            Text(detail, color = SkyNoxColors.TextSecondary, fontSize = 12.sp, lineHeight = 16.sp)
        }
        if (trailing != null) {
            Spacer(Modifier.width(8.dp))
            trailing()
        }
    }
}

/** Empty-state placeholder. */
@Composable
fun EmptyState(icon: ImageVector, title: String, detail: String, modifier: Modifier = Modifier) {
    Column(modifier = modifier.fillMaxWidth().padding(28.dp), horizontalAlignment = Alignment.CenterHorizontally) {
        Icon(icon, contentDescription = null, tint = SkyNoxColors.TextMuted, modifier = Modifier.size(42.dp))
        Spacer(Modifier.height(10.dp))
        Text(title, color = SkyNoxColors.TextPrimary, fontWeight = FontWeight.Bold, fontSize = 16.sp, textAlign = TextAlign.Center)
        Spacer(Modifier.height(4.dp))
        Text(detail, color = SkyNoxColors.TextSecondary, fontSize = 13.sp, textAlign = TextAlign.Center, lineHeight = 18.sp)
    }
}

/** Slowly pulsing glow used behind the PLAY button. */
@Composable
fun PulsingGlow(modifier: Modifier = Modifier, color: Color = SkyNoxColors.Magenta) {
    val transition = rememberInfiniteTransition(label = "glow")
    val pulse by transition.animateFloat(
        initialValue = 0.35f,
        targetValue = 0.85f,
        animationSpec = infiniteRepeatable(tween(2200), RepeatMode.Reverse),
        label = "pulse"
    )
    Canvas(modifier = modifier) {
        drawCircle(
            brush = Brush.radialGradient(
                colors = listOf(color.copy(alpha = 0.38f * pulse), Color.Transparent),
                center = center,
                radius = size.minDimension * 0.55f
            ),
            radius = size.minDimension * 0.55f,
            center = center
        )
    }
}
