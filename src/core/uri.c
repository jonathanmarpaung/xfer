#include "uri.h"

#include "path_safe.h"

#include <stdio.h>
#include <string.h>
static const char k_b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
static int b64V(char c) {
  return (c >= 'A' && c <= 'Z')   ? c - 'A'
         : (c >= 'a' && c <= 'z') ? c - 'a' + 26
         : (c >= '0' && c <= '9') ? c - '0' + 52
         : c == '-'               ? 62
         : c == '_'               ? 63
                                  : -1;
}
static void b64E(char *o, const uint8_t *in, size_t l) {
  size_t i = 0, k = 0;
  while (i + 3 <= l) {
    uint32_t v = ((uint32_t)in[i] << 16) | ((uint32_t)in[i + 1] << 8) | in[i + 2];
    o[k++] = k_b64[(v >> 18) & 63];
    o[k++] = k_b64[(v >> 12) & 63];
    o[k++] = k_b64[(v >> 6) & 63];
    o[k++] = k_b64[v & 63];
    i += 3;
  }
  if (i < l) {
    uint32_t v = ((uint32_t)in[i] << 16) | (i + 1 < l ? (uint32_t)in[i + 1] << 8 : 0u);
    o[k++] = k_b64[(v >> 18) & 63];
    o[k++] = k_b64[(v >> 12) & 63];
    if (i + 1 < l) {
      o[k++] = k_b64[(v >> 6) & 63];
    }
  }
  o[k] = '\0';
}
static XferStatus b64D(uint8_t *o, size_t cap, size_t *ol, const char *in, size_t l) {
  size_t i = 0, k = 0;
  if ((l & 3u) == 1u) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  while (i < l) {
    size_t r = l - i;
    int v0 = b64V(in[i]), v1 = b64V(in[i + 1]), v2 = r >= 3 ? b64V(in[i + 2]) : 0,
        v3 = r >= 4 ? b64V(in[i + 3]) : 0;
    uint32_t w;
    if (v0 < 0 || v1 < 0 || v2 < 0 || v3 < 0) {
      return XFER_ERR_PROTO_MALFORMED;
    }
    w = ((uint32_t)v0 << 18) | ((uint32_t)v1 << 12) | ((uint32_t)v2 << 6) | (uint32_t)v3;
    if (k >= cap) {
      return XFER_ERR_BUFFER_TOO_SMALL;
    }
    o[k++] = (uint8_t)(w >> 16);
    if (r >= 3) {
      if (k >= cap) {
        return XFER_ERR_BUFFER_TOO_SMALL;
      }
      o[k++] = (uint8_t)(w >> 8);
    }
    if (r >= 4) {
      if (k >= cap) {
        return XFER_ERR_BUFFER_TOO_SMALL;
      }
      o[k++] = (uint8_t)w;
      i += 4;
    } else {
      break;
    }
  }
  *ol = k;
  return XFER_OK;
}
static int hV(char c) {
  return (c >= '0' && c <= '9')   ? c - '0'
         : (c >= 'a' && c <= 'f') ? c - 'a' + 10
         : (c >= 'A' && c <= 'F') ? c - 'A' + 10
                                  : -1;
}
static XferStatus uEnc(char *o, size_t cap, size_t *pos, const char *s, size_t l) {
  static const char kh[] = "0123456789ABCDEF";
  size_t i;
  for (i = 0; i < l; ++i) {
    uint8_t c = (uint8_t)s[i];
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' ||
        c == '_' || c == '.' || c == '~' || c == ':' || c == '[' || c == ']') {
      if (*pos + 2 > cap) {
        return XFER_ERR_BUFFER_TOO_SMALL;
      }
      o[(*pos)++] = (char)c;
    } else {
      if (*pos + 4 > cap) {
        return XFER_ERR_BUFFER_TOO_SMALL;
      }
      o[(*pos)++] = '%';
      o[(*pos)++] = kh[c >> 4];
      o[(*pos)++] = kh[c & 15];
    }
  }
  o[*pos] = '\0';
  return XFER_OK;
}
static XferStatus uDec(char *o, size_t cap, size_t *ol, const char *s, size_t l) {
  size_t i = 0, k = 0;
  while (i < l) {
    uint8_t c = (uint8_t)s[i];
    if (c == '%') {
      int a, b;
      if (i + 2 >= l || (a = hV(s[i + 1])) < 0 || (b = hV(s[i + 2])) < 0) {
        return XFER_ERR_PROTO_MALFORMED;
      }
      c = (uint8_t)((a << 4) | b);
      i += 3;
    } else {
      i++;
    }
    if (c <= 0x1Fu || c == 0x7Fu) {
      return XFER_ERR_PROTO_MALFORMED;
    }
    if (k + 1 >= cap) {
      return XFER_ERR_BUFFER_TOO_SMALL;
    }
    o[k++] = (char)c;
  }
  o[k] = '\0';
  if (ol) {
    *ol = k;
  }
  return XFER_OK;
}
XFER_API XferStatus xferUriEncode(char *ou, size_t cap, size_t *ol, const char *host, uint16_t port,
                                  const uint8_t pk[32], const uint8_t psk[16], const char *dn) {
  char kb[48], tb[28];
  size_t pos = 0;
  int n;
  XferStatus st;
  if (!ou || !cap || !host || !host[0] || !port || !pk || !psk) {
    return XFER_ERR_INVALID_ARG;
  }
  b64E(kb, pk, 32);
  b64E(tb, psk, 16);
  n = snprintf(ou, cap, "xfer://v1?h=");
  if (n < 0 || (size_t)n >= cap) {
    return XFER_ERR_BUFFER_TOO_SMALL;
  }
  pos = (size_t)n;
  if ((st = uEnc(ou, cap, &pos, host, strlen(host))) != XFER_OK) {
    return st;
  }
  n = snprintf(ou + pos, cap - pos, "&p=%u&k=%s&t=%s", (unsigned)port, kb, tb);
  if (n < 0 || (size_t)n >= cap - pos) {
    return XFER_ERR_BUFFER_TOO_SMALL;
  }
  pos += (size_t)n;
  if (dn && dn[0]) {
    size_t dl = strlen(dn);
    if (dl > 128) {
      dl = 128;
    }
    n = snprintf(ou + pos, cap - pos, "&n=");
    if (n < 0 || (size_t)n >= cap - pos) {
      return XFER_ERR_BUFFER_TOO_SMALL;
    }
    pos += (size_t)n;
    if ((st = uEnc(ou, cap, &pos, dn, dl)) != XFER_OK) {
      return st;
    }
  }
  if (pos > 512u) {
    return XFER_ERR_BUFFER_TOO_SMALL;
  }
  if (ol) {
    *ol = pos;
  }
  return XFER_OK;
}
XFER_API XferStatus xferUriDecode(XferUriInfo *oi, const char *u) {
  size_t len;
  const char *p;
  bool hh = 0, hp = 0, hk = 0, ht = 0;
  if (!oi || !u) {
    return XFER_ERR_INVALID_ARG;
  }
  memset(oi, 0, sizeof(*oi));
  len = strlen(u);
  if (len < 10u || len > 512u || memcmp(u, "xfer://v1?", 10u) != 0) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  p = u + 10;
  while (*p) {
    const char *eq = strchr(p, '='), *amp = strchr(p, '&'), *val;
    size_t kl, vl;
    if (!eq || (amp && eq > amp)) {
      return XFER_ERR_PROTO_MALFORMED;
    }
    kl = (size_t)(eq - p);
    val = eq + 1;
    vl = amp ? (size_t)(amp - val) : strlen(val);
    if (kl == 1 && p[0] == 'h') {
      size_t hl = 0;
      if (hh || !vl || uDec(oi->host, sizeof(oi->host), &hl, val, vl) != XFER_OK || !hl ||
          !xferPathIsValidUtf8(oi->host, hl)) {
        return XFER_ERR_PROTO_MALFORMED;
      }
      hh = 1;
    } else if (kl == 1 && p[0] == 'p') {
      uint32_t pt = 0;
      size_t i;
      if (hp || !vl || vl > 5) {
        return XFER_ERR_PROTO_MALFORMED;
      }
      for (i = 0; i < vl; ++i) {
        if (val[i] < '0' || val[i] > '9') {
          return XFER_ERR_PROTO_MALFORMED;
        }
        pt = pt * 10u + (uint32_t)(val[i] - '0');
      }
      if (!pt || pt > 65535u) {
        return XFER_ERR_PROTO_MALFORMED;
      }
      oi->port = (uint16_t)pt;
      hp = 1;
    } else if (kl == 1 && p[0] == 'k') {
      size_t dl = 0;
      if (hk || b64D(oi->pubkey, 32, &dl, val, vl) != XFER_OK || dl != 32) {
        return XFER_ERR_PROTO_MALFORMED;
      }
      hk = 1;
    } else if (kl == 1 && p[0] == 't') {
      size_t dl = 0;
      if (ht || b64D(oi->qr_psk, 16, &dl, val, vl) != XFER_OK || dl != 16) {
        return XFER_ERR_PROTO_MALFORMED;
      }
      ht = 1;
    } else if (kl == 1 && p[0] == 'n') {
      size_t nl = 0;
      if (uDec(oi->device_name, sizeof(oi->device_name), &nl, val, vl) != XFER_OK ||
          !xferPathIsValidUtf8(oi->device_name, nl)) {
        return XFER_ERR_PROTO_MALFORMED;
      }
    }
    if (!amp) {
      break;
    }
    p = amp + 1;
  }
  return (hh && hp && hk && ht) ? XFER_OK : XFER_ERR_PROTO_MALFORMED;
}
