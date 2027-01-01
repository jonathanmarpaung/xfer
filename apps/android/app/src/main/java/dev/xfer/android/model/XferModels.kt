package dev.xfer.android.model

import android.net.Uri

enum class XferTab(val label: String) {
  SEND("Send"),
  RECEIVE("Receive"),
  VAULT("Vault"),
  SETTINGS("Settings"),
}

data class XferSettings(
  val deviceName: String = "Android-Device",
  val theme: String = "system",
  val cryptoMode: Int = 1, // 0=none, 1=transit
  val poolMib: Int = 64,
  val maxChannels: Int = 4,
  val tcpPort: Int = 47911,
  val enableLz4: Boolean = true,
  val enableResume: Boolean = true,
  val conflictPolicy: Int = 0, // 0=rename, 1=overwrite, 2=skip
)

data class PeerInfo(
  val instanceId: Long,
  val ip: String,
  val port: Int,
  val osKind: Int,
  val flags: Int,
  val name: String,
) {
  val osLabel: String
    get() = when (osKind) {
      1 -> "Linux"
      2 -> "Windows"
      3 -> "macOS"
      5 -> "Android"
      else -> "Device"
    }
}

data class SourceItem(
  val relPath: String,
  val size: Long,
  val mtimeNs: Long,
  val uri: Uri?,
  val isDir: Boolean,
)

data class ParsedUri(
  val host: String,
  val port: Int,
  val pubkey: ByteArray,
  val qrPsk: ByteArray,
  val deviceName: String,
)

data class TransferState(
  val isActive: Boolean = false,
  val isReceiving: Boolean = false,
  val stateCode: Int = 0,
  val lastError: Int = 0,
  val errorHint: String = "",
  val totalBytes: Long = 0L,
  val diskBytesDone: Long = 0L,
  val totalFiles: Int = 0,
  val filesDone: Int = 0,
  val netBps: Long = 0L,
  val etaSeconds: Long = 0L,
  val sasCode: String? = null,
  val listeningIp: String? = null,
  val listeningPort: Int = 0,
  val pairingUri: String? = null,
  val isExporting: Boolean = false,
  val isPaused: Boolean = false,
)

fun stateName(code: Int): String = when (code) {
  0 -> "Idle"
  1 -> "Handshake"
  2 -> "Authenticating"
  3 -> "Syncing Manifest"
  4 -> "Transferring"
  5 -> "Paused"
  6 -> "Finalizing"
  7 -> "Completed"
  8 -> "Cancelled"
  9 -> "Failed"
  else -> "Unknown"
}
