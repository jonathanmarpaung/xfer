package dev.xfer.android.net

import android.content.Context
import android.net.ConnectivityManager
import android.net.NetworkCapabilities
import java.net.Inet4Address
import java.net.NetworkInterface

class NetworkHelper(private val context: Context) {
  fun getBestLocalIpv4(): String? {
    val cm = context.getSystemService(Context.CONNECTIVITY_SERVICE) as? ConnectivityManager
    if (cm != null) {
      val net = cm.activeNetwork
      val caps = if (net != null) cm.getNetworkCapabilities(net) else null
      val isLocal = caps != null &&
        (caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) ||
          caps.hasTransport(NetworkCapabilities.TRANSPORT_ETHERNET)) &&
        !caps.hasTransport(NetworkCapabilities.TRANSPORT_VPN)
      if (isLocal) {
        val lp = cm.getLinkProperties(net)
        val addr = lp?.linkAddresses
          ?.map { it.address }
          ?.filterIsInstance<Inet4Address>()
          ?.firstOrNull { !it.isLoopbackAddress && !it.isLinkLocalAddress }
        if (addr != null) return addr.hostAddress
      }
    }
    return scanInterfacesFallback()
  }

  fun isOnLocalNetwork(): Boolean = getBestLocalIpv4() != null

  private fun scanInterfacesFallback(): String? {
    val ifaces = runCatching { NetworkInterface.getNetworkInterfaces()?.toList() }.getOrNull() ?: return null
    var bestIp: String? = null
    var bestScore = -1
    for (nif in ifaces) {
      if (!runCatching { nif.isUp && !nif.isLoopback }.getOrDefault(false)) continue
      val n = nif.name ?: continue
      if (n.startsWith("rmnet") || n.startsWith("r_rmnet") || n.startsWith("v4-rmnet") ||
        n.startsWith("ccmni") || n.startsWith("pdp") || n.startsWith("clat") ||
        n.startsWith("dummy") || n.startsWith("tun") || n.startsWith("wg")) {
        continue
      }
      for (addr in nif.inetAddresses.toList()) {
        if (addr !is Inet4Address || addr.isLoopbackAddress || addr.isLinkLocalAddress) continue
        val ip = addr.hostAddress ?: continue
        val score = when {
          ip.startsWith("192.168.43.") || ip.startsWith("192.168.49.") ||
            ip.startsWith("10.42.0.") || ip.startsWith("192.168.137.") ||
            n.startsWith("ap") || n.startsWith("swlan") || n == "wlan1" -> 100
          n.startsWith("wl") -> 80
          n.startsWith("eth") -> 60
          else -> 20
        }
        if (score > bestScore) {
          bestScore = score
          bestIp = ip
        }
      }
    }
    return bestIp
  }
}
