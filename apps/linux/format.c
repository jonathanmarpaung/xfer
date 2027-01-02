#include "xfer_linux.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void fmt_bytes(char *out, size_t cap, uint64_t bytes) {
  double v = (double)bytes;
  if (v >= 1073741824.0) {
    (void)snprintf(out, cap, "%.2f GiB", v / 1073741824.0);
  } else if (v >= 1048576.0) {
    (void)snprintf(out, cap, "%.2f MiB", v / 1048576.0);
  } else if (v >= 1024.0) {
    (void)snprintf(out, cap, "%.1f KiB", v / 1024.0);
  } else {
    (void)snprintf(out, cap, "%llu B", (unsigned long long)bytes);
  }
}

void fmt_eta(char *out, size_t cap, uint64_t sec) {
  if (sec == 0u) {
    (void)snprintf(out, cap, "--");
  } else if (sec >= 3600u) {
    (void)snprintf(out, cap, "%lluh %llum", (unsigned long long)(sec / 3600u),
                   (unsigned long long)((sec % 3600u) / 60u));
  } else if (sec >= 60u) {
    (void)snprintf(out, cap, "%llum %llus", (unsigned long long)(sec / 60u),
                   (unsigned long long)(sec % 60u));
  } else {
    (void)snprintf(out, cap, "%llus", (unsigned long long)sec);
  }
}

static bool parse_port_str(const char *s, uint16_t *out) {
  char *end = NULL;
  unsigned long v;
  if (!s || s[0] < '0' || s[0] > '9') {
    return false;
  }
  v = strtoul(s, &end, 10);
  if (!end || *end != '\0' || v == 0ul || v > 65535ul) {
    return false;
  }
  *out = (uint16_t)v;
  return true;
}

bool parse_host_port(const char *input, char *host_out, size_t host_cap, uint16_t *port_out) {
  const char *p = input, *colon;
  size_t len;
  if (!input || !host_out || host_cap < 2u || !port_out) {
    return false;
  }
  while (*p == ' ' || *p == '\t') {
    p++;
  }
  len = strlen(p);
  while (len > 0u && (p[len - 1u] == ' ' || p[len - 1u] == '\t')) {
    len--;
  }
  if (len == 0u) {
    return false;
  }
  if (p[0] == '[') {
    const char *rb = memchr(p, ']', len);
    size_t hlen;
    if (!rb || rb == p + 1) {
      return false;
    }
    hlen = (size_t)(rb - (p + 1));
    if (hlen >= host_cap) {
      return false;
    }
    memcpy(host_out, p + 1, hlen);
    host_out[hlen] = '\0';
    if ((size_t)(rb - p) + 1u == len) {
      return true;
    }
    if (rb[1] != ':') {
      return false;
    }
    {
      char pbuf[16];
      size_t plen = len - (size_t)(rb - p) - 2u;
      if (plen == 0u || plen >= sizeof(pbuf)) {
        return false;
      }
      memcpy(pbuf, rb + 2, plen);
      pbuf[plen] = '\0';
      return parse_port_str(pbuf, port_out);
    }
  }
  colon = strrchr(p, ':');
  if (colon && strchr(p, ':') == colon && (size_t)(colon - p) < len) {
    size_t hlen = (size_t)(colon - p), plen = len - hlen - 1u;
    char pbuf[16];
    if (hlen == 0u || hlen >= host_cap || plen == 0u || plen >= sizeof(pbuf)) {
      return false;
    }
    memcpy(host_out, p, hlen);
    host_out[hlen] = '\0';
    memcpy(pbuf, colon + 1, plen);
    pbuf[plen] = '\0';
    return parse_port_str(pbuf, port_out);
  }
  if (len >= host_cap) {
    return false;
  }
  memcpy(host_out, p, len);
  host_out[len] = '\0';
  return true;
}

const char *os_kind_icon(uint8_t k) {
  switch (k) {
    case XFER_OS_ANDROID:
      return "phone-symbolic";
    case XFER_OS_LINUX:
    case XFER_OS_WINDOWS:
    case XFER_OS_MACOS:
      return "computer-symbolic";
    default:
      return "network-workgroup-symbolic";
  }
}
const char *os_kind_name(uint8_t k) {
  switch (k) {
    case XFER_OS_LINUX:
      return "Linux";
    case XFER_OS_WINDOWS:
      return "Windows";
    case XFER_OS_MACOS:
      return "macOS";
    case XFER_OS_ANDROID:
      return "Android";
    default:
      return "Device";
  }
}
void ui_toast(XferLinuxApp *st, const char *msg) {
  AdwToast *toast;
  if (!st || !st->toast_overlay || !msg || st->shutting_down) {
    return;
  }
  toast = adw_toast_new(msg);
  adw_toast_set_timeout(toast, 4u);
  adw_toast_overlay_add_toast(st->toast_overlay, toast);
}
