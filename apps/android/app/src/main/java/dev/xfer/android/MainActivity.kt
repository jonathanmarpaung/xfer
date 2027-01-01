package dev.xfer.android

import android.Manifest
import android.content.ClipData
import android.content.ClipboardManager
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.content.ServiceConnection
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.IBinder
import android.view.WindowManager
import androidx.activity.ComponentActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Download
import androidx.compose.material.icons.filled.Lock
import androidx.compose.material.icons.filled.QrCodeScanner
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material.icons.filled.Upload
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.unit.dp
import androidx.core.content.ContextCompat
import androidx.core.content.IntentCompat
import dev.xfer.android.jni.XferNative
import dev.xfer.android.model.PeerInfo
import dev.xfer.android.model.SourceItem
import dev.xfer.android.model.TransferState
import dev.xfer.android.model.XferSettings
import dev.xfer.android.model.XferTab
import dev.xfer.android.service.XferTransferService
import dev.xfer.android.ui.components.QrScannerSheet
import dev.xfer.android.ui.components.SasDialog
import dev.xfer.android.ui.components.TransferDialog
import dev.xfer.android.ui.components.formatBytes
import dev.xfer.android.ui.components.generateQrBitmap
import dev.xfer.android.ui.components.hexToBytes
import dev.xfer.android.ui.theme.XferTheme
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File

class MainActivity : ComponentActivity() {
  private val serviceFlow = MutableStateFlow<XferTransferService?>(null)
  private val sharedUrisFlow = MutableStateFlow<List<Uri>>(emptyList())

  private val conn = object : ServiceConnection {
    override fun onServiceConnected(name: ComponentName?, binder: IBinder?) {
      serviceFlow.value = (binder as? XferTransferService.LocalBinder)?.getService()
    }
    override fun onServiceDisconnected(name: ComponentName?) {
      serviceFlow.value = null
    }
  }

  override fun onCreate(savedInstanceState: Bundle?) {
    super.onCreate(savedInstanceState)
    enableEdgeToEdge()
    handleShareIntent(intent)
    setContent {
      val app = application as XferApp
      val settings by app.settings.settingsFlow.collectAsState(initial = XferSettings())
      val svc by serviceFlow.collectAsState()
      val transferState by (svc?.transferState ?: remember { MutableStateFlow(TransferState()) }).collectAsState()
      val sharedUris by sharedUrisFlow.collectAsState()
      var activeTab by remember { mutableStateOf(XferTab.SEND) }

      LaunchedEffect(activeTab, transferState.sasCode) {
        if (activeTab == XferTab.VAULT || transferState.sasCode != null) {
          window.addFlags(WindowManager.LayoutParams.FLAG_SECURE)
        } else {
          window.clearFlags(WindowManager.LayoutParams.FLAG_SECURE)
        }
      }

      XferTheme(settings.theme) {
        XferRoot(
          app = app,
          settings = settings,
          service = svc,
          transferState = transferState,
          activeTab = activeTab,
          onTabChange = { activeTab = it },
          sharedUris = sharedUris,
          onSharedConsumed = { sharedUrisFlow.value = emptyList() },
        )
      }
    }
  }

  override fun onNewIntent(intent: Intent) {
    super.onNewIntent(intent)
    handleShareIntent(intent)
  }

  override fun onStart() {
    super.onStart()
    bindService(Intent(this, XferTransferService::class.java), conn, Context.BIND_AUTO_CREATE)
  }

  override fun onStop() {
    super.onStop()
    runCatching { unbindService(conn) }
    serviceFlow.value = null
  }

  private fun handleShareIntent(intent: Intent?) {
    if (intent == null) return
    val uris = when (intent.action) {
      Intent.ACTION_SEND -> listOfNotNull(IntentCompat.getParcelableExtra(intent, Intent.EXTRA_STREAM, Uri::class.java))
      Intent.ACTION_SEND_MULTIPLE -> IntentCompat.getParcelableArrayListExtra(intent, Intent.EXTRA_STREAM, Uri::class.java) ?: emptyList()
      else -> emptyList()
    }.filter { it.scheme == "content" }
    if (uris.isNotEmpty()) {
      sharedUrisFlow.value = uris
    }
  }
}

