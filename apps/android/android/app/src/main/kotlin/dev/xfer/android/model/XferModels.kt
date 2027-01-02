package dev.xfer.android.model
import android.net.Uri
data class XferSettings(
  val deviceName: String = "Android-Device", val theme: String = "system",
  val cryptoMode: Int = 1, val integrityMode: Int = 2, val poolMib: Int = 64,
  val maxChannels: Int = 4, val tcpPort: Int = 47911,
  val enableLz4: Boolean = true, val enableResume: Boolean = true,
  val enableAsyncFinalize: Boolean = true, val conflictPolicy: Int = 0,
) {
  fun toMap(): Map<String, Any> = mapOf(
    "deviceName" to deviceName, "theme" to theme, "cryptoMode" to cryptoMode,
    "integrityMode" to integrityMode, "poolMib" to poolMib, "maxChannels" to maxChannels,
    "tcpPort" to tcpPort, "enableLz4" to enableLz4, "enableResume" to enableResume,
    "enableAsyncFinalize" to enableAsyncFinalize, "conflictPolicy" to conflictPolicy,
  )
  fun normalizedIntegrity(): Int {
    var integ = integrityMode.coerceIn(0, 2); val crypto = cryptoMode.coerceIn(0, 2)
    if (crypto == 0 && integ == 2) integ = 0
    if (integ == 1 && (crypto != 0 || enableLz4)) integ = if (crypto == 0) 0 else 2
    return integ
  }
}
data class SourceItem(val relPath: String, val size: Long, val mtimeNs: Long, val uri: Uri?, val isDir: Boolean) {
  fun toMap(): Map<String, Any> = mapOf("relPath" to relPath, "size" to size, "isDir" to isDir)
}
data class TransferState(
  val isActive: Boolean = false, val isReceiving: Boolean = false, val stateCode: Int = 0,
  val lastError: Int = 0, val errorHint: String = "", val errorDetails: String = "", val totalBytes: Long = 0L,
  val diskBytesDone: Long = 0L, val totalFiles: Int = 0, val filesDone: Int = 0,
  val filesSkipped: Int = 0, val netBps: Long = 0L, val etaSeconds: Long = 0L,
  val listeningIp: String? = null, val listeningPort: Int = 0, val pairingUri: String? = null,
  val isExporting: Boolean = false, val isPaused: Boolean = false, val activeChannels: Int = 0,
  val isEncrypted: Boolean = false, val isAtRest: Boolean = false,
) {
  fun toMap(): Map<String, Any?> = mapOf(
    "event" to "transfer_state", "isActive" to isActive, "isReceiving" to isReceiving,
    "stateCode" to stateCode, "lastError" to lastError, "errorHint" to errorHint, "errorDetails" to errorDetails,
    "totalBytes" to totalBytes, "diskBytesDone" to diskBytesDone, "totalFiles" to totalFiles,
    "filesDone" to filesDone, "filesSkipped" to filesSkipped, "netBps" to netBps,
    "etaSeconds" to etaSeconds, "listeningIp" to listeningIp, "listeningPort" to listeningPort,
    "pairingUri" to pairingUri, "isExporting" to isExporting, "isPaused" to isPaused,
    "activeChannels" to activeChannels, "isEncrypted" to isEncrypted, "isAtRest" to isAtRest,
  )
}
fun stateName(code: Int): String = when (code) {
  0 -> "Idle"; 1 -> "Handshake"; 2 -> "Authenticating"; 3 -> "Syncing Manifest"
  4 -> "Transferring"; 5 -> "Paused"; 6 -> "Finalizing"; 7 -> "Completed"
  8 -> "Cancelled"; 9 -> "Failed"; else -> "Unknown"
}
