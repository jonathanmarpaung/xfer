package dev.xfer.android.service

import android.content.Context
import android.net.wifi.WifiManager
import android.os.Build
import android.os.PowerManager

class LockManager(context: Context) {
  private val appCtx = context.applicationContext
  private val wm = appCtx.getSystemService(Context.WIFI_SERVICE) as? WifiManager
  private val pm = appCtx.getSystemService(Context.POWER_SERVICE) as? PowerManager

  private val mcastLock: WifiManager.MulticastLock? = wm?.createMulticastLock("xfer:mcast")?.apply {
    setReferenceCounted(false)
  }

  @Suppress("DEPRECATION")
  private val wifiLock: WifiManager.WifiLock? = wm?.createWifiLock(
    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) WifiManager.WIFI_MODE_FULL_LOW_LATENCY
    else WifiManager.WIFI_MODE_FULL_HIGH_PERF,
    "xfer:wifi",
  )?.apply { setReferenceCounted(false) }

  private val wakeLock: PowerManager.WakeLock? = pm?.newWakeLock(
    PowerManager.PARTIAL_WAKE_LOCK,
    "xfer:wake",
  )?.apply { setReferenceCounted(false) }

  fun acquireMulticast() { if (mcastLock?.isHeld == false) mcastLock.acquire() }
  fun releaseMulticast() { if (mcastLock?.isHeld == true) mcastLock.release() }

  fun acquireTransfer() {
    if (wifiLock?.isHeld == false) wifiLock.acquire()
    if (wakeLock?.isHeld == false) wakeLock.acquire(6 * 60 * 60 * 1000L)
  }

  fun releaseTransfer() {
    if (wifiLock?.isHeld == true) wifiLock.release()
    if (wakeLock?.isHeld == true) wakeLock.release()
  }

  fun releaseAll() {
    releaseTransfer()
    releaseMulticast()
  }
}
