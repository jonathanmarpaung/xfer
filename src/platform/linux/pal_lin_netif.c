#include "mem_safe.h"
#include "pal_lin_internal.h"
#include "pal_net.h"

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static bool sw(const char *s, const char *p) {
  return strncmp(s, p, strlen(p)) == 0;
}
static bool isWl(const char *n) {
  char p[160];
  struct stat st;
  if (sw(n, "wl")) {
    return true;
  }
  (void)snprintf(p, sizeof(p), "/sys/class/net/%s/wireless", n);
  return stat(p, &st) == 0;
}
XferStatus xferPalNetEnumerate(XferNetAddr *ol, size_t mc, size_t *oc) {
  struct ifaddrs *ifap = NULL, *ifa;
  size_t cnt = 0, i, j;
  if (!ol || !oc) {
    return XFER_ERR_INVALID_ARG;
  }
  *oc = 0;
  if (getifaddrs(&ifap) != 0) {
#if defined(__ANDROID__)
    if (errno == EACCES || errno == EPERM) {
      return XFER_OK;
    }
#endif
    return xferPalMapErrno(errno);
  }
  for (ifa = ifap; ifa && cnt < mc; ifa = ifa->ifa_next) {
    char ip[46];
    XferNetAddr *e;
    if (!ifa->ifa_addr || !ifa->ifa_name || !(ifa->ifa_flags & IFF_UP) ||
        (ifa->ifa_flags & IFF_LOOPBACK) || ifa->ifa_addr->sa_family != AF_INET) {
      continue;
    }
    if (!inet_ntop(AF_INET, &((struct sockaddr_in *)ifa->ifa_addr)->sin_addr, ip, 46)) {
      continue;
    }
#if defined(__ANDROID__)
    if (sw(ifa->ifa_name, "rmnet") || sw(ifa->ifa_name, "r_rmnet") ||
        sw(ifa->ifa_name, "v4-rmnet") || sw(ifa->ifa_name, "ccmni") || sw(ifa->ifa_name, "pdp") ||
        sw(ifa->ifa_name, "clat") || sw(ifa->ifa_name, "dummy")) {
      continue;
    }
#endif
    e = &ol[cnt];
    memset(e, 0, sizeof(*e));
    (void)xferStrCopy(e->iface_name, 64, ifa->ifa_name, NULL);
    (void)xferStrCopy(e->ip_str, 46, ip, NULL);
    if ((ifa->ifa_flags & IFF_BROADCAST) && ifa->ifa_broadaddr &&
        ifa->ifa_broadaddr->sa_family == AF_INET) {
      (void)inet_ntop(AF_INET, &((struct sockaddr_in *)ifa->ifa_broadaddr)->sin_addr,
                      e->broadcast_str, 16);
    }
    e->family = 4;
    e->is_up = true;
    if (sw(ifa->ifa_name, "docker") || sw(ifa->ifa_name, "br-") || sw(ifa->ifa_name, "veth") ||
        sw(ifa->ifa_name, "virbr") || sw(ifa->ifa_name, "wg") || sw(ifa->ifa_name, "tun") ||
        sw(ifa->ifa_name, "tailscale") || sw(ip, "169.254.")) {
      e->kind = XFER_NIC_VIRTUAL;
      e->priority_score = 10;
    } else if (sw(ip, "10.42.0.") || sw(ip, "192.168.137.") || sw(ip, "192.168.43.") ||
               sw(ip, "192.168.49.") || sw(ifa->ifa_name, "ap") || sw(ifa->ifa_name, "swlan") ||
               strcmp(ifa->ifa_name, "wlan1") == 0) {
      e->kind = XFER_NIC_HOTSPOT;
      e->priority_score = 100;
    } else if (isWl(ifa->ifa_name)) {
      e->kind = XFER_NIC_WIFI;
      e->priority_score = 80;
    } else {
      e->kind = XFER_NIC_ETHERNET;
      e->priority_score = 60;
    }
    cnt++;
  }
  freeifaddrs(ifap);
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
  if (gethostname(on, cap - 1) != 0) {
    return xferPalMapErrno(errno);
  }
  on[cap - 1] = '\0';
#if defined(__ANDROID__)
  if (strcmp(on, "localhost") == 0 || on[0] == '\0') {
    (void)xferStrCopy(on, cap, "Android-Device", NULL);
  }
#endif
  return XFER_OK;
}