@Composable
private fun XferRoot(
  app: XferApp,
  settings: XferSettings,
  service: XferTransferService?,
  transferState: TransferState,
  activeTab: XferTab,
  onTabChange: (XferTab) -> Unit,
  sharedUris: List<Uri>,
  onSharedConsumed: () -> Unit,
) {
  val ctx = LocalContext.current
  val scope = rememberCoroutineScope()
  val queue = remember { mutableStateListOf<SourceItem>() }
  var target by remember { mutableStateOf("") }
  var peers by remember { mutableStateOf<List<PeerInfo>>(emptyList()) }
  var showScanner by remember { mutableStateOf(false) }
  var speedSamples by remember { mutableStateOf<List<Long>>(emptyList()) }
  var statusBanner by remember { mutableStateOf("") }

  LaunchedEffect(sharedUris) {
    if (sharedUris.isNotEmpty()) {
      withContext(Dispatchers.IO) {
        sharedUris.mapNotNull { app.storage.querySingleUri(it) }
      }.let { queue.addAll(it) }
      onSharedConsumed()
      onTabChange(XferTab.SEND)
    }
  }

  LaunchedEffect(transferState.isActive, transferState.netBps) {
    if (transferState.isActive && transferState.stateCode == 4) {
      speedSamples = (speedSamples + transferState.netBps).takeLast(60)
    } else if (!transferState.isActive) {
      speedSamples = emptyList()
    }
  }

  // UDP discovery polling while on SEND tab
  LaunchedEffect(activeTab, settings.deviceName) {
    if (activeTab != XferTab.SEND) return@LaunchedEffect
    val dh = withContext(Dispatchers.IO) {
      XferNative.discoveryCreate(47910, settings.deviceName.toByteArray(Charsets.UTF_8)).also {
        if (it != 0L) XferNative.discoveryStart(it)
      }
    }
    if (dh == 0L) return@LaunchedEffect
    try {
      while (true) {
        val snap = withContext(Dispatchers.IO) { XferNative.discoverySnapshot(dh) } ?: emptyArray()
        peers = snap.mapNotNull { raw ->
          val parts = raw.toString(Charsets.UTF_8).split('\t', limit = 6)
          if (parts.size < 6) null else PeerInfo(
            parts[0].toLongOrNull() ?: 0L, parts[1], parts[2].toIntOrNull() ?: 47911,
            parts[3].toIntOrNull() ?: 0, parts[4].toIntOrNull() ?: 0, parts[5],
          )
        }
        delay(1000L)
      }
    } finally {
      withContext(Dispatchers.IO) { XferNative.discoveryDestroy(dh) }
    }
  }

  val notifPerm = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) {}
  val camPerm = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { granted ->
    if (granted) showScanner = true
  }
  val pickFiles = rememberLauncherForActivityResult(ActivityResultContracts.OpenMultipleDocuments()) { uris ->
    scope.launch(Dispatchers.IO) {
      val items = uris.mapNotNull { app.storage.querySingleUri(it) }
      withContext(Dispatchers.Main) { queue.addAll(items) }
    }
  }
  val pickFolder = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocumentTree()) { uri ->
    if (uri != null) {
      scope.launch(Dispatchers.IO) {
        val items = app.storage.scanTreeUri(uri)
        withContext(Dispatchers.Main) { queue.addAll(items) }
      }
    }
  }

  fun ensureNotifPerm() {
    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
      notifPerm.launch(Manifest.permission.POST_NOTIFICATIONS)
    }
  }

  if (showScanner) {
    QrScannerSheet(
      onScanned = { uri -> target = uri; showScanner = false },
      onClose = { showScanner = false },
    )
    return
  }

  Scaffold(
    bottomBar = {
      NavigationBar {
        XferTab.entries.forEach { tab ->
          val icon = when (tab) {
            XferTab.SEND -> Icons.Default.Upload
            XferTab.RECEIVE -> Icons.Default.Download
            XferTab.VAULT -> Icons.Default.Lock
            XferTab.SETTINGS -> Icons.Default.Settings
          }
          NavigationBarItem(
            selected = activeTab == tab,
            onClick = { onTabChange(tab) },
            icon = { Icon(icon, contentDescription = tab.label) },
            label = { Text(tab.label) },
          )
        }
      }
    },
  ) { pad ->
    Column(Modifier.fillMaxSize().padding(pad).padding(16.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
      if (statusBanner.isNotEmpty()) {
        Text(statusBanner, color = MaterialTheme.colorScheme.primary, style = MaterialTheme.typography.bodySmall)
      }
      when (activeTab) {
        XferTab.SEND -> {
          Text("Send Files", style = MaterialTheme.typography.headlineSmall)
          if (!app.network.isOnLocalNetwork()) {
            Card(Modifier.fillMaxWidth()) {
              Text("Connect to Wi-Fi or a Hotspot to transfer over LAN.", Modifier.padding(12.dp), style = MaterialTheme.typography.bodySmall)
            }
          }
          Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            OutlinedButton(onClick = { pickFiles.launch(arrayOf("*/*")) }) { Text("Add Files") }
            OutlinedButton(onClick = { pickFolder.launch(null) }) { Text("Add Folder") }
          }
          Text("Queue: ${queue.size} items (${formatBytes(queue.sumOf { it.size })})", style = MaterialTheme.typography.bodySmall)
          LazyColumn(Modifier.weight(1f)) {
            itemsIndexed(queue) { idx, item ->
              Row(Modifier.fillMaxWidth().padding(vertical = 4.dp), horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically) {
                Text(item.relPath, Modifier.weight(1f), maxLines = 1)
                OutlinedButton(onClick = { queue.removeAt(idx) }) { Text("Remove") }
              }
            }
          }
          Text("Nearby Devices", style = MaterialTheme.typography.titleMedium)
          if (peers.isEmpty()) {
            Text("No nearby XFER devices found yet.", style = MaterialTheme.typography.bodySmall)
          } else {
            peers.take(4).forEach { p ->
              OutlinedButton(onClick = { target = "${p.ip}:${p.port}" }, modifier = Modifier.fillMaxWidth()) {
                Text("${p.name} (${p.osLabel}) — ${p.ip}:${p.port}")
              }
            }
          }
          Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            OutlinedTextField(
              value = target, onValueChange = { target = it },
              label = { Text("IP:47911 or xfer://v1?...") }, singleLine = true, modifier = Modifier.weight(1f),
            )
            IconButton(onClick = { camPerm.launch(Manifest.permission.CAMERA) }) {
              Icon(Icons.Default.QrCodeScanner, contentDescription = "Scan QR")
            }
          }
          Button(
            enabled = queue.isNotEmpty() && target.isNotBlank() && service != null,
            modifier = Modifier.fillMaxWidth(),
            onClick = {
              ensureNotifPerm()
              ContextCompat.startForegroundService(ctx, Intent(ctx, XferTransferService::class.java))
              val t = target.trim()
              if (t.startsWith("xfer://v1?")) {
                val dec = XferNative.uriDecode(t.toByteArray(Charsets.UTF_8))?.toString(Charsets.UTF_8)?.split('\t')
                if (dec != null && dec.size >= 4) {
                  val pk = hexToBytes(dec[2])
                  val psk = hexToBytes(dec[3])
                  service?.startSend(dec[0], dec[1].toIntOrNull() ?: 47911, queue.toList(), settings, pk, psk)
                } else {
                  statusBanner = "Invalid pairing URI."
                }
              } else {
                val parts = t.split(':')
                val host = parts[0]
                val port = parts.getOrNull(1)?.toIntOrNull() ?: settings.tcpPort
                service?.startSend(host, port, queue.toList(), settings)
              }
            },
          ) { Text("Send Now") }
        }

        XferTab.RECEIVE -> {
          Text("Receive Files", style = MaterialTheme.typography.headlineSmall)
          val qrBmp: ImageBitmap? = remember(transferState.pairingUri) {
            transferState.pairingUri?.let { generateQrBitmap(it, 512) }
          }
          Card(Modifier.fillMaxWidth()) {
            Column(Modifier.padding(16.dp), horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(12.dp)) {
              Text(if (transferState.isActive && transferState.isReceiving) "Listening on ${transferState.listeningIp ?: "0.0.0.0"}:${transferState.listeningPort}" else "Standby")
              Button(onClick = {
                if (transferState.isActive && transferState.isReceiving) {
                  service?.cancelSession(false)
                } else {
                  ensureNotifPerm()
                  ContextCompat.startForegroundService(ctx, Intent(ctx, XferTransferService::class.java))
                  service?.startReceive(settings)
                }
              }) { Text(if (transferState.isActive && transferState.isReceiving) "Stop Receiving" else "Start Receiving") }
              if (qrBmp != null) {
                Image(qrBmp, contentDescription = "Pairing QR", modifier = Modifier.size(220.dp).background(Color.White).padding(8.dp))
                OutlinedButton(onClick = {
                  val cm = ctx.getSystemService(ClipboardManager::class.java)
                  cm.setPrimaryClip(ClipData.newPlainText("XFER URI", transferState.pairingUri))
                  statusBanner = "Pairing URI copied."
                }) { Text("Copy URI") }
              }
              Text("Saved to Downloads/XFER", style = MaterialTheme.typography.bodySmall)
            }
          }
        }

        XferTab.VAULT -> {
          var isEncrypt by remember { mutableStateOf(true) }
          var pass by remember { mutableStateOf("") }
          var vaultMsg by remember { mutableStateOf("") }
          val pickVault = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
            if (uri != null && pass.isNotEmpty()) {
              val pBytes = pass.toByteArray(Charsets.UTF_8)
              pass = ""
              scope.launch(Dispatchers.IO) {
                val item = app.storage.querySingleUri(uri)
                val tmpIn = app.storage.copyUriToTemp(uri, item?.relPath ?: "file")
                val stage = app.storage.createStagingDir()
                val outName = if (isEncrypt) "${item?.relPath ?: "file"}.xferenc" else (item?.relPath ?: "file").removeSuffix(".xferenc")
                val outFile = File(stage, outName)
                val rc = if (tmpIn != null) XferNative.vaultRun(
                  if (isEncrypt) 1 else 2,
                  tmpIn.absolutePath.toByteArray(Charsets.UTF_8),
                  outFile.absolutePath.toByteArray(Charsets.UTF_8),
                  pBytes, null,
                ) else -1
                pBytes.fill(0)
                tmpIn?.delete()
                if (rc == 0) app.storage.exportStagingToDownloads(stage) else stage.deleteRecursively()
                withContext(Dispatchers.Main) {
                  vaultMsg = if (rc == 0) "Done! Saved to Downloads/XFER/$outName" else "Failed: ${XferNative.statusHint(rc)}"
                }
              }
            }
          }
          Text("Encrypted Vault (.xferenc)", style = MaterialTheme.typography.headlineSmall)
          Text("Offline Argon2id + XChaCha20-Poly1305 encryption. Passphrases are never stored.", style = MaterialTheme.typography.bodySmall)
          Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            if (isEncrypt) Button(onClick = {}) { Text("Encrypt") } else OutlinedButton(onClick = { isEncrypt = true }) { Text("Encrypt") }
            if (!isEncrypt) Button(onClick = {}) { Text("Decrypt") } else OutlinedButton(onClick = { isEncrypt = false }) { Text("Decrypt") }
          }
          OutlinedTextField(
            value = pass, onValueChange = { pass = it },
            label = { Text("Passphrase") }, visualTransformation = PasswordVisualTransformation(),
            singleLine = true, modifier = Modifier.fillMaxWidth(),
          )
          Button(enabled = pass.isNotEmpty(), onClick = { pickVault.launch(arrayOf("*/*")) }, modifier = Modifier.fillMaxWidth()) {
            Text(if (isEncrypt) "Select File to Encrypt" else "Select .xferenc to Decrypt")
          }
          if (vaultMsg.isNotEmpty()) Text(vaultMsg, style = MaterialTheme.typography.bodySmall)
        }

        XferTab.SETTINGS -> {
          var nameEdit by remember(settings.deviceName) { mutableStateOf(settings.deviceName) }
          Text("Settings", style = MaterialTheme.typography.headlineSmall)
          OutlinedTextField(
            value = nameEdit,
            onValueChange = { nameEdit = it; scope.launch { app.settings.update { s -> s.copy(deviceName = it) } } },
            label = { Text("Device Name") }, singleLine = true, modifier = Modifier.fillMaxWidth(),
          )
          Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically) {
            Text("In-Transit Encryption")
            Switch(checked = settings.cryptoMode == 1, onCheckedChange = { on -> scope.launch { app.settings.update { it.copy(cryptoMode = if (on) 1 else 0) } } })
          }
          Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically) {
            Text("LZ4 Compression")
            Switch(checked = settings.enableLz4, onCheckedChange = { on -> scope.launch { app.settings.update { it.copy(enableLz4 = on) } } })
          }
          Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically) {
            Text("Resume Checkpoints")
            Switch(checked = settings.enableResume, onCheckedChange = { on -> scope.launch { app.settings.update { it.copy(enableResume = on) } } })
          }
          Spacer(Modifier.height(8.dp))
          Text("XFER Android ${runCatching { XferNative.getVersion() }.getOrDefault("1.1.0")} · Protocol 1.0", style = MaterialTheme.typography.bodySmall)
        }
      }
    }
  }

  transferState.sasCode?.let { code ->
    SasDialog(code = code, onAccept = { service?.confirmAuth(true) }, onReject = { service?.confirmAuth(false) })
  }
  if (transferState.isActive && (transferState.stateCode in 3..6 || transferState.isExporting)) {
    TransferDialog(
      state = transferState,
      samples = speedSamples,
      onPauseResume = { service?.togglePause() },
      onCancel = { service?.cancelSession(true) },
    )
  }
}
