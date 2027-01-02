package dev.xfer.android.qr
import android.graphics.Bitmap
import android.graphics.Color
import com.google.zxing.BarcodeFormat
import com.google.zxing.EncodeHintType
import com.google.zxing.qrcode.QRCodeWriter
import java.io.ByteArrayOutputStream
object QrCodeUtil {
  fun encodeToPng(content: String, sizePx: Int = 512): ByteArray? = runCatching {
    val sz = sizePx.coerceIn(128, 1024)
    val matrix = QRCodeWriter().encode(content, BarcodeFormat.QR_CODE, sz, sz, mapOf(EncodeHintType.MARGIN to 2))
    val bmp = Bitmap.createBitmap(sz, sz, Bitmap.Config.RGB_565)
    for (y in 0 until sz) for (x in 0 until sz) bmp.setPixel(x, y, if (matrix.get(x, y)) Color.BLACK else Color.WHITE)
    val bos = ByteArrayOutputStream(); bmp.compress(Bitmap.CompressFormat.PNG, 100, bos); bmp.recycle(); bos.toByteArray()
  }.getOrNull()
}
