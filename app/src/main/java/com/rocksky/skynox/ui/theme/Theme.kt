package com.rocksky.skynox.ui.theme

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.Font
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.sp
import com.rocksky.skynox.R

/** SkyNox brand palette: crimson -> magenta -> purple gradient on obsidian surfaces. */
object SkyNoxColors {
    val Crimson = Color(0xFFFF606C)
    val Magenta = Color(0xFFF24898)
    val Purple = Color(0xFFB252FF)
    val Bg = Color(0xFF0B0A10)
    val Surface = Color(0xFF13111C)
    val SurfaceHigh = Color(0xFF1C1829)
    val Stroke = Color(0xFF2C2542)
    val TextPrimary = Color(0xFFF8F7FC)
    val TextSecondary = Color(0xFFA9A2BE)
    val TextMuted = Color(0xFF6E6690)
    val Good = Color(0xFF60E6A0)
    val Warn = Color(0xFFFFC857)
    val Bad = Color(0xFFFF6070)

    val AccentGradient = Brush.linearGradient(listOf(Crimson, Magenta, Purple))
    val AccentGradientHorizontal = Brush.horizontalGradient(listOf(Crimson, Magenta, Purple))
}

/** Inter (bundled in assets/fonts for the in-game ImGui as well as res/font for Compose). */
val InterFamily = FontFamily(
    Font(R.font.inter_regular, FontWeight.Normal),
    Font(R.font.inter_regular, FontWeight.Light),
    Font(R.font.inter_regular, FontWeight.Medium),
    Font(R.font.inter_bold, FontWeight.SemiBold),
    Font(R.font.inter_bold, FontWeight.Bold),
    Font(R.font.inter_bold, FontWeight.ExtraBold),
    Font(R.font.inter_bold, FontWeight.Black)
)

private val SkyNoxScheme = darkColorScheme(
    primary = SkyNoxColors.Magenta,
    onPrimary = Color.White,
    primaryContainer = Color(0xFF3A1633),
    onPrimaryContainer = SkyNoxColors.TextPrimary,
    secondary = SkyNoxColors.Purple,
    onSecondary = Color.White,
    secondaryContainer = Color(0xFF2A1840),
    onSecondaryContainer = SkyNoxColors.TextPrimary,
    tertiary = SkyNoxColors.Crimson,
    onTertiary = Color.White,
    background = SkyNoxColors.Bg,
    onBackground = SkyNoxColors.TextPrimary,
    surface = SkyNoxColors.Surface,
    onSurface = SkyNoxColors.TextPrimary,
    surfaceVariant = SkyNoxColors.SurfaceHigh,
    onSurfaceVariant = SkyNoxColors.TextSecondary,
    outline = SkyNoxColors.Stroke,
    outlineVariant = SkyNoxColors.Stroke,
    error = SkyNoxColors.Bad,
    onError = Color.White
)

private fun baseTypography(): Typography {
    val base = Typography()
    fun TextStyle.brand(weight: FontWeight = FontWeight.Normal) =
        copy(fontFamily = InterFamily, fontWeight = weight, letterSpacing = letterSpacing)
    return Typography(
        displayLarge = base.displayLarge.brand(FontWeight.Bold),
        displayMedium = base.displayMedium.brand(FontWeight.Bold),
        displaySmall = base.displaySmall.brand(FontWeight.Bold),
        headlineLarge = base.headlineLarge.brand(FontWeight.Bold),
        headlineMedium = base.headlineMedium.brand(FontWeight.Bold),
        headlineSmall = base.headlineSmall.brand(FontWeight.SemiBold),
        titleLarge = base.titleLarge.brand(FontWeight.Bold),
        titleMedium = base.titleMedium.brand(FontWeight.SemiBold),
        titleSmall = base.titleSmall.brand(FontWeight.SemiBold),
        bodyLarge = base.bodyLarge.brand(),
        bodyMedium = base.bodyMedium.brand(),
        bodySmall = base.bodySmall.brand(),
        labelLarge = base.labelLarge.brand(FontWeight.SemiBold),
        labelMedium = base.labelMedium.brand(FontWeight.SemiBold),
        labelSmall = base.labelSmall.brand(FontWeight.Medium)
    )
}

private val SkyNoxTypography = baseTypography()

@Composable
fun SkyNoxTheme(content: @Composable () -> Unit) {
    MaterialTheme(
        colorScheme = SkyNoxScheme,
        typography = SkyNoxTypography,
        content = content
    )
}

/** Monospace style used for logs, coordinates and JSON-ish values. */
val MonoStyle = TextStyle(
    fontFamily = FontFamily.Monospace,
    fontSize = 12.sp,
    lineHeight = 17.sp,
    color = SkyNoxColors.TextSecondary
)
