package dev.xfer.android.service

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.Binder
import android.os.Build
import android.os.IBinder
import androidx.core.app.NotificationCompat
import androidx.core.app.ServiceCompat
import androidx.lifecycle.LifecycleService
import androidx.lifecycle.lifecycleScope
import dev.xfer.android.XferApp
import dev.xfer.android.jni.SessionCallback
import dev.xfer.android.jni.SourceOpener
import dev.xfer.android.jni.XferNative
import dev.xfer.android.model.SourceItem
import dev.xfer.android.model.TransferState
import dev.xfer.android.model.XferSettings
import dev.xfer.android.model.stateName
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.launch
import java.io.File

class XferTransferService : LifecycleService() {
  companion object {
    const val CHANNEL_ID = "xfer_transfer"
    const val NOTIF_ID = 1001
    const val ACTION_CANCEL = "dev.xfer.android.action.CANCEL"
    const val ACTION_PAUSE_RESUME = "dev.xfer.android.action.PAUSE_RESUME"
  }

  inner class LocalBinder : Binder() {
    fun getService(): XferTransferService = this@XferTransferService
  }

  private val binder = LocalBinder()
  private lateinit var locks: LockManager
  private val _state = MutableStateFlow(TransferState())
  val transferState: StateFlow<TransferState> = _state

  @Volatile private var sessionHandle: Long = 0L
  private var stagingDir: File? = null
  private var pollJob: Job? = null
  private val statsBuf = LongArray(16)
  private var lastNotifMs = 0L

  override fun onCreate() {
    super.onCreate()
    locks = LockManager(this)
    createChannel()
  }

  override fun onBind(intent: Intent): IBinder {
    super.onBind(intent)
    return binder
  }

