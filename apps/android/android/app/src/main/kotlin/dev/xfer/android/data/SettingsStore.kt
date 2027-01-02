package dev.xfer.android.data
import android.app.ActivityManager
import android.content.Context
import android.os.Build
import androidx.datastore.preferences.core.*
import androidx.datastore.preferences.preferencesDataStore
import dev.xfer.android.model.XferSettings
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.map

private val Context.dataStore by preferencesDataStore(name = "xfer_settings")

class SettingsStore(private val context: Context) {
  private val kName = stringPreferencesKey("device_name")
  private val kTheme = stringPreferencesKey("theme")
  private val kCrypto = intPreferencesKey("crypto_mode")
  private val kIntegrity = intPreferencesKey("integrity_mode")
  private val kPool = intPreferencesKey("pool_mib")
  private val kCh = intPreferencesKey("max_channels")
  private val kPort = intPreferencesKey("tcp_port")
  private val kLz4 = booleanPreferencesKey("enable_lz4")
  private val kResume = booleanPreferencesKey("enable_resume")
  private val kAsyncFin = booleanPreferencesKey("enable_async_finalize")
  private val kConflict = intPreferencesKey("conflict_policy")
  private val kTrusted = stringSetPreferencesKey("trusted_fingerprints")
  private val fpRegex = Regex("^[0-9a-f]{64}$")

  private fun defaultPoolMib(): Int {
    val am = context.getSystemService(Context.ACTIVITY_SERVICE) as? ActivityManager
    val mi = ActivityManager.MemoryInfo(); am?.getMemoryInfo(mi)
    val totalGb = mi.totalMem / (1024L * 1024L * 1024L)
    return if (totalGb in 1..4) 32 else 64
  }
  private fun fromPrefs(p: Preferences): XferSettings = XferSettings(
    deviceName = p[kName] ?: Build.MODEL.take(64).ifBlank { "Android-Device" },
    theme = p[kTheme] ?: "system", cryptoMode = (p[kCrypto] ?: 1).coerceIn(0, 2),
    integrityMode = (p[kIntegrity] ?: 2).coerceIn(0, 2),
    poolMib = (p[kPool] ?: defaultPoolMib()).coerceIn(32, 128),
    maxChannels = (p[kCh] ?: 4).coerceIn(1, 4), tcpPort = (p[kPort] ?: 47911).coerceIn(1024, 65535),
    enableLz4 = p[kLz4] ?: true, enableResume = p[kResume] ?: true,
    enableAsyncFinalize = p[kAsyncFin] ?: true, conflictPolicy = (p[kConflict] ?: 0).coerceIn(0, 3),
  )
  val settingsFlow: Flow<XferSettings> = context.dataStore.data.map { fromPrefs(it) }
  suspend fun getCurrent(): XferSettings = fromPrefs(context.dataStore.data.first())
  suspend fun updateFromMap(map: Map<*, *>): XferSettings {
    var updated = getCurrent()
    context.dataStore.edit { p ->
      val cur = fromPrefs(p)
      val next = XferSettings(
        deviceName = ((map["deviceName"] as? String) ?: cur.deviceName).replace("\r", "").replace("\n", "").trim().take(64).ifBlank { "Android-Device" },
        theme = ((map["theme"] as? String) ?: cur.theme).let { if (it == "light" || it == "dark") it else "system" },
        cryptoMode = ((map["cryptoMode"] as? Number)?.toInt() ?: cur.cryptoMode).coerceIn(0, 2),
        integrityMode = ((map["integrityMode"] as? Number)?.toInt() ?: cur.integrityMode).coerceIn(0, 2),
        poolMib = ((map["poolMib"] as? Number)?.toInt() ?: cur.poolMib).coerceIn(32, 128),
        maxChannels = ((map["maxChannels"] as? Number)?.toInt() ?: cur.maxChannels).coerceIn(1, 4),
        tcpPort = ((map["tcpPort"] as? Number)?.toInt() ?: cur.tcpPort).coerceIn(1024, 65535),
        enableLz4 = (map["enableLz4"] as? Boolean) ?: cur.enableLz4,
        enableResume = (map["enableResume"] as? Boolean) ?: cur.enableResume,
        enableAsyncFinalize = (map["enableAsyncFinalize"] as? Boolean) ?: cur.enableAsyncFinalize,
        conflictPolicy = ((map["conflictPolicy"] as? Number)?.toInt() ?: cur.conflictPolicy).coerceIn(0, 3),
      )
      p[kName] = next.deviceName; p[kTheme] = next.theme; p[kCrypto] = next.cryptoMode
      p[kIntegrity] = next.integrityMode; p[kPool] = next.poolMib; p[kCh] = next.maxChannels
      p[kPort] = next.tcpPort; p[kLz4] = next.enableLz4; p[kResume] = next.enableResume
      p[kAsyncFin] = next.enableAsyncFinalize; p[kConflict] = next.conflictPolicy
      updated = next
    }
    return updated
  }
  suspend fun isTrusted(fp: String): Boolean = fpRegex.matches(fp) && fp in (context.dataStore.data.first()[kTrusted] ?: emptySet())
  suspend fun addTrusted(fp: String) { if (fpRegex.matches(fp)) context.dataStore.edit { p -> p[kTrusted] = (p[kTrusted] ?: emptySet()) + fp } }
}
