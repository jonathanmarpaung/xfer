package dev.xfer.android.ui.theme

import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color

private val LightColors = lightColorScheme(
  primary = Color(0xFF2563EB),
  onPrimary = Color.White,
  background = Color(0xFFF6F7F9),
  surface = Color.White,
  onSurface = Color(0xFF111827),
)

private val DarkColors = darkColorScheme(
  primary = Color(0xFF3B82F6),
  onPrimary = Color.White,
  background = Color(0xFF111317),
  surface = Color(0xFF1A1D24),
  onSurface = Color(0xFFF3F4F6),
)

@Composable
fun XferTheme(themeMode: String = "system", content: @Composable () -> Unit) {
  val dark = when (themeMode) {
    "dark" -> true
    "light" -> false
    else -> isSystemInDarkTheme()
  }
  MaterialTheme(colorScheme = if (dark) DarkColors else LightColors, content = content)
}
