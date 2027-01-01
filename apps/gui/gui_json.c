#include "gui_json.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
void guiJsonInit(GuiJsonBuf *jb, char *b, size_t c) {
  jb->buf = b;
  jb->cap = c;
  jb->len = 0;
  jb->overflow = false;
  if (c) {
    b[0] = '\0';
  }
}
static void pCh(GuiJsonBuf *jb, char c) {
  if (jb->len + 1 >= jb->cap) {
    jb->overflow = true;
    return;
  }
  jb->buf[jb->len++] = c;
  jb->buf[jb->len] = '\0';
}
void guiJsonRaw(GuiJsonBuf *jb, const char *s) {
  size_t i = 0;
  if (s) {
    while (s[i]) {
      pCh(jb, s[i++]);
    }
  }
}
void guiJsonStr(GuiJsonBuf *jb, const char *s) {
  const uint8_t *p = (const uint8_t *)s;
  size_t i = 0;
  pCh(jb, '"');
  if (p) {
    while (p[i]) {
      uint8_t c = p[i];
      if (c == '"') {
        guiJsonRaw(jb, "\\\"");
        i++;
      } else if (c == '\\') {
        guiJsonRaw(jb, "\\\\");
        i++;
      } else if (c == '<') {
        guiJsonRaw(jb, "\\u003c");
        i++;
      } else if (c == '>') {
        guiJsonRaw(jb, "\\u003e");
        i++;
      } else if (c == '&') {
        guiJsonRaw(jb, "\\u0026");
        i++;
      } else if (c == '\b') {
        guiJsonRaw(jb, "\\b");
        i++;
      } else if (c == '\f') {
        guiJsonRaw(jb, "\\f");
        i++;
      } else if (c == '\n') {
        guiJsonRaw(jb, "\\n");
        i++;
      } else if (c == '\r') {
        guiJsonRaw(jb, "\\r");
        i++;
      } else if (c == '\t') {
        guiJsonRaw(jb, "\\t");
        i++;
      } else if (c <= 0x1Fu || c == 0x7Fu) {
        char e[8];
        (void)snprintf(e, 8, "\\u%04x", (unsigned)c);
        guiJsonRaw(jb, e);
        i++;
      } else if (c == 0xE2u && p[i + 1] == 0x80u && (p[i + 2] == 0xA8u || p[i + 2] == 0xA9u)) {
        guiJsonRaw(jb, p[i + 2] == 0xA8u ? "\\u2028" : "\\u2029");
        i += 3;
      } else {
        pCh(jb, (char)c);
        i++;
      }
    }
  }
  pCh(jb, '"');
}
void guiJsonU64(GuiJsonBuf *jb, uint64_t v) {
  char t[32];
  (void)snprintf(t, 32, "%llu", (unsigned long long)v);
  guiJsonRaw(jb, t);
}
void guiJsonI64(GuiJsonBuf *jb, int64_t v) {
  char t[32];
  (void)snprintf(t, 32, "%lld", (long long)v);
  guiJsonRaw(jb, t);
}
void guiJsonBool(GuiJsonBuf *jb, bool v) {
  guiJsonRaw(jb, v ? "true" : "false");
}
bool guiJsonCheckDepth(const char *j, size_t md) {
  size_t d = 0, i = 0;
  bool ins = false;
  if (!j) {
    return false;
  }
  while (j[i]) {
    char c = j[i++];
    if (ins) {
      if (c == '\\' && j[i]) {
        i++;
      } else if (c == '"') {
        ins = false;
      }
    } else {
      if (c == '"') {
        ins = true;
      } else if (c == '{' || c == '[') {
        if (++d > md) {
          return false;
        }
      } else if (c == '}' || c == ']') {
        if (!d--) {
          return false;
        }
      }
    }
  }

  return !ins && !d;
}
static const char *fVal(const char *j, const char *k) {
  const char *p = j;
  size_t kl, d = 0;
  if (!j || !k) {
    return NULL;
  }
  kl = strlen(k);
  while (*p) {
    if (*p == '"') {
      const char *ks = p + 1;
      size_t len = 0;
      bool esc = false;
      p++;
      while (*p && (*p != '"' || esc)) {
        esc = (!esc && *p == '\\');
        p++;
        len++;
      }
      if (*p != '"') {
        return NULL;
      }
      p++;
      if ((d == 1 || d == 2) && len == kl && strncmp(ks, k, kl) == 0) {
        const char *q = p;
        while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') {
          q++;
        }
        if (*q == ':') {
          q++;
          while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') {
            q++;
          }
          return q;
        }
      }
      continue;
    }
    if (*p == '{' || *p == '[') {
      d++;
    } else if (*p == '}' || *p == ']') {
      if (d) {
        d--;
      }
    }
    p++;
  }
  return NULL;
}
bool guiJsonGetStr(const char *j, const char *k, char *o, size_t c) {
  const char *p = fVal(j, k);
  size_t n = 0;
  if (!p || *p != '"' || !o || !c) {
    return false;
  }
  p++;
  while (*p && *p != '"') {
    char ch = *p++;
    if (ch == '\\') {
      char e = *p++;
      if (!e) {
        return false;
      }
      ch = e == 'n' ? '\n' : e == 'r' ? '\r' : e == 't' ? '\t' : e;
    }
    if (n + 1 < c) {
      o[n++] = ch;
    }
  }
  if (*p != '"') {
    return false;
  }
  o[n] = '\0';
  return true;
}
bool guiJsonGetU64(const char *j, const char *k, uint64_t *o) {
  const char *p = fVal(j, k);
  char *e = NULL;
  unsigned long long v;
  if (!p || !o || *p < '0' || *p > '9') {
    return false;
  }
  v = strtoull(p, &e, 10);
  if (e == p) {
    return false;
  }
  *o = (uint64_t)v;
  return true;
}
bool guiJsonGetBool(const char *j, const char *k, bool *o) {
  const char *p = fVal(j, k);
  if (!p || !o) {
    return false;
  }
  if (!strncmp(p, "true", 4)) {
    *o = true;
    return true;
  }
  if (!strncmp(p, "false", 5)) {
    *o = false;
    return true;
  }
  return false;
}
