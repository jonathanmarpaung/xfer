#include "path_safe.h"

#include <string.h>
bool xferPathIsValidUtf8(const char *str, size_t len) {
  const uint8_t *s = (const uint8_t *)str;
  size_t i = 0u;
  if (!len) {
    return true;
  }
  if (!s) {
    return false;
  }
  while (i < len) {
    uint8_t c = s[i];
    if (c <= 0x7Fu) {
      i++;
    } else if (c >= 0xC2u && c <= 0xDFu) {
      if (i + 1 >= len || (s[i + 1] & 0xC0u) != 0x80u) {
        return false;
      }
      i += 2;
    } else if (c == 0xE0u) {
      if (i + 2 >= len || s[i + 1] < 0xA0u || s[i + 1] > 0xBFu || (s[i + 2] & 0xC0u) != 0x80u) {
        return false;
      }
      i += 3;
    } else if ((c >= 0xE1u && c <= 0xECu) || (c >= 0xEEu && c <= 0xEFu)) {
      if (i + 2 >= len || (s[i + 1] & 0xC0u) != 0x80u || (s[i + 2] & 0xC0u) != 0x80u) {
        return false;
      }
      i += 3;
    } else if (c == 0xEDu) {
      if (i + 2 >= len || s[i + 1] < 0x80u || s[i + 1] > 0x9Fu || (s[i + 2] & 0xC0u) != 0x80u) {
        return false;
      }
      i += 3;
    } else if (c == 0xF0u) {
      if (i + 3 >= len || s[i + 1] < 0x90u || s[i + 1] > 0xBFu || (s[i + 2] & 0xC0u) != 0x80u ||
          (s[i + 3] & 0xC0u) != 0x80u) {
        return false;
      }
      i += 4;
    } else if (c >= 0xF1u && c <= 0xF3u) {
      if (i + 3 >= len || (s[i + 1] & 0xC0u) != 0x80u || (s[i + 2] & 0xC0u) != 0x80u ||
          (s[i + 3] & 0xC0u) != 0x80u) {
        return false;
      }
      i += 4;
    } else if (c == 0xF4u) {
      if (i + 3 >= len || s[i + 1] < 0x80u || s[i + 1] > 0x8Fu || (s[i + 2] & 0xC0u) != 0x80u ||
          (s[i + 3] & 0xC0u) != 0x80u) {
        return false;
      }
      i += 4;
    } else {
      return false;
    }
  }
  return true;
}
bool xferPathHasNoControl(const char *str, size_t len) {
  const uint8_t *s = (const uint8_t *)str;
  size_t i;
  for (i = 0; i < len; ++i) {
    if (s[i] <= 0x1Fu || s[i] == 0x7Fu) {
      return false;
    }
  }
  return true;
}
static char toLo(char c) {
  return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
}
bool xferPathEqNoCaseAscii(const char *a, size_t al, const char *b, size_t bl) {
  size_t i;
  if (al != bl) {
    return false;
  }
  for (i = 0; i < al; ++i) {
    if (toLo(a[i]) != toLo(b[i])) {
      return false;
    }
  }
  return true;
}
static bool isWinRes(const char *s, size_t l) {
  static const char *const k[] = {"con",  "prn",  "aux",  "nul",  "com1", "com2", "com3", "com4",
                                  "com5", "com6", "com7", "com8", "com9", "lpt1", "lpt2", "lpt3",
                                  "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9"};
  size_t st = 0, i;
  while (st < l && s[st] != '.') {
    st++;
  }
  for (i = 0; i < 22; ++i) {
    if (xferPathEqNoCaseAscii(s, st, k[i], strlen(k[i]))) {
      return true;
    }
  }
  return false;
}
static bool isWinIll(uint8_t c) {
  return c == '<' || c == '>' || c == ':' || c == '"' || c == '|' || c == '?' || c == '*';
}
static size_t trimUtf8(const char *s, size_t ml) {
  while (ml && (((uint8_t)s[ml]) & 0xC0u) == 0x80u) {
    ml--;
  }
  return ml;
}

XferStatus xferPathSanitizeSegment(size_t *ow, char *ob, size_t oc, const char *in, size_t il,
                                   uint32_t fl, bool *om) {
  char tmp[257];
  size_t i, len;
  bool mod = false, iw = (fl & XFER_PATH_WINDOWS) != 0u;
  if (!ob || !oc || !in) {
    return XFER_ERR_INVALID_ARG;
  }
  if (!il || il > 255u || (il == 1u && in[0] == '.') ||
      (il == 2u && in[0] == '.' && in[1] == '.')) {
    return XFER_ERR_PATH_UNSAFE;
  }
  for (i = 0; i < il; ++i) {
    if (!in[i] || in[i] == '/' || in[i] == '\\') {
      return XFER_ERR_PATH_UNSAFE;
    }
  }
  if (!xferPathIsValidUtf8(in, il)) {
    return XFER_ERR_PATH_UNSAFE;
  }
  for (i = 0; i < il; ++i) {
    uint8_t c = (uint8_t)in[i];
    if (c <= 0x1Fu || c == 0x7Fu || (iw && isWinIll(c))) {
      tmp[i] = '_';
      mod = true;
    } else {
      tmp[i] = (char)c;
    }
  }
  len = il;
  if (iw) {
    size_t t = len;
    while (t && (tmp[t - 1] == '.' || tmp[t - 1] == ' ')) {
      tmp[--t] = '_';
      mod = true;
    }
    if (isWinRes(tmp, len)) {
      if (len >= 255u) {
        len = trimUtf8(tmp, 254u);
      }
      memmove(tmp + 1, tmp, len);
      tmp[0] = '_';
      len++;
      mod = true;
    }
  }
  if ((len == 1u && tmp[0] == '.') || (len == 2u && tmp[0] == '.' && tmp[1] == '.')) {
    return XFER_ERR_PATH_UNSAFE;
  }
  if (len + 1u > oc) {
    return XFER_ERR_BUFFER_TOO_SMALL;
  }
  memcpy(ob, tmp, len);
  ob[len] = '\0';
  if (ow) {
    *ow = len;
  }
  if (om) {
    *om = mod;
  }
  return XFER_OK;
}
XferStatus xferPathWithSuffix(size_t *ow, char *ob, size_t oc, const char *nm, size_t nl,
                              const char *suf, size_t mb) {
  size_t sl, dp = nl, i, st, ex, tot;
  if (!ob || !nm || !suf || !mb) {
    return XFER_ERR_INVALID_ARG;
  }
  sl = strlen(suf);
  if (sl >= mb) {
    return XFER_ERR_INVALID_ARG;
  }
  for (i = nl; i > 0; --i) {
    if (nm[i - 1] == '.') {
      if (i - 1 > 0) {
        dp = i - 1;
      }
      break;
    }
  }
  st = dp;
  ex = nl - dp;
  if (ex > 32u) {
    st = nl;
    ex = 0u;
  }
  if (st + sl + ex > mb) {
    size_t av = mb - sl - ex;
    st = av < nl ? trimUtf8(nm, av) : nl;
  }
  tot = st + sl + ex;
  if (tot + 1u > oc) {
    return XFER_ERR_BUFFER_TOO_SMALL;
  }
  if (st) {
    memcpy(ob, nm, st);
  }
  memcpy(ob + st, suf, sl);
  if (ex) {
    memcpy(ob + st + sl, nm + dp, ex);
  }
  ob[tot] = '\0';
  if (ow) {
    *ow = tot;
  }
  return XFER_OK;
}