  override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
    super.onStartCommand(intent, flags, startId)
    when (intent?.action) {
      ACTION_CANCEL -> cancelSession(true)
      ACTION_PAUSE_RESUME -> togglePause()
    }
    return START_NOT_STICKY
  }

  override fun onTimeout(startId: Int, fgsType: Int) {
    cancelSession(true)
    stopSelf()
  }

  override fun onDestroy() {
    val h = sessionHandle
    sessionHandle = 0L
    if (h != 0L) XferNative.sessionDestroy(h)
    locks.releaseAll()
    super.onDestroy()
  }

  private fun createChannel() {
    val nm = getSystemService(NotificationManager::class.java)
    val ch = NotificationChannel(CHANNEL_ID, "File Transfers", NotificationManager.IMPORTANCE_LOW)
    ch.description = "Progress notifications for active XFER transfers"
    nm.createNotificationChannel(ch)
  }

  private fun buildNotification(title: String, text: String, progress: Int): Notification {
    val cancelIntent = Intent(this, XferTransferService::class.java).apply { action = ACTION_CANCEL }
    val cancelPi = PendingIntent.getService(this, 1, cancelIntent, PendingIntent.FLAG_IMMUTABLE)
    val prIntent = Intent(this, XferTransferService::class.java).apply { action = ACTION_PAUSE_RESUME }
    val prPi = PendingIntent.getService(this, 2, prIntent, PendingIntent.FLAG_IMMUTABLE)
    return NotificationCompat.Builder(this, CHANNEL_ID)
      .setSmallIcon(android.R.drawable.stat_sys_download)
      .setContentTitle(title)
      .setContentText(text)
      .setOngoing(true)
      .setOnlyAlertOnce(true)
      .setProgress(100, progress.coerceIn(0, 100), progress < 0)
      .addAction(0, if (_state.value.isPaused) "Resume" else "Pause", prPi)
      .addAction(0, "Cancel", cancelPi)
      .build()
  }

  private fun enterForeground(title: String, text: String) {
    val notif = buildNotification(title, text, -1)
    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
      ServiceCompat.startForeground(this, NOTIF_ID, notif, ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC)
    } else {
      startForeground(NOTIF_ID, notif)
    }
  }

  fun startSend(
    host: String,
    port: Int,
    items: List<SourceItem>,
    settings: XferSettings,
    peerPk: ByteArray? = null,
    qrPsk: ByteArray? = null,
  ) {
    val app = application as XferApp
    val rels = items.map { it.relPath.toByteArray(Charsets.UTF_8) }.toTypedArray()
    val sizes = items.map { it.size }.toLongArray()
    val mtimes = items.map { it.mtimeNs }.toLongArray()
    val dirs = items.map { it.isDir }.toBooleanArray()
    val pairMode = if (peerPk != null && qrPsk != null) 2 else 1
    val cfg = intArrayOf(
      4 * 1024 * 1024,
      settings.poolMib,
      settings.maxChannels,
      settings.cryptoMode,
      pairMode,
      if (settings.enableLz4) 1 else 0,
      if (settings.enableResume) 1 else 0,
      1, // XFER_SRC_FLAG_SKIP_MTIME_CHECK
    )
    val opener = SourceOpener { idx ->
      if (idx in items.indices) app.storage.openDetachedFd(items[idx].uri) else -1
    }
    val cb = SessionCallback { type, st, status, _, _, sas ->
      handleNativeEvent(type, st, status, sas?.toString(Charsets.UTF_8)?.ifBlank { null })
    }
    val h = XferNative.sessionCreateSender(
      host.toByteArray(Charsets.UTF_8),
      port,
      settings.deviceName.toByteArray(Charsets.UTF_8),
      rels, sizes, mtimes, dirs, cfg, 0L, peerPk, qrPsk, opener, cb,
    )
    if (h == 0L) {
      _state.value = TransferState(stateCode = 9, lastError = -1, errorHint = "Failed to initialize sender session.")
      return
    }
    sessionHandle = h
    locks.acquireTransfer()
    enterForeground("XFER Sending", "Connecting to $host:$port...")
    _state.value = TransferState(isActive = true, isReceiving = false, stateCode = 1)
    XferNative.sessionStart(h)
    startPolling()
  }

  fun startReceive(settings: XferSettings) {
    val app = application as XferApp
    val stage = app.storage.createStagingDir()
    stagingDir = stage
    val cfg = intArrayOf(
      4 * 1024 * 1024,
      settings.poolMib,
      settings.maxChannels,
      settings.cryptoMode,
      settings.conflictPolicy,
      if (settings.enableLz4) 1 else 0,
      if (settings.enableResume) 1 else 0,
    )
    val cb = SessionCallback { type, st, status, _, _, sas ->
      handleNativeEvent(type, st, status, sas?.toString(Charsets.UTF_8)?.ifBlank { null })
    }
    val h = XferNative.sessionCreateReceiver(
      null,
      settings.tcpPort,
      stage.absolutePath.toByteArray(Charsets.UTF_8),
      settings.deviceName.toByteArray(Charsets.UTF_8),
      cfg, cb,
    )
    if (h == 0L) {
      _state.value = TransferState(stateCode = 9, lastError = -1, errorHint = "Failed to start receiver.")
      return
    }
    sessionHandle = h
    val boundPort = XferNative.sessionGetBoundPort(h).let { if (it > 0) it else settings.tcpPort }
    val ip = app.network.getBestLocalIpv4()
    val pairBytes = XferNative.sessionGetPairingInfo(h)
    val uri = if (ip != null && pairBytes != null && pairBytes.size == 48) {
      XferNative.uriEncode(
        ip.toByteArray(Charsets.UTF_8),
        boundPort,
        pairBytes.copyOfRange(0, 32),
        pairBytes.copyOfRange(32, 48),
        settings.deviceName.toByteArray(Charsets.UTF_8),
      )?.toString(Charsets.UTF_8)
    } else null
    locks.acquireMulticast()
    locks.acquireTransfer()
    enterForeground("XFER Receiving", if (ip != null) "Listening on $ip:$boundPort" else "Listening...")
    _state.value = TransferState(
      isActive = true, isReceiving = true, stateCode = 1,
      listeningIp = ip, listeningPort = boundPort, pairingUri = uri,
    )
    XferNative.sessionStart(h)
    startPolling()
  }

  private fun handleNativeEvent(type: Int, st: Int, status: Int, sas: String?) {
    val cur = _state.value
    if (type == 2 && sas != null) {
      _state.value = cur.copy(stateCode = st, sasCode = sas)
    } else if (type == 5) {
      lifecycleScope.launch(Dispatchers.IO) {
        val h = sessionHandle
        sessionHandle = 0L
        if (h != 0L) XferNative.sessionDestroy(h)
        pollJob?.cancel()
        if (st == 7 && cur.isReceiving) {
          _state.value = _state.value.copy(isExporting = true, sasCode = null)
          stagingDir?.let { (application as XferApp).storage.exportStagingToDownloads(it) }
        }
        stagingDir = null
        locks.releaseAll()
        _state.value = _state.value.copy(
          isActive = false,
          isExporting = false,
          stateCode = st,
          lastError = status,
          errorHint = if (status != 0) XferNative.statusHint(status) else "",
          sasCode = null,
        )
        ServiceCompat.stopForeground(this@XferTransferService, ServiceCompat.STOP_FOREGROUND_REMOVE)
        stopSelf()
      }
    } else {
      _state.value = cur.copy(stateCode = st, isPaused = (st == 5))
    }
  }

  private fun startPolling() {
    pollJob?.cancel()
    pollJob = lifecycleScope.launch(Dispatchers.Default) {
      val nm = getSystemService(NotificationManager::class.java)
      while (sessionHandle != 0L) {
        val h = sessionHandle
        if (h != 0L && XferNative.sessionGetStats(h, statsBuf)) {
          val st = statsBuf[0].toInt()
          val totB = statsBuf[2]
          val doneB = statsBuf[4]
          val cur = _state.value
          _state.value = cur.copy(
            stateCode = st,
            lastError = statsBuf[1].toInt(),
            totalBytes = totB,
            diskBytesDone = doneB,
            totalFiles = statsBuf[5].toInt(),
            filesDone = statsBuf[6].toInt(),
            netBps = statsBuf[8],
            etaSeconds = statsBuf[10],
          )
          val now = System.currentTimeMillis()
          if (now - lastNotifMs >= 1000L) {
            lastNotifMs = now
            val pct = if (totB > 0L) ((doneB * 100L) / totB).toInt() else -1
            nm.notify(NOTIF_ID, buildNotification("XFER ${stateName(st)}", "${statsBuf[6]}/${statsBuf[5]} files", pct))
          }
        }
        delay(500L)
      }
    }
  }

  fun confirmAuth(accepted: Boolean) {
    val h = sessionHandle
    if (h != 0L) XferNative.sessionConfirmAuth(h, accepted)
    _state.value = _state.value.copy(sasCode = null)
  }

  fun togglePause() {
    val h = sessionHandle
    if (h == 0L) return
    if (_state.value.isPaused) XferNative.sessionResume(h) else XferNative.sessionPause(h)
  }

  fun cancelSession(keepPartial: Boolean) {
    val h = sessionHandle
    if (h != 0L) XferNative.sessionCancel(h, keepPartial)
  }
}
