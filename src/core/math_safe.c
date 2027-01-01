#include "math_safe.h"

#include <math.h>
#include <string.h>
XferStatus xferSafeAddSize(size_t *o, size_t a, size_t b) {
  if (!o) {
    return XFER_ERR_INVALID_ARG;
  }
  if (a > SIZE_MAX - b) {
    *o = 0u;
    return XFER_ERR_OVERFLOW;
  }
  *o = a + b;
  return XFER_OK;
}
XferStatus xferSafeSubSize(size_t *o, size_t a, size_t b) {
  if (!o) {
    return XFER_ERR_INVALID_ARG;
  }
  if (b > a) {
    *o = 0u;
    return XFER_ERR_OVERFLOW;
  }
  *o = a - b;
  return XFER_OK;
}
XferStatus xferSafeMulSize(size_t *o, size_t a, size_t b) {
  if (!o) {
    return XFER_ERR_INVALID_ARG;
  }
  if (b && a > SIZE_MAX / b) {
    *o = 0u;
    return XFER_ERR_OVERFLOW;
  }
  *o = a * b;
  return XFER_OK;
}
XferStatus xferSafeAddU32(uint32_t *o, uint32_t a, uint32_t b) {
  if (!o) {
    return XFER_ERR_INVALID_ARG;
  }
  if (a > UINT32_MAX - b) {
    *o = 0u;
    return XFER_ERR_OVERFLOW;
  }
  *o = a + b;
  return XFER_OK;
}
XferStatus xferSafeMulU32(uint32_t *o, uint32_t a, uint32_t b) {
  if (!o) {
    return XFER_ERR_INVALID_ARG;
  }
  if (b && a > UINT32_MAX / b) {
    *o = 0u;
    return XFER_ERR_OVERFLOW;
  }
  *o = a * b;
  return XFER_OK;
}
XferStatus xferSafeAddU64(uint64_t *o, uint64_t a, uint64_t b) {
  if (!o) {
    return XFER_ERR_INVALID_ARG;
  }
  if (a > UINT64_MAX - b) {
    *o = 0u;
    return XFER_ERR_OVERFLOW;
  }
  *o = a + b;
  return XFER_OK;
}
XferStatus xferSafeMulU64(uint64_t *o, uint64_t a, uint64_t b) {
  if (!o) {
    return XFER_ERR_INVALID_ARG;
  }
  if (b && a > UINT64_MAX / b) {
    *o = 0u;
    return XFER_ERR_OVERFLOW;
  }
  *o = a * b;
  return XFER_OK;
}
bool xferIsPow2Size(size_t x) {
  return x && ((x & (x - 1u)) == 0u);
}
bool xferIsPow2U32(uint32_t x) {
  return x && ((x & (x - 1u)) == 0u);
}
uint32_t xferNextPow2U32(uint32_t x) {
  if (x <= 1u) {
    return 1u;
  }
  if (x > (1u << 31)) {
    return 0u;
  }
  x--;
  x |= x >> 1;
  x |= x >> 2;
  x |= x >> 4;
  x |= x >> 8;
  x |= x >> 16;
  return x + 1u;
}
XferStatus xferAlignUpSize(size_t *o, size_t x, size_t a) {
  size_t b = 0u;
  if (!o || !xferIsPow2Size(a)) {
    return XFER_ERR_INVALID_ARG;
  }
  if (xferSafeAddSize(&b, x, a - 1u) != XFER_OK) {
    *o = 0u;
    return XFER_ERR_OVERFLOW;
  }
  *o = b & ~(a - 1u);
  return XFER_OK;
}
XferStatus xferAlignDownSize(size_t *o, size_t x, size_t a) {
  if (!o || !xferIsPow2Size(a)) {
    return XFER_ERR_INVALID_ARG;
  }
  *o = x & ~(a - 1u);
  return XFER_OK;
}
XferStatus xferCeilDivU64(uint64_t *o, uint64_t n, uint64_t d) {
  if (!o || !d) {
    return XFER_ERR_INVALID_ARG;
  }
  *o = (n / d) + ((n % d) != 0u ? 1u : 0u);
  return XFER_OK;
}
uint32_t xferClampU32(uint32_t v, uint32_t lo, uint32_t hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}
size_t xferClampSize(size_t v, size_t lo, size_t hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}
static void addHist(uint32_t h[256], const uint8_t *d, size_t n) {
  size_t i;
  for (i = 0u; i < n; ++i) {
    h[d[i]]++;
  }
}
static double calcEnt(const uint32_t h[256], size_t tot) {
  double r = 0.0, inv;
  size_t i;
  if (!tot) {
    return 0.0;
  }
  inv = 1.0 / (double)tot;
  for (i = 0u; i < 256u; ++i) {
    if (h[i]) {
      double p = (double)h[i] * inv;
      r -= p * log2(p);
    }
  }
  return r;
}
XferStatus xferMathEntropy(double *o, const uint8_t *d, size_t n) {
  uint32_t h[256];
  if (!o || (!d && n)) {
    return XFER_ERR_INVALID_ARG;
  }
  if (!n) {
    *o = 0.0;
    return XFER_OK;
  }
  memset(h, 0, sizeof(h));
  addHist(h, d, n);
  *o = calcEnt(h, n);
  return XFER_OK;
}
bool xferMathShouldCompress(const uint8_t *d, size_t n, double th) {
  uint32_t h[256];
  size_t tot;
  if (!d || n < 256u) {
    return false;
  }
  memset(h, 0, sizeof(h));
  if (n <= 65536u) {
    addHist(h, d, n);
    tot = n;
  } else {
    addHist(h, d, 24576u);
    addHist(h, d + (n / 2u) - 12288u, 24576u);
    addHist(h, d + n - 16384u, 16384u);
    tot = 65536u;
  }

  return calcEnt(h, tot) < th;
}
