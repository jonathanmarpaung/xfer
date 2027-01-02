package dev.xfer.android.service
import android.app.*
import android.content.Intent
import android.content.pm.ServiceInfo
import android.net.Uri
import android.os.Binder
import android.os.Build
import android.os.IBinder
import androidx.core.app.NotificationCompat
import androidx.core.app.ServiceCompat
import androidx.lifecycle.LifecycleService
import androidx.lifecycle.lifecycleScope
import dev.xfer.android.XferApp
import dev.xfer.android.jni.*
import dev.xfer.android.model.*
import kotlinx.coroutines.*
import kotlinx.coroutines.flow.*
import java.io.File
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicLong

class XferTransferService : LifecycleService() {
  companion object {
    const val CHANNEL_ID = "xfer_transfer"
    const val NOTIF_ID = 1001
    const val ACTION_CANCEL = "dev.xfer.android.action.CANCEL"
    const val ACTION_PAUSE_RESUME = "dev.xfer.android.action.PAUSE_RESUME"
    const val MIN_FREE_BYTES = 16L * 1024L * 1024L
  }
  inner class LocalBinder : Binder() { fun getService(): XferTransferService = this@XferTransferService }
  private val binder = LocalBinder()
  private lateinit var locks: LockManager
  private val _state = MutableStateFlow(TransferState())
  val transferState: StateFlow<TransferState> = _state
  private val _events = MutableSharedFlow<Map<String, Any?>>(extraBufferCapacity = 32)
  val events: SharedFlow<Map<String, Any?>> = _events
  private val sessionHandle = AtomicLong(0L)
  private val announceHandle = AtomicLong(0L)
  private val vaultRunning = AtomicBoolean(false)
  private var stagingDir: File? = null
  private var pollJob: Job? = null
  private val statsBuf = LongArray(16)
  private var lastNotifMs = 0L

