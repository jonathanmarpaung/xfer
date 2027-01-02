#include "mem_safe.h"
#include "pal_net.h"
#include "pal_win_internal.h"

#include <iphlpapi.h>
static bool isVirtualName(const char *n) {
  static const char *const k_virt[] = {
    "vEthernet", "WSL",    "Hyper-V", "VMware",      "VirtualBox", "WireGuard", "Tailscale",
    "ZeroTier",  "Radmin", "Docker",  "TAP-Windows", "Wintun",     "OpenVPN",   "Hamachi",
    "utun",      "wg0",    "wg1",     "sing-tun",    "Clash"};
  size_t i;
  if (!n) {
    return false;
  }
  for (i = 0u; i < sizeof(k_virt) / sizeof(k_virt[0]); ++i) {
    if (strstr(n, k_virt[i]) != NULL) {
      return true;
    }
  }
  return false;
}
XferStatus xferPalNetEnumerate(XferNetAddr *ol, size_t mc, size_t *oc) {
  ULONG sz = 16384u, rc;
  ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST;
  IP_ADAPTER_ADDRESSES *buf, *ad;
  size_t cnt = 0u, i, j;
  if (!oc || (!ol && mc)) {
    return XFER_ERR_INVALID_ARG;
  }
  *oc = 0u;
  if (!(buf = calloc(1u, sz))) {
    return XFER_ERR_NOMEM;
  }
  rc = GetAdaptersAddresses(AF_INET, flags, NULL, buf, &sz);
  if (rc == ERROR_BUFFER_OVERFLOW) {
    IP_ADAPTER_ADDRESSES *nb = realloc(buf, sz);
    if (!nb) {
      free(buf);
      return XFER_ERR_NOMEM;
    }
    buf = nb;
    rc = GetAdaptersAddresses(AF_INET, flags, NULL, buf, &sz);
  }
  if (rc != NO_ERROR) {
    free(buf);
    return (rc == ERROR_NO_DATA) ? XFER_OK : xferPalMapWinErr(rc);
  }
  for (ad = buf; ad && cnt < mc; ad = ad->Next) {
    IP_ADAPTER_UNICAST_ADDRESS *ua;
    if (ad->OperStatus != IfOperStatusUp || ad->IfType == IF_TYPE_SOFTWARE_LOOPBACK) {
      continue;
    }
    for (ua = ad->FirstUnicastAddress; ua && cnt < mc; ua = ua->Next) {
      struct sockaddr_in *sin = (struct sockaddr_in *)(void *)ua->Address.lpSockaddr;
      char ip[46];
      XferNetAddr *e = &ol[cnt];
      if (!sin || sin->sin_family != AF_INET || !inet_ntop(AF_INET, &sin->sin_addr, ip, 46)) {
        continue;
      }
      memset(e, 0, sizeof(*e));
      if (ad->FriendlyName) {
        (void)WideCharToMultiByte(CP_UTF8, 0, ad->FriendlyName, -1, e->iface_name, 63, NULL, NULL);
        e->iface_name[63] = '\0';
      }
      (void)xferStrCopy(e->ip_str, 46, ip, NULL);
      (void)xferStrCopy(e->broadcast_str, 16, "255.255.255.255", NULL);
      e->family = 4u;
      e->is_up = true;
      if (ad->IfType == IF_TYPE_TUNNEL || isVirtualName(e->iface_name) ||
          strncmp(ip, "169.254.", 8) == 0) {
        e->kind = XFER_NIC_VIRTUAL;
        e->priority_score = 10u;
      } else if (strncmp(ip, "192.168.137.", 12) == 0 || strncmp(ip, "192.168.43.", 11) == 0 ||
                 strncmp(ip, "192.168.49.", 11) == 0 || strncmp(ip, "10.42.0.", 8) == 0) {
        e->kind = XFER_NIC_HOTSPOT;
        e->priority_score = 100u;
      } else if (ad->IfType == IF_TYPE_IEEE80211) {
        e->kind = XFER_NIC_WIFI;
        e->priority_score = 80u;
      } else {
        e->kind = XFER_NIC_ETHERNET;
        e->priority_score = 60u;
      }
      cnt++;
    }
  }
  free(buf);
  for (i = 0u; i < cnt; ++i) {
    for (j = i + 1u; j < cnt; ++j) {
      if (ol[j].priority_score > ol[i].priority_score) {
        XferNetAddr t = ol[i];
        ol[i] = ol[j];
        ol[j] = t;
      }
    }
  }
  *oc = cnt;
  return XFER_OK;
}
XferStatus xferPalNetGetHostname(char *on, size_t cap) {
  if (!on || cap < 2u) {
    return XFER_ERR_INVALID_ARG;
  }
  if (gethostname(on, (int)(cap - 1u)) != 0) {
    return xferPalMapWinErr((DWORD)WSAGetLastError());
  }
  on[cap - 1u] = '\0';
  return XFER_OK;
}
