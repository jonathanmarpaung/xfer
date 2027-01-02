package dev.xfer.android.jni
import androidx.annotation.Keep
@Keep
object XferNative {
  init { System.loadLibrary("xfer_jni") }
  external fun getVersion(): String
  external fun statusString(code: Int): String
  external fun statusHint(code: Int): String
  external fun uriEncode(host: ByteArray, port: Int, pk: ByteArray, psk: ByteArray, name: ByteArray): ByteArray?
  external fun uriDecode(uri: ByteArray): ByteArray?
  external fun discoveryCreate(udpPort: Int, deviceName: ByteArray): Long
  external fun discoveryStart(handle: Long): Int
  external fun discoveryStop(handle: Long): Int
  external fun discoveryProbeNow(handle: Long): Int
  external fun discoverySetAnnounce(handle: Long, enabled: Boolean, tcpPort: Int, deviceName: ByteArray): Int
  external fun discoverySnapshot(handle: Long): Array<ByteArray>?
  external fun discoveryDestroy(handle: Long)
  external fun sessionCreateSender(
    host: ByteArray, port: Int, deviceName: ByteArray,
    relPaths: Array<ByteArray>, sizes: LongArray, mtimes: LongArray, isDirs: BooleanArray,
    cfgInts: IntArray, rateBps: Long, peerPk: ByteArray?, qrPsk: ByteArray?,
    passphrase: ByteArray?, opener: SourceOpener, callback: SessionCallback?,
  ): Long
  external fun sessionCreateReceiver(bindIp: ByteArray?, port: Int, destDir: ByteArray, deviceName: ByteArray, cfgInts: IntArray, callback: SessionCallback?): Long
  external fun sessionStart(handle: Long): Int
  external fun sessionPause(handle: Long): Int
  external fun sessionResume(handle: Long): Int
  external fun sessionCancel(handle: Long, keepPartial: Boolean): Int
  external fun sessionConfirmAuth(handle: Long, accepted: Boolean): Int
  external fun sessionResolveConflict(handle: Long, fileId: Int, decision: Int): Int
  external fun sessionSetRateLimit(handle: Long, bps: Long): Int
  external fun sessionGetBoundPort(handle: Long): Int
  external fun sessionGetPairingInfo(handle: Long): ByteArray?
  external fun sessionGetPeerFingerprint(handle: Long): String?
  external fun sessionGetStats(handle: Long, outLongs: LongArray): Boolean
  external fun sessionGetSas(handle: Long): String?
  external fun sessionPopLogs(handle: Long): ByteArray?
  external fun sessionDestroy(handle: Long)
  external fun vaultRun(mode: Int, src: ByteArray, dst: ByteArray, passphrase: ByteArray, progress: VaultProgress?): Int
}
