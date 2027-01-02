package dev.xfer.android
import android.Manifest
import android.app.Activity
import android.content.*
import android.content.pm.PackageManager
import android.net.Uri
import android.os.*
import android.view.WindowManager
import androidx.core.app.ActivityCompat
import androidx.core.content.ContextCompat
import androidx.core.content.IntentCompat
import dev.xfer.android.jni.XferNative
import dev.xfer.android.model.SourceItem
import dev.xfer.android.model.TransferState
import dev.xfer.android.qr.QrCodeUtil
import dev.xfer.android.qr.QrScannerActivity
import dev.xfer.android.service.LockManager
import dev.xfer.android.service.XferTransferService
import io.flutter.embedding.android.FlutterActivity
import io.flutter.embedding.engine.FlutterEngine
import io.flutter.plugin.common.EventChannel
import io.flutter.plugin.common.MethodCall
import io.flutter.plugin.common.MethodChannel
import kotlinx.coroutines.*
import java.util.concurrent.locks.ReentrantReadWriteLock
import kotlin.concurrent.read
import kotlin.concurrent.write

class MainActivity : FlutterActivity() {
  companion object {
    private const val CONTROL_CHANNEL = "dev.xfer.android/control"
    private const val EVENTS_CHANNEL = "dev.xfer.android/events"
    private const val REQ_PICK_FILES = 2001; private const val REQ_PICK_FOLDER = 2002
    private const val REQ_PICK_VAULT = 2003; private const val REQ_SCAN_QR = 2004
    private const val REQ_PERM_CAMERA = 3001; private const val REQ_PERM_NOTIF = 3002; private const val REQ_PERM_STORAGE = 3003
  }
  private val mainHandler = Handler(Looper.getMainLooper())
  private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
  private var eventSink: EventChannel.EventSink? = null
  private var service: XferTransferService? = null
  private var stateCollectJob: Job? = null; private var eventCollectJob: Job? = null; private var discoveryJob: Job? = null
  private val discoveryLock = ReentrantReadWriteLock(); private var discoveryHandle = 0L; private var discoveryLocks: LockManager? = null
  private val queue = mutableListOf<SourceItem>(); private val pendingSharedUris = mutableListOf<Uri>()
  private var pendingResult: MethodChannel.Result? = null; private var pendingVaultEncrypt = true; private var pendingVaultPass: ByteArray? = null
  private val app: XferApp get() = application as XferApp

  private val conn = object : ServiceConnection {
    override fun onServiceConnected(name: ComponentName?, binder: IBinder?) {
      val svc = (binder as? XferTransferService.LocalBinder)?.getService() ?: return
      service = svc
      stateCollectJob?.cancel(); stateCollectJob = scope.launch { svc.transferState.collect { emitEvent(it.toMap()) } }
      eventCollectJob?.cancel(); eventCollectJob = scope.launch { svc.events.collect { emitEvent(it) } }
    }
    override fun onServiceDisconnected(name: ComponentName?) { stateCollectJob?.cancel(); eventCollectJob?.cancel(); service = null }
  }

  override fun configureFlutterEngine(flutterEngine: FlutterEngine) {
    super.configureFlutterEngine(flutterEngine)
    handleShareIntent(intent)
    MethodChannel(flutterEngine.dartExecutor.binaryMessenger, CONTROL_CHANNEL).setMethodCallHandler { call, result -> onMethodCall(call, result) }
    EventChannel(flutterEngine.dartExecutor.binaryMessenger, EVENTS_CHANNEL).setStreamHandler(object : EventChannel.StreamHandler {
      override fun onListen(a: Any?, e: EventChannel.EventSink?) { eventSink = e; service?.transferState?.value?.let { emitEvent(it.toMap()) } }
      override fun onCancel(a: Any?) { eventSink = null }
    })
  }
  override fun onStart() { super.onStart(); bindService(Intent(this, XferTransferService::class.java), conn, Context.BIND_AUTO_CREATE) }
  override fun onStop() { stopDiscovery(); stateCollectJob?.cancel(); eventCollectJob?.cancel(); runCatching { unbindService(conn) }; service = null; super.onStop() }
  override fun onDestroy() { pendingVaultPass?.fill(0); pendingVaultPass = null; stopDiscovery(); scope.cancel(); super.onDestroy() }
  override fun onNewIntent(intent: Intent) { super.onNewIntent(intent); handleShareIntent(intent); flushPendingShared() }
  private fun emitEvent(map: Map<String, Any?>) { mainHandler.post { eventSink?.success(map) } }