  override fun onCreate() { super.onCreate(); locks = LockManager(this); createChannel() }
  override fun onBind(intent: Intent): IBinder { super.onBind(intent); return binder }
  override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
    super.onStartCommand(intent, flags, startId)
    when (intent?.action) { ACTION_CANCEL -> cancelSession(true); ACTION_PAUSE_RESUME -> togglePause() }
    return START_NOT_STICKY
  }
  override fun onTimeout(startId: Int, fgsType: Int) { cancelSession(true); stopSelf() }

  private fun stopAnnounce() {
    val ah = announceHandle.getAndSet(0L)
    if (ah != 0L) { runCatching { XferNative.discoverySetAnnounce(ah, false, 0, ByteArray(0)) }; XferNative.discoveryDestroy(ah) }
  }
  override fun onDestroy() {
    pollJob?.cancel(); stopAnnounce()
    val h = sessionHandle.getAndSet(0L)
    if (h != 0L) { XferNative.sessionCancel(h, true); XferNative.sessionDestroy(h) }
    locks.releaseAll(); super.onDestroy()
  }
  private fun createChannel() {
    val ch = NotificationChannel(CHANNEL_ID, "File Transfers", NotificationManager.IMPORTANCE_LOW)
    ch.description = "Progress notifications for active XFER transfers"
    getSystemService(NotificationManager::class.java).createNotificationChannel(ch)
  }
  private fun buildNotification(title: String, text: String, progress: Int): Notification {
    val cPi = PendingIntent.getService(this, 1, Intent(this, XferTransferService::class.java).apply { action = ACTION_CANCEL }, PendingIntent.FLAG_IMMUTABLE)
    val pPi = PendingIntent.getService(this, 2, Intent(this, XferTransferService::class.java).apply { action = ACTION_PAUSE_RESUME }, PendingIntent.FLAG_IMMUTABLE)
    return NotificationCompat.Builder(this, CHANNEL_ID)
      .setSmallIcon(android.R.drawable.stat_sys_download).setContentTitle(title).setContentText(text)
      .setOngoing(true).setOnlyAlertOnce(true).setProgress(100, progress.coerceIn(0, 100), progress < 0)
      .addAction(0, if (_state.value.isPaused) "Resume" else "Pause", pPi).addAction(0, "Cancel", cPi).build()
  }
  private fun enterForeground(title: String, text: String) {
    val n = buildNotification(title, text, -1)
    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) ServiceCompat.startForeground(this, NOTIF_ID, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC)
    else startForeground(NOTIF_ID, n)
  }

  fun startSend(host: String, port: Int, items: List<SourceItem>, settings: XferSettings,
                peerPk: ByteArray? = null, qrPsk: ByteArray? = null, passphrase: ByteArray? = null): String? {
    if (sessionHandle.get() != 0L) { passphrase?.fill(0); return "A transfer is already active." }
    val app = application as XferApp
    val cfg = intArrayOf(4 * 1024 * 1024, settings.poolMib, settings.maxChannels, settings.cryptoMode,
      if (peerPk != null && qrPsk != null) 2 else 1, if (settings.enableLz4) 1 else 0,
      if (settings.enableResume) 1 else 0, 1, settings.normalizedIntegrity(), if (settings.enableAsyncFinalize) 1 else 0)
    val opener = SourceOpener { idx -> if (idx in items.indices) app.storage.openDetachedFd(items[idx].uri) else -1 }
    val cb = SessionCallback { type, st, status, fid, pu, sas ->
      handleNativeEvent(type, st, status, fid, pu?.toString(Charsets.UTF_8)?.ifBlank { null }, sas?.toString(Charsets.UTF_8)?.ifBlank { null })
    }
    val h = XferNative.sessionCreateSender(host.toByteArray(Charsets.UTF_8), port, settings.deviceName.toByteArray(Charsets.UTF_8),
      items.map { it.relPath.toByteArray(Charsets.UTF_8) }.toTypedArray(), items.map { it.size }.toLongArray(),
      items.map { it.mtimeNs }.toLongArray(), items.map { it.isDir }.toBooleanArray(),
      cfg, 0L, peerPk, qrPsk, passphrase, opener, cb)
    passphrase?.fill(0)
    if (h == 0L) return "Failed to initialize sender session."
    if (!sessionHandle.compareAndSet(0L, h)) { XferNative.sessionDestroy(h); return "A transfer is already active." }
    locks.acquireTransfer(); enterForeground("XFER Sending", "Connecting to $host:$port...")
    _state.value = TransferState(isActive = true, isReceiving = false, stateCode = 1, isEncrypted = settings.cryptoMode != 0, isAtRest = settings.cryptoMode == 2)
    val rc = XferNative.sessionStart(h)
    if (rc != 0) {
      if (sessionHandle.compareAndSet(h, 0L)) XferNative.sessionDestroy(h)
      locks.releaseAll(); _state.value = TransferState()
      ServiceCompat.stopForeground(this, ServiceCompat.STOP_FOREGROUND_REMOVE)
      return XferNative.statusHint(rc)
    }
    startPolling(); return null
  }

  fun startReceive(settings: XferSettings): String? {
    if (sessionHandle.get() != 0L) return "A session is already active."
    val app = application as XferApp
    val avail = app.storage.getAvailableInternalBytes()
    if (avail in 1 until MIN_FREE_BYTES) return "Low internal storage (< 16 MiB free). Free up space before receiving."
    val stage = app.storage.createStagingDir(); stagingDir = stage
    val cfg = intArrayOf(4 * 1024 * 1024, settings.poolMib, settings.maxChannels, settings.cryptoMode,
      settings.conflictPolicy, if (settings.enableLz4) 1 else 0, if (settings.enableResume) 1 else 0,
      settings.normalizedIntegrity(), if (settings.enableAsyncFinalize) 1 else 0)
    val cb = SessionCallback { type, st, status, fid, pu, sas ->
      handleNativeEvent(type, st, status, fid, pu?.toString(Charsets.UTF_8)?.ifBlank { null }, sas?.toString(Charsets.UTF_8)?.ifBlank { null })
    }
    val h = XferNative.sessionCreateReceiver(null, settings.tcpPort, stage.absolutePath.toByteArray(Charsets.UTF_8), settings.deviceName.toByteArray(Charsets.UTF_8), cfg, cb)
    if (h == 0L) { stage.deleteRecursively(); stagingDir = null; return "Failed to start receiver." }
    if (!sessionHandle.compareAndSet(0L, h)) { XferNative.sessionDestroy(h); stage.deleteRecursively(); stagingDir = null; return "A session is already active." }
    val rc = XferNative.sessionStart(h)
    if (rc != 0) { if (sessionHandle.compareAndSet(h, 0L)) XferNative.sessionDestroy(h); stage.deleteRecursively(); stagingDir = null; return XferNative.statusHint(rc) }
    val bp = XferNative.sessionGetBoundPort(h).let { if (it > 0) it else settings.tcpPort }
    val ip = app.network.getBestLocalIpv4(); val nb = settings.deviceName.toByteArray(Charsets.UTF_8)
    val pb = XferNative.sessionGetPairingInfo(h)
    val uri = if (ip != null && pb != null && pb.size == 48) {
      val r = XferNative.uriEncode(ip.toByteArray(Charsets.UTF_8), bp, pb.copyOfRange(0, 32), pb.copyOfRange(32, 48), nb)?.toString(Charsets.UTF_8)
      pb.fill(0); r
    } else null
    locks.acquireMulticast(); locks.acquireTransfer()
    val dh = XferNative.discoveryCreate(47910, nb)
    if (dh != 0L) {
      if (XferNative.discoveryStart(dh) == 0 && announceHandle.compareAndSet(0L, dh)) XferNative.discoverySetAnnounce(dh, true, bp, nb)
      else XferNative.discoveryDestroy(dh)
    }
    enterForeground("XFER Receiving", if (ip != null) "Listening on $ip:$bp" else "Listening...")
    _state.value = TransferState(isActive = true, isReceiving = true, stateCode = 1, listeningIp = ip, listeningPort = bp, pairingUri = uri, isEncrypted = settings.cryptoMode != 0, isAtRest = settings.cryptoMode == 2)
    startPolling(); return null
  }

  private fun handleNativeEvent(type: Int, st: Int, status: Int, fileId: Int, relPath: String?, sas: String?) {
    val cur = _state.value
    when (type) {
      2 -> {
        val h = sessionHandle.get(); val fp = if (h != 0L) XferNative.sessionGetPeerFingerprint(h) else null
        lifecycleScope.launch(Dispatchers.IO) {
          if (fp != null && (application as XferApp).settings.isTrusted(fp)) {
            confirmAuth(true); _events.tryEmit(mapOf("event" to "toast", "message" to "Trusted device verified automatically.", "error" to false))
          } else if (sas != null) {
            _state.value = _state.value.copy(stateCode = st)
            _events.tryEmit(mapOf("event" to "sas_ready", "sasCode" to sas, "fingerprint" to fp))
          }
        }
      }
      3 -> _events.tryEmit(mapOf("event" to "conflict_prompt", "fileId" to fileId, "relPath" to (relPath ?: "File")))
      5 -> lifecycleScope.launch(Dispatchers.IO) {
        stopAnnounce()
        val h = sessionHandle.getAndSet(0L); if (h != 0L) XferNative.sessionDestroy(h)
        pollJob?.cancel()
        if (st == 7 && cur.isReceiving) {
          _state.value = _state.value.copy(isExporting = true)
          stagingDir?.let { (application as XferApp).storage.exportStagingToDownloads(it) }
        }
        stagingDir = null; locks.releaseAll()
        _state.value = _state.value.copy(isActive = false, isExporting = false, stateCode = st, lastError = status,
          errorHint = if (status != 0) XferNative.statusHint(status) else "", pairingUri = null, listeningIp = null, isPaused = false)
        ServiceCompat.stopForeground(this@XferTransferService, ServiceCompat.STOP_FOREGROUND_REMOVE); stopSelf()
      }
      else -> _state.value = cur.copy(stateCode = st, isPaused = (st == 5))
    }
  }

  private fun startPolling() {
    pollJob?.cancel()
    pollJob = lifecycleScope.launch(Dispatchers.Default) {
      val nm = getSystemService(NotificationManager::class.java)
      while (sessionHandle.get() != 0L) {
        val h = sessionHandle.get()
        if (h != 0L && XferNative.sessionGetStats(h, statsBuf)) {
          val st = statsBuf[0].toInt(); val totB = statsBuf[2]; val doneB = statsBuf[4]; val flags = statsBuf[15].toInt()
          _state.value = _state.value.copy(stateCode = st, lastError = statsBuf[1].toInt(), totalBytes = totB, diskBytesDone = doneB,
            totalFiles = statsBuf[5].toInt(), filesDone = statsBuf[6].toInt(), filesSkipped = statsBuf[7].toInt(),
            netBps = statsBuf[8], etaSeconds = statsBuf[10], activeChannels = statsBuf[14].toInt(),
            isEncrypted = (flags and 2) != 0, isPaused = (st == 5))
          val now = System.currentTimeMillis()
          if (now - lastNotifMs >= 1000L) {
            lastNotifMs = now
            nm.notify(NOTIF_ID, buildNotification("XFER ${stateName(st)}", "${statsBuf[6]}/${statsBuf[5]} files", if (totB > 0L) ((doneB * 100L) / totB).toInt() else -1))
          }
        }
        delay(500L)
      }
    }
  }

  fun runVault(uri: Uri, isEncrypt: Boolean, passphrase: ByteArray): String? {
    if (!vaultRunning.compareAndSet(false, true)) { passphrase.fill(0); return "A vault operation is already running." }
    _events.tryEmit(mapOf("event" to "vault_state", "running" to true, "filesDone" to 0, "message" to "Deriving key (Argon2id)...", "error" to false))
    lifecycleScope.launch(Dispatchers.IO) {
      val app = application as XferApp
      try {
        val item = app.storage.querySingleUri(uri); val tmpIn = app.storage.copyUriToTemp(uri, item?.relPath ?: "file")
        val stage = app.storage.createStagingDir(); val base = item?.relPath ?: "file"
        val outName = if (isEncrypt) "$base.xferenc" else base.removeSuffix(".xferenc").ifBlank { "$base.dec" }
        val prog = VaultProgress { fd, _, _, _ -> _events.tryEmit(mapOf("event" to "vault_state", "running" to true, "filesDone" to fd, "message" to "Processed $fd file(s)...", "error" to false)) }
        val rc = if (tmpIn != null) XferNative.vaultRun(if (isEncrypt) 1 else 2, tmpIn.absolutePath.toByteArray(Charsets.UTF_8), File(stage, outName).absolutePath.toByteArray(Charsets.UTF_8), passphrase, prog) else -1
        tmpIn?.delete()
        if (rc == 0) { app.storage.exportStagingToDownloads(stage); _events.tryEmit(mapOf("event" to "vault_state", "running" to false, "filesDone" to 1, "message" to "Saved to Downloads/XFER/$outName", "error" to false)) }
        else { stage.deleteRecursively(); _events.tryEmit(mapOf("event" to "vault_state", "running" to false, "filesDone" to 0, "message" to "Failed: ${XferNative.statusHint(rc)}", "error" to true)) }
      } finally { passphrase.fill(0); vaultRunning.set(false) }
    }
    return null
  }
  fun confirmAuth(a: Boolean) { val h = sessionHandle.get(); if (h != 0L) XferNative.sessionConfirmAuth(h, a) }
  fun resolveConflict(f: Int, d: Int) { val h = sessionHandle.get(); if (h != 0L) XferNative.sessionResolveConflict(h, f, d) }
  fun togglePause() { val h = sessionHandle.get(); if (h != 0L) { if (_state.value.isPaused) XferNative.sessionResume(h) else XferNative.sessionPause(h) } }
  fun cancelSession(kp: Boolean) { val h = sessionHandle.get(); if (h != 0L) XferNative.sessionCancel(h, kp) }
}
