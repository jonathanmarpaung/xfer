package dev.xfer.android.ui.components

import androidx.camera.core.CameraSelector
import androidx.camera.core.ImageAnalysis
import androidx.camera.core.Preview
import androidx.camera.lifecycle.ProcessCameraProvider
import androidx.camera.view.PreviewView
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Button
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.core.content.ContextCompat
import androidx.lifecycle.compose.LocalLifecycleOwner
import com.google.zxing.BinaryBitmap
import com.google.zxing.PlanarYUVLuminanceSource
import com.google.zxing.common.HybridBinarizer
import com.google.zxing.qrcode.QRCodeReader
import dev.xfer.android.jni.XferNative
import java.util.concurrent.Executors

@Composable
fun QrScannerSheet(onScanned: (String) -> Unit, onClose: () -> Unit) {
  val context = LocalContext.current
  val lifecycleOwner = LocalLifecycleOwner.current
  val executor = remember { Executors.newSingleThreadExecutor() }
  DisposableEffect(Unit) { onDispose { executor.shutdown() } }

  Surface(modifier = Modifier.fillMaxSize()) {
    Box(modifier = Modifier.fillMaxSize()) {
      AndroidView(
        modifier = Modifier.fillMaxSize(),
        factory = { ctx ->
          val pv = PreviewView(ctx)
          val future = ProcessCameraProvider.getInstance(ctx)
          future.addListener({
            val provider = future.get()
            val preview = Preview.Builder().build().also { it.surfaceProvider = pv.surfaceProvider }
            val reader = QRCodeReader()
            var lastHit = 0L
            val analysis = ImageAnalysis.Builder()
              .setBackpressureStrategy(ImageAnalysis.STRATEGY_KEEP_ONLY_LATEST)
              .build()
            analysis.setAnalyzer(executor) { proxy ->
              try {
                val now = System.currentTimeMillis()
                if (now - lastHit > 1000L && proxy.planes.isNotEmpty()) {
                  val buf = proxy.planes[0].buffer
                  val data = ByteArray(buf.remaining())
                  buf.get(data)
                  val src = PlanarYUVLuminanceSource(data, proxy.width, proxy.height, 0, 0, proxy.width, proxy.height, false)
                  val res = runCatching { reader.decode(BinaryBitmap(HybridBinarizer(src))) }.getOrNull()
                  reader.reset()
                  val text = res?.text
                  if (text != null && text.startsWith("xfer://v1?") &&
                    XferNative.uriDecode(text.toByteArray(Charsets.UTF_8)) != null) {
                    lastHit = now
                    ContextCompat.getMainExecutor(ctx).execute { onScanned(text) }
                  }
                }
              } finally {
                proxy.close()
              }
            }
            provider.unbindAll()
            provider.bindToLifecycle(lifecycleOwner, CameraSelector.DEFAULT_BACK_CAMERA, preview, analysis)
          }, ContextCompat.getMainExecutor(ctx))
          pv
        },
      )
      Button(
        onClick = onClose,
        modifier = Modifier.align(Alignment.BottomCenter).padding(24.dp),
      ) { Text("Close Scanner") }
    }
  }
}