  private fun handleShareIntent(intent: Intent?) {
    if (intent == null) return
    val uris = when (intent.action) {
      Intent.ACTION_SEND -> listOfNotNull(IntentCompat.getParcelableExtra(intent, Intent.EXTRA_STREAM, Uri::class.java))
      Intent.ACTION_SEND_MULTIPLE -> IntentCompat.getParcelableArrayListExtra(intent, Intent.EXTRA_STREAM, Uri::class.java) ?: emptyList()
      else -> emptyList()
    }.filter { it.scheme == "content" }
    if (uris.isNotEmpty()) pendingSharedUris.addAll(uris)
  }
  private fun flushPendingShared() {
    if (pendingSharedUris.isEmpty()) return
    val uris = pendingSharedUris.toList(); pendingSharedUris.clear()
    scope.launch(Dispatchers.IO) {
      val items = uris.mapNotNull { app.storage.querySingleUri(it) }
      withContext(Dispatchers.Main) { if (items.isNotEmpty()) { queue.addAll(items); emitEvent(mapOf("event" to "shared_items", "items" to queue.map { it.toMap() })) } }
    }
  }
  private fun requestTransferPermissions() {
    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU && ContextCompat.checkSelfPermission(this, Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED)
      ActivityCompat.requestPermissions(this, arrayOf(Manifest.permission.POST_NOTIFICATIONS), REQ_PERM_NOTIF)
    if (Build.VERSION.SDK_INT <= Build.VERSION_CODES.P && ContextCompat.checkSelfPermission(this, Manifest.permission.WRITE_EXTERNAL_STORAGE) != PackageManager.PERMISSION_GRANTED)
      ActivityCompat.requestPermissions(this, arrayOf(Manifest.permission.WRITE_EXTERNAL_STORAGE), REQ_PERM_STORAGE)
  }
  private fun hexToBytes(hex: String): ByteArray? {
    if (hex.length % 2 != 0) return null
    val out = ByteArray(hex.length / 2)
    for (i in out.indices) out[i] = (hex.substring(i * 2, i * 2 + 2).toIntOrNull(16) ?: return null).toByte()
    return out
  }
  private fun parseHostPort(raw: String, defPort: Int): Pair<String, Int>? {
    val t = raw.trim(); if (t.isEmpty()) return null
    if (t.startsWith("[")) {
      val rb = t.indexOf(']'); if (rb <= 1) return null
      val host = t.substring(1, rb); if (rb + 1 == t.length) return host to defPort
      if (t[rb + 1] != ':') return null
      val p = t.substring(rb + 2).toIntOrNull() ?: return null
      return if (p in 1..65535) host to p else null
    }
    val f = t.indexOf(':'); val l = t.lastIndexOf(':')
    if (f > 0 && f == l) {
      val p = t.substring(f + 1).toIntOrNull() ?: return null
      return if (p in 1..65535) t.substring(0, f) to p else null
    }
    return t to defPort
  }
  private fun startDiscovery() {
    if (discoveryJob != null || service?.transferState?.value?.isReceiving == true) return
    (discoveryLocks ?: LockManager(this).also { discoveryLocks = it }).acquireMulticast()
    discoveryJob = scope.launch(Dispatchers.IO) {
      val h = XferNative.discoveryCreate(47910, app.settings.getCurrent().deviceName.toByteArray(Charsets.UTF_8))
      if (h == 0L) return@launch
      val installed = discoveryLock.write { if (discoveryHandle == 0L) { discoveryHandle = h; true } else false }
      if (!installed) { XferNative.discoveryDestroy(h); return@launch }
      if (XferNative.discoveryStart(h) != 0) {
        val dh = discoveryLock.write { if (discoveryHandle == h) { discoveryHandle = 0L; h } else 0L }
        if (dh != 0L) XferNative.discoveryDestroy(dh)
        return@launch
      }
      try {
        while (isActive) {
          val snap = discoveryLock.read { if (discoveryHandle == h) XferNative.discoverySnapshot(h) else null }
          if (snap == null && discoveryLock.read { discoveryHandle != h }) break
          val list = (snap ?: emptyArray()).mapNotNull { raw ->
            val p = raw.toString(Charsets.UTF_8).split('\t', limit = 6)
            if (p.size < 6) null else mapOf("instanceId" to (p[0].toLongOrNull() ?: 0L), "ip" to p[1], "port" to (p[2].toIntOrNull() ?: 47911), "osKind" to (p[3].toIntOrNull() ?: 0), "flags" to (p[4].toIntOrNull() ?: 0), "name" to p[5])
          }
          emitEvent(mapOf("event" to "peers", "items" to list)); delay(1200L)
        }
      } finally {
        val dh = discoveryLock.write { if (discoveryHandle == h) { discoveryHandle = 0L; h } else 0L }
        if (dh != 0L) XferNative.discoveryDestroy(dh)
      }
    }
  }
  private fun stopDiscovery() {
    discoveryJob?.cancel(); discoveryJob = null; discoveryLocks?.releaseMulticast()
    val dh = discoveryLock.write { val cur = discoveryHandle; discoveryHandle = 0L; cur }
    if (dh != 0L) CoroutineScope(Dispatchers.IO).launch { XferNative.discoveryDestroy(dh) }
  }

