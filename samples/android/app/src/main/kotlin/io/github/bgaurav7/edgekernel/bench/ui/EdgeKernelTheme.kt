package io.github.bgaurav7.edgekernel.bench.ui

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color

private val Primary            = Color(0xFF9575E8)
private val OnPrimary          = Color(0xFFFFFFFF)
private val PrimaryContainer   = Color(0xFFEDE7FF)
private val OnPrimaryContainer = Color(0xFF21005D)
private val Secondary            = Color(0xFFC5E07A)
private val OnSecondary          = Color(0xFF1A2E00)
private val SecondaryContainer   = Color(0xFFD8F491)
private val OnSecondaryContainer = Color(0xFF1A2E00)
private val Tertiary             = Color(0xFF7B6FA0)
private val OnTertiary           = Color(0xFFFFFFFF)
private val TertiaryContainer    = Color(0xFFEEDCFF)
private val OnTertiaryContainer  = Color(0xFF31185A)
private val Error            = Color(0xFFBA1A1A)
private val OnError          = Color(0xFFFFFFFF)
private val ErrorContainer   = Color(0xFFFFDAD6)
private val OnErrorContainer = Color(0xFF410002)
private val Background   = Color(0xFFFFFBFF)
private val OnBackground = Color(0xFF1C1B1F)
private val Surface        = Color(0xFFFFFBFF)
private val OnSurface      = Color(0xFF1C1B1F)
private val SurfaceVariant   = Color(0xFFE7E0EC)
private val OnSurfaceVariant = Color(0xFF49454F)
private val Outline        = Color(0xFF79747E)
private val OutlineVariant = Color(0xFFCAC4D0)

private val EdgeKernelColorScheme = lightColorScheme(
    primary            = Primary,
    onPrimary          = OnPrimary,
    primaryContainer   = PrimaryContainer,
    onPrimaryContainer = OnPrimaryContainer,
    secondary            = Secondary,
    onSecondary          = OnSecondary,
    secondaryContainer   = SecondaryContainer,
    onSecondaryContainer = OnSecondaryContainer,
    tertiary             = Tertiary,
    onTertiary           = OnTertiary,
    tertiaryContainer    = TertiaryContainer,
    onTertiaryContainer  = OnTertiaryContainer,
    error            = Error,
    onError          = OnError,
    errorContainer   = ErrorContainer,
    onErrorContainer = OnErrorContainer,
    background   = Background,
    onBackground = OnBackground,
    surface        = Surface,
    onSurface      = OnSurface,
    surfaceVariant   = SurfaceVariant,
    onSurfaceVariant = OnSurfaceVariant,
    outline        = Outline,
    outlineVariant = OutlineVariant,
)

@Composable
fun EdgeKernelTheme(content: @Composable () -> Unit) {
    MaterialTheme(
        colorScheme = EdgeKernelColorScheme,
        content = content
    )
}
