package dev.xfer.android.ui.components

import java.util.Locale

fun formatBytes(bytes: Long): String {
  val b = bytes.coerceAtLeast(0L).toDouble()
  return when {
    b >= 1073741824.0 -> String.format(Locale.US, "%.2f GiB", b / 1073741824.0)
    b >= 1048576.0 -> String.format(Locale.US, "%.2f MiB", b / 1048576.0)
    b >= 1024.0 -> String.format(Locale.US, "%.1f KiB", b / 1024.0)
    else -> "${bytes.coerceAtLeast(0L)} B"
  }
}

fun formatEta(sec: Long): String {
  if (sec <= 0L) return "--"
  val m = sec / 60L
  val s = sec % 60L
  return if (m > 0L) "${m}m ${s}s" else "${s}s"
}

fun hexToBytes(hex: String): ByteArray? {
  if (hex.length % 2 != 0) return null
  val out = ByteArray(hex.length / 2)
  for (i in out.indices) {
    val v = hex.substring(i * 2, i * 2 + 2).toIntOrNull(16) ?: return null
    out[i] = v.toByte()
  }
  return out
}