  private fun onMethodCall(call: MethodCall, result: MethodChannel.Result) {
    when (call.method) {
      "getInitialState" -> scope.launch {
        val s = app.settings.getCurrent()
        val avail = withContext(Dispatchers.IO) { app.storage.getAvailableInternalBytes() }
        val ver = runCatching { XferNative.getVersion() }.getOrDefault("2.0.0")
        val shared = if (pendingSharedUris.isNotEmpty()) {
          val u = pendingSharedUris.toList(); pendingSharedUris.clear()
          val it = withContext(Dispatchers.IO) { u.mapNotNull { app.storage.querySingleUri(it) } }
          queue.addAll(it); it.map { x -> x.toMap() }
        } else emptyList()
        result.success(mapOf("version" to ver, "settings" to s.toMap(), "isOnLocalNetwork" to app.network.isOnLocalNetwork(),
          "transfer" to (service?.transferState?.value ?: TransferState()).toMap(), "queue" to queue.map { it.toMap() },
          "availableBytes" to avail, "hadShared" to shared.isNotEmpty()))
      }
      "updateSettings" -> scope.launch { result.success(app.settings.updateFromMap(call.arguments as? Map<*, *> ?: emptyMap<Any, Any>()).toMap()) }
      "checkNetwork" -> result.success(app.network.isOnLocalNetwork())
      "pickFiles" -> {
        if (pendingResult != null) { result.error("BUSY", "Picker already open", null); return }
        pendingResult = result
        startActivityForResult(Intent(Intent.ACTION_OPEN_DOCUMENT).apply { addCategory(Intent.CATEGORY_OPENABLE); type = "*/*"; putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true) }, REQ_PICK_FILES)
      }
      "pickFolder" -> {
        if (pendingResult != null) { result.error("BUSY", "Picker already open", null); return }
        pendingResult = result; startActivityForResult(Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), REQ_PICK_FOLDER)
      }
      "removeQueueItem" -> { val i = call.argument<Int>("index") ?: -1; if (i in queue.indices) { queue.removeAt(i); result.success(true) } else result.success(false) }
      "clearQueue" -> { queue.clear(); result.success(true) }
      "setDiscoveryActive" -> { if (call.argument<Boolean>("active") == true) startDiscovery() else stopDiscovery(); result.success(true) }
      "probeDiscovery" -> { scope.launch(Dispatchers.IO) { discoveryLock.read { if (discoveryHandle != 0L) XferNative.discoveryProbeNow(discoveryHandle) } }; result.success(true) }
      "scanQr" -> {
        if (pendingResult != null) { result.error("BUSY", "Scanner already open", null); return }
        pendingResult = result
        if (ContextCompat.checkSelfPermission(this, Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED)
          startActivityForResult(Intent(this, QrScannerActivity::class.java), REQ_SCAN_QR)
        else ActivityCompat.requestPermissions(this, arrayOf(Manifest.permission.CAMERA), REQ_PERM_CAMERA)
      }
      "generateQrPng" -> scope.launch(Dispatchers.Default) {
        val uri = call.argument<String>("uri") ?: ""; val sz = call.argument<Int>("sizePx") ?: 512
        val png = if (uri.isNotEmpty()) QrCodeUtil.encodeToPng(uri, sz) else null
        withContext(Dispatchers.Main) { result.success(png) }
      }
      "startSend" -> scope.launch {
        val target = (call.argument<String>("target") ?: "").trim()
        val pb = call.argument<String>("passphrase")?.takeIf { it.isNotEmpty() }?.toByteArray(Charsets.UTF_8)
        val svc = service
        if (svc == null) { pb?.fill(0); result.success("Transfer service is not ready."); return@launch }
        if (queue.isEmpty()) { pb?.fill(0); result.success("Add at least one file or folder first."); return@launch }
        requestTransferPermissions()
        val s = app.settings.getCurrent()
        val err = if (target.startsWith("xfer://v1?")) {
          val raw = XferNative.uriDecode(target.toByteArray(Charsets.UTF_8))
          val dec = raw?.toString(Charsets.UTF_8)?.split('\t')
          raw?.fill(0)
          val pk = dec?.getOrNull(2)?.let { hexToBytes(it) }
          val psk = dec?.getOrNull(3)?.let { hexToBytes(it) }
          try {
            if (dec != null && dec.size >= 4 && pk != null && psk != null) {
              svc.startSend(dec[0], dec[1].toIntOrNull() ?: 47911, queue.toList(), s, pk, psk, pb)
            } else {
              pb?.fill(0); "Invalid pairing URI."
            }
          } finally {
            psk?.fill(0)
          }
        } else {
          val parsed = parseHostPort(target, s.tcpPort)
          if (parsed == null) { pb?.fill(0); "Invalid host or port (use IP:47911)." }
          else svc.startSend(parsed.first, parsed.second, queue.toList(), s, passphrase = pb)
        }
        result.success(err)
      }
      "startReceive" -> scope.launch {
        val svc = service ?: run { result.success("Transfer service is not ready."); return@launch }
        requestTransferPermissions()
        stopDiscovery()
        result.success(svc.startReceive(app.settings.getCurrent()))
      }
      "confirmAuth" -> scope.launch {
        val acc = call.argument<Boolean>("accepted") == true; val rem = call.argument<Boolean>("remember") == true; val fp = call.argument<String>("fingerprint")
        if (acc && rem && fp != null) app.settings.addTrusted(fp)
        service?.confirmAuth(acc); result.success(true)
      }
      "resolveConflict" -> { service?.resolveConflict(call.argument<Int>("fileId") ?: 0, call.argument<Int>("decision") ?: 2); result.success(true) }
      "togglePause" -> { service?.togglePause(); result.success(true) }
      "cancelSession" -> { service?.cancelSession(call.argument<Boolean>("keepPartial") == true); result.success(true) }
      "runVault" -> {
        if (pendingResult != null) { result.error("BUSY", "Picker already open", null); return }
        val pass = call.argument<String>("passphrase") ?: ""; if (pass.isEmpty()) { result.success("Enter a passphrase."); return }
        requestTransferPermissions(); pendingVaultEncrypt = call.argument<Boolean>("isEncrypt") == true
        pendingVaultPass?.fill(0); pendingVaultPass = pass.toByteArray(Charsets.UTF_8); pendingResult = result
        startActivityForResult(Intent(Intent.ACTION_OPEN_DOCUMENT).apply { addCategory(Intent.CATEGORY_OPENABLE); type = "*/*" }, REQ_PICK_VAULT)
      }
      "setFlagSecure" -> {
        if (call.argument<Boolean>("enabled") == true) window.addFlags(WindowManager.LayoutParams.FLAG_SECURE)
        else window.clearFlags(WindowManager.LayoutParams.FLAG_SECURE)
        result.success(true)
      }
      else -> result.notImplemented()
    }
  }
  override fun onRequestPermissionsResult(rc: Int, perms: Array<out String>, gr: IntArray) {
    super.onRequestPermissionsResult(rc, perms, gr)
    if (rc == REQ_PERM_CAMERA) {
      if (gr.isNotEmpty() && gr[0] == PackageManager.PERMISSION_GRANTED) startActivityForResult(Intent(this, QrScannerActivity::class.java), REQ_SCAN_QR)
      else { val r = pendingResult; pendingResult = null; r?.error("CAMERA_DENIED", "Camera permission denied. Paste the pairing URI manually.", null) }
    }
  }
  @Deprecated("Uses FlutterActivity result dispatch")
  override fun onActivityResult(rc: Int, resCode: Int, data: Intent?) {
    super.onActivityResult(rc, resCode, data)
    val res = pendingResult ?: return; pendingResult = null
    when (rc) {
      REQ_PICK_FILES -> {
        if (resCode != Activity.RESULT_OK || data == null) { res.success(queue.map { it.toMap() }); return }
        val uris = mutableListOf<Uri>()
        data.clipData?.let { cd -> for (i in 0 until cd.itemCount) cd.getItemAt(i).uri?.let { uris.add(it) } }
        if (uris.isEmpty()) data.data?.let { uris.add(it) }
        scope.launch(Dispatchers.IO) {
          val items = uris.filter { it.scheme == "content" }.mapNotNull { app.storage.querySingleUri(it) }
          withContext(Dispatchers.Main) { queue.addAll(items); res.success(queue.map { it.toMap() }) }
        }
      }
      REQ_PICK_FOLDER -> {
        val uri = if (resCode == Activity.RESULT_OK) data?.data else null
        if (uri == null || uri.scheme != "content") { res.success(queue.map { it.toMap() }); return }
        scope.launch(Dispatchers.IO) {
          val items = app.storage.scanTreeUri(uri)
          withContext(Dispatchers.Main) { queue.addAll(items); res.success(queue.map { it.toMap() }) }
        }
      }
      REQ_SCAN_QR -> res.success(if (resCode == Activity.RESULT_OK) data?.getStringExtra(QrScannerActivity.EXTRA_URI) else null)
      REQ_PICK_VAULT -> {
        val pass = pendingVaultPass; pendingVaultPass = null
        val uri = if (resCode == Activity.RESULT_OK) data?.data else null
        if (uri == null || uri.scheme != "content" || pass == null) { pass?.fill(0); res.success(null); return }
        val svc = service; if (svc == null) { pass.fill(0); res.success("Transfer service is not ready."); return }
        res.success(svc.runVault(uri, pendingVaultEncrypt, pass))
      }
    }
  }
}
