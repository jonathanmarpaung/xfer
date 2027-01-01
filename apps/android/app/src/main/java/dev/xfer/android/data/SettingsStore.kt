package dev.xfer.android.data

import android.app.ActivityManager
import android.content.Context
import android.os.Build
import androidx.datastore.preferences.core.booleanPreferencesKey
import androidx.datastore.preferences.core.edit
import androidx.datastore.preferences.core.intPreferencesKey
import androidx.datastore.preferences.core.stringPreferencesKey
import androidx.datastore.preferences.preferencesDataStore
import dev.xfer.android.model.XferSettings
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.map

private val Context.dataStore by preferencesDataStore(name = "xfer_settings")

class SettingsStore(private val context: Context) {
  private val kName = stringPreferencesKey("device_name")
  private val kTheme = stringPreferencesKey("theme")
  private val kCrypto = intPreferencesKey("crypto_mode")
  private val kPool = intPreferencesKey("pool_mib")
  private val kCh = intPreferencesKey("max_channels")
  private val kPort = intPreferencesKey("tcp_port")
  private val kLz4 = booleanPreferencesKey("enable_lz4")
  private val kResume = booleanPreferencesKey("enable_resume")
  private val kConflict = intPreferencesKey("conflict_policy")

  private fun defaultPoolMib(): Int {
    val am = context.getSystemService(Context.ACTIVITY_SERVICE) as? ActivityManager
    val mi = ActivityManager.MemoryInfo()
    am?.getMemoryInfo(mi)
    val totalGb = mi.totalMem / (1024L * 1024L * 1024L)
    return if (totalGb in 1..4) 32 else 64
  }

  val settingsFlow: Flow<XferSettings> = context.dataStore.data.map { p ->
    XferSettings(
      deviceName = p[kName] ?: Build.MODEL.take(64).ifBlank { "Android-Device" },
      theme = p[kTheme] ?: "system",
      cryptoMode = (p[kCrypto] ?: 1).coerceIn(0, 1),
      poolMib = (p[kPool] ?: defaultPoolMib()).coerceIn(32, 128),
      maxChannels = (p[kCh] ?: 4).coerceIn(1, 4),
      tcpPort = (p[kPort] ?: 47911).coerceIn(1024, 65535),
      enableLz4 = p[kLz4] ?: true,
      enableResume = p[kResume] ?: true,
      conflictPolicy = (p[kConflict] ?: 0).coerceIn(0, 2),
    )
  }

  suspend fun update(transform: (XferSettings) -> XferSettings) {
    context.dataStore.edit { p ->
      val cur = XferSettings(
        deviceName = p[kName] ?: Build.MODEL.take(64).ifBlank { "Android-Device" },
        theme = p[kTheme] ?: "system",
        cryptoMode = (p[kCrypto] ?: 1).coerceIn(0, 1),
        poolMib = (p[kPool] ?: defaultPoolMib()).coerceIn(32, 128),
        maxChannels = (p[kCh] ?: 4).coerceIn(1, 4),
        tcpPort = (p[kPort] ?: 47911).coerceIn(1024, 65535),
        enableLz4 = p[kLz4] ?: true,
        enableResume = p[kResume] ?: true,
        conflictPolicy = (p[kConflict] ?: 0).coerceIn(0, 2),
      )
      val next = transform(cur)
      p[kName] = next.deviceName.replace("\r", "").replace("\n", "").take(64)
      p[kTheme] = next.theme
      p[kCrypto] = next.cryptoMode.coerceIn(0, 1)
      p[kPool] = next.poolMib.coerceIn(32, 128)
      p[kCh] = next.maxChannels.coerceIn(1, 4)
      p[kPort] = next.tcpPort.coerceIn(1024, 65535)
      p[kLz4] = next.enableLz4
      p[kResume] = next.enableResume
      p[kConflict] = next.conflictPolicy.coerceIn(0, 2)
    }
  }
}
