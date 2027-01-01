#include "mem_safe.h"

#include "atomic.h"

#include "xfer/xfer.h"

#include <string.h>
void xferMemZeroSecure(void *p, size_t n) {
  volatile uint8_t *v = p;
  size_t i;
  if (!v || !n) {
    return;
  }
  for (i = 0u; i < n; ++i) {
    v[i] = 0u;
  }
  xferAtomicThreadFence(XFER_MO_SEQ_CST);
}
XFER_API void xferSecureZero(void *p, size_t n) {
  xferMemZeroSecure(p, n);
}
bool xferMemIsAllZero(const void *p, size_t n) {
  const uint8_t *b = p;
  size_t i = 0u;
  if (!b) {
    return n == 0u;
  }
  while (i + 8u <= n) {
    uint64_t w = 0u;
    memcpy(&w, b + i, 8u);
    if (w) {
      return false;
    }
    i += 8u;
  }
  while (i < n) {
    if (b[i++]) {
      return false;
    }
  }
  return true;
}
bool xferMemEqualConst(const void *a, const void *b, size_t n) {
  const uint8_t *pa = a, *pb = b;
  uint8_t d = 0u;
  size_t i;
  if (!n) {
    return true;
  }
  if (!pa || !pb) {
    return false;
  }
  for (i = 0u; i < n; ++i) {
    d |= (uint8_t)(pa[i] ^ pb[i]);
  }
  return d == 0u;
}
XferStatus xferStrCopy(char *od, size_t cap, const char *is, size_t *ow) {
  size_t sl;
  if (!od || !cap || !is) {
    return XFER_ERR_INVALID_ARG;
  }
  sl = strlen(is);
  if (sl >= cap) {
    memcpy(od, is, cap - 1u);
    od[cap - 1u] = '\0';
    if (ow) {
      *ow = cap - 1u;
    }
    return XFER_ERR_BUFFER_TOO_SMALL;
  }
  memcpy(od, is, sl + 1u);
  if (ow) {
    *ow = sl;
  }
  return XFER_OK;
}
