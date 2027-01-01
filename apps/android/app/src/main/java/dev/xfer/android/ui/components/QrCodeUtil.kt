package dev.xfer.android.ui.components

import android.graphics.Bitmap
import android.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import com.google.zxing.BarcodeFormat
import com.google.zxing.qrcode.QRCodeWriter

fun generateQrBitmap(content: String, sizePx: Int = 512): ImageBitmap? = runCatching {
  val matrix = QRCodeWriter().encode(content, BarcodeFormat.QR_CODE, sizePx, sizePx)
  val bmp = Bitmap.createBitmap(sizePx, sizePx, Bitmap.Config.RGB_565)
  for (y in 0 until sizePx) {
    for (x in 0 until sizePx) {
      bmp.setPixel(x, y, if (matrix.get(x, y)) Color.BLACK else Color.WHITE)
    }
  }
  bmp.asImageBitmap()
}.getOrNull()
