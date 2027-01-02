package dev.xfer.android.jni

import androidx.annotation.Keep

@Keep
fun interface SessionCallback {
  fun onEvent(
    type: Int,
    state: Int,
    status: Int,
    fileId: Int,
    pathUtf8: ByteArray?,
    sasUtf8: ByteArray?,
  )
}

@Keep
fun interface SourceOpener {
  fun openFd(entryIndex: Int): Int
}

@Keep
fun interface VaultProgress {
  fun onProgress(filesDone: Int, filesTotal: Int, bytesDone: Long, bytesTotal: Long)
}
