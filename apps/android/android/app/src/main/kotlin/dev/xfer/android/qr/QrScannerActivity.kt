package dev.xfer.android.qr
import android.app.Activity
import android.content.Intent
import android.graphics.Color
import android.os.Bundle
import android.view.Gravity
import android.widget.Button
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.TextView
import androidx.activity.ComponentActivity
import androidx.camera.core.*
import androidx.camera.lifecycle.ProcessCameraProvider
import androidx.camera.view.PreviewView
import androidx.core.content.ContextCompat
import com.google.zxing.*
import com.google.zxing.common.HybridBinarizer
import com.google.zxing.qrcode.QRCodeReader
import dev.xfer.android.jni.XferNative
import java.util.concurrent.ExecutorService
import java.util.concurrent.Executors

class QrScannerActivity : ComponentActivity() {
  companion object { const val EXTRA_URI = "xfer_uri" }
  private lateinit var executor: ExecutorService
  private var camera: Camera? = null
  private var torchOn = false
  @Volatile private var finished = false

  override fun onCreate(savedInstanceState: Bundle?) {
    super.onCreate(savedInstanceState)
    executor = Executors.newSingleThreadExecutor()
    val root = FrameLayout(this).apply { setBackgroundColor(Color.BLACK) }
    val previewView = PreviewView(this)
    root.addView(previewView, FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT))
    val hint = TextView(this).apply {
      text = "Point camera at an XFER pairing QR code"; setTextColor(Color.WHITE)
      setBackgroundColor(Color.argb(140, 0, 0, 0)); setPadding(36, 20, 36, 20)
    }
    root.addView(hint, FrameLayout.LayoutParams(FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.TOP or Gravity.CENTER_HORIZONTAL).apply { topMargin = 120 })
    val controls = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER }
    val torchBtn = Button(this).apply {
      text = "Flash Off"
      setOnClickListener {
        val cam = camera ?: return@setOnClickListener
        if (cam.cameraInfo.hasFlashUnit()) { torchOn = !torchOn; cam.cameraControl.enableTorch(torchOn); text = if (torchOn) "Flash On" else "Flash Off" }
      }
    }
    val closeBtn = Button(this).apply { text = "Close"; setOnClickListener { setResult(Activity.RESULT_CANCELED); finish() } }
    controls.addView(torchBtn); controls.addView(closeBtn)
    root.addView(controls, FrameLayout.LayoutParams(FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.BOTTOM or Gravity.CENTER_HORIZONTAL).apply { bottomMargin = 110 })
    setContentView(root)
    startCamera(previewView, torchBtn)
  }

  private fun startCamera(previewView: PreviewView, torchBtn: Button) {
    val future = ProcessCameraProvider.getInstance(this)
    future.addListener({
      val provider = runCatching { future.get() }.getOrNull() ?: run { finish(); return@addListener }
      val preview = Preview.Builder().build().also { it.surfaceProvider = previewView.surfaceProvider }
      val reader = QRCodeReader(); var lastCheckMs = 0L
      val analysis = ImageAnalysis.Builder().setBackpressureStrategy(ImageAnalysis.STRATEGY_KEEP_ONLY_LATEST).build()
      analysis.setAnalyzer(executor) { proxy ->
        try {
          val now = System.currentTimeMillis()
          if (!finished && now - lastCheckMs > 150L && proxy.planes.isNotEmpty()) {
            lastCheckMs = now
            val buf = proxy.planes[0].buffer; val data = ByteArray(buf.remaining()); buf.get(data)
            val src = PlanarYUVLuminanceSource(data, proxy.width, proxy.height, 0, 0, proxy.width, proxy.height, false)
            val decoded = runCatching { reader.decode(BinaryBitmap(HybridBinarizer(src))) }.getOrNull()
            reader.reset()
            val text = decoded?.text
            if (text != null && text.startsWith("xfer://v1?") && XferNative.uriDecode(text.toByteArray(Charsets.UTF_8)) != null) {
              finished = true
              ContextCompat.getMainExecutor(this).execute { setResult(Activity.RESULT_OK, Intent().putExtra(EXTRA_URI, text)); finish() }
            }
          }
        } finally { proxy.close() }
      }
      runCatching {
        provider.unbindAll()
        camera = provider.bindToLifecycle(this, CameraSelector.DEFAULT_BACK_CAMERA, preview, analysis)
        torchBtn.isEnabled = camera?.cameraInfo?.hasFlashUnit() == true
      }.onFailure { setResult(Activity.RESULT_CANCELED); finish() }
    }, ContextCompat.getMainExecutor(this))
  }
  override fun onDestroy() { executor.shutdownNow(); super.onDestroy() }
}
