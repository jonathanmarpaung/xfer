#include "mem_safe.h"
#include "pal_net.h"
#include "pal_win_internal.h"

#include <iphlpapi.h>
XferStatus xferPalNetEnumerate(XferNetAddr *ol, size_t mc, size_t *oc) {
  ULONG sz = 16384;
  IP_ADAPTER_ADDRESSES *buf, *ad;
  size_t cnt = 0, i, j;
  *oc = 0;
  if (!(buf = malloc(sz))) {
    return XFER_ERR_NOMEM;
  }
  if (GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST, NULL, buf,
                           &sz) == ERROR_BUFFER_OVERFLOW) {
    IP_ADAPTER_ADDRESSES *nb = realloc(buf, sz);
    if (!nb) {
      free(buf);
      return XFER_ERR_NOMEM;
    }
    buf = nb;
    if (GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST, NULL, buf,
                             &sz) != NO_ERROR) {
      free(buf);
      return XFER_ERR_SYS_INTERNAL;
    }
  }
  for (ad = buf; ad && cnt < mc; ad = ad->Next) {
    IP_ADAPTER_UNICAST_ADDRESS *ua;
    if (ad->OperStatus != IfOperStatusUp || ad->IfType == IF_TYPE_SOFTWARE_LOOPBACK) {
      continue;
    }
    for (ua = ad->FirstUnicastAddress; ua && cnt < mc; ua = ua->Next) {
      struct sockaddr_in *sin = (void *)ua->Address.lpSockaddr;
      char ip[46];
      XferNetAddr *e = &ol[cnt];
      if (sin->sin_family != AF_INET || !inet_ntop(AF_INET, &sin->sin_addr, ip, 46)) {
        continue;
      }
      memset(e, 0, sizeof(*e));
      (void)WideCharToMultiByte(CP_UTF8, 0, ad->FriendlyName, -1, e->iface_name, 64, NULL, NULL);
      (void)xferStrCopy(e->ip_str, 46, ip, NULL);
      (void)xferStrCopy(e->broadcast_str, 16, "255.255.255.255", NULL);
      e->family = 4;
      e->is_up = true;
      if (strncmp(ip, "192.168.137.", 12) == 0 || strncmp(ip, "10.42.0.", 8) == 0) {
        e->kind = XFER_NIC_HOTSPOT;
        e->priority_score = 100;
      } else if (ad->IfType == IF_TYPE_IEEE80211) {
        e->kind = XFER_NIC_WIFI;
        e->priority_score = 80;
      } else if (strstr(e->iface_name, "vEthernet") || strstr(e->iface_name, "WSL") ||
                 strncmp(ip, "169.254.", 8) == 0) {
        e->kind = XFER_NIC_VIRTUAL;
        e->priority_score = 10;
      } else {
        e->kind = XFER_NIC_ETHERNET;
        e->priority_score = 60;
      }
      cnt++;
    }
  }
  free(buf);
  for (i = 0; i < cnt; ++i) {
    for (j = i + 1; j < cnt; ++j) {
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
  if (!on || cap < 2) {
    return XFER_ERR_INVALID_ARG;
  }
  if (gethostname(on, (int)(cap - 1)) != 0) {
    return xferPalMapWinErr((DWORD)WSAGetLastError());
  }
  on[cap - 1] = '\0';
  return XFER_OK;
}
