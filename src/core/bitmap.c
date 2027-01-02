#include "bitmap.h"

#include <stdlib.h>
#include <string.h>
struct XferBitmap {
  uint32_t bc;
  size_t wc;
  uint64_t *w;
};
static void maskT(XferBitmap *b) {
  uint32_t r = b->bc & 63u;
  if (b->wc && r) {
    b->w[b->wc - 1u] &= (UINT64_C(1) << r) - 1u;
  }
}
static uint32_t pop64(uint64_t x) {
  x -= (x >> 1) & UINT64_C(0x5555555555555555);
  x = (x & UINT64_C(0x3333333333333333)) + ((x >> 2) & UINT64_C(0x3333333333333333));
  return (
    uint32_t)((((x + (x >> 4)) & UINT64_C(0x0F0F0F0F0F0F0F0F)) * UINT64_C(0x0101010101010101)) >>
              56);
}
XferStatus xferBitmapCreate(XferBitmap **o, uint32_t bc) {
  XferBitmap *b;
  size_t wc = ((size_t)bc + 63u) / 64u;
  if (!o) {
    return XFER_ERR_INVALID_ARG;
  }
  *o = NULL;
  b = calloc(1u, sizeof(XferBitmap));
  if (!b) {
    return XFER_ERR_NOMEM;
  }
  if (wc && !(b->w = calloc(wc, 8u))) {
    free(b);
    return XFER_ERR_NOMEM;
  }
  b->bc = bc;
  b->wc = wc;
  *o = b;
  return XFER_OK;
}
void xferBitmapDestroy(XferBitmap *b) {
  if (b) {
    free(b->w);
    free(b);
  }
}
uint32_t xferBitmapBitCount(const XferBitmap *b) {
  return b ? b->bc : 0u;
}
size_t xferBitmapByteSize(const XferBitmap *b) {
  return b ? (((size_t)b->bc + 7u) / 8u) : 0u;
}
bool xferBitmapGet(const XferBitmap *b, uint32_t i) {
  return b && i < b->bc && ((b->w[i >> 6] >> (i & 63u)) & 1u) != 0u;
}
bool xferBitmapSet(XferBitmap *b, uint32_t i) {
  uint64_t m;
  bool p;
  if (!b || i >= b->bc) {
    return false;
  }
  m = UINT64_C(1) << (i & 63u);
  p = (b->w[i >> 6] & m) != 0u;
  b->w[i >> 6] |= m;
  return p;
}
bool xferBitmapClear(XferBitmap *b, uint32_t i) {
  uint64_t m;
  bool p;
  if (!b || i >= b->bc) {
    return false;
  }
  m = UINT64_C(1) << (i & 63u);
  p = (b->w[i >> 6] & m) != 0u;
  b->w[i >> 6] &= ~m;
  return p;
}
void xferBitmapClearAll(XferBitmap *b) {
  if (b && b->wc) {
    memset(b->w, 0, b->wc * 8u);
  }
}
void xferBitmapSetAll(XferBitmap *b) {
  if (b && b->wc) {
    memset(b->w, 0xFF, b->wc * 8u);
    maskT(b);
  }
}
uint32_t xferBitmapCountSet(const XferBitmap *b) {
  uint32_t t = 0u;
  size_t i;
  if (!b) {
    return 0u;
  }
  for (i = 0u; i < b->wc; ++i) {
    t += pop64(b->w[i]);
  }
  return t;
}
bool xferBitmapFindFirstClear(const XferBitmap *b, uint32_t *oi) {
  size_t i;
  if (!b || !oi) {
    return false;
  }
  for (i = 0u; i < b->wc; ++i) {
    if (b->w[i] != UINT64_MAX) {
      uint64_t inv = ~b->w[i];
      uint32_t bit = 0u;
      while (!(inv & 1u)) {
        inv >>= 1;
        bit++;
      }
      if ((uint32_t)(i * 64u) + bit < b->bc) {
        *oi = (uint32_t)(i * 64u) + bit;
        return true;
      }
    }
  }
  return false;
}
XferStatus xferBitmapSerializeSlice(const XferBitmap *b, uint32_t bo, uint32_t bl, uint8_t *ob,
                                    size_t cap, size_t *ow) {
  size_t by, i;
  if (!b || (bo & 7u) || bo > b->bc || bl > b->bc - bo) {
    return XFER_ERR_INVALID_ARG;
  }
  by = ((size_t)bl + 7u) / 8u;
  if (by > cap || (by && !ob)) {
    return XFER_ERR_BUFFER_TOO_SMALL;
  }
  for (i = 0u; i < by; ++i) {
    uint32_t bs = bo + (uint32_t)(i * 8u);
    uint8_t v = (uint8_t)((b->w[bs >> 6] >> (bs & 63u)) & 0xFFu);
    if ((i + 1u) * 8u > bl) {
      v &= (uint8_t)((1u << (bl & 7u)) - 1u);
    }
    ob[i] = v;
  }
  if (ow) {
    *ow = by;
  }
  return XFER_OK;
}
XferStatus xferBitmapDeserializeSlice(XferBitmap *b, uint32_t bo, uint32_t bl, const uint8_t *ib,
                                      size_t il) {
  size_t by, i;
  if (!b || (bo & 7u) || bo > b->bc || bl > b->bc - bo) {
    return XFER_ERR_INVALID_ARG;
  }
  by = ((size_t)bl + 7u) / 8u;
  if (il != by || (by && !ib)) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  for (i = 0u; i < by; ++i) {
    uint32_t bs = bo + (uint32_t)(i * 8u), sh = bs & 63u;
    uint8_t v = ib[i];
    if ((i + 1u) * 8u > bl) {
      v &= (uint8_t)((1u << (bl & 7u)) - 1u);
    }
    b->w[bs >> 6] &= ~(UINT64_C(0xFF) << sh);
    b->w[bs >> 6] |= (uint64_t)v << sh;
  }
  maskT(b);
  return XFER_OK;
}
XferStatus xferBitmapSerialize(const XferBitmap *b, uint8_t *ob, size_t cap, size_t *ow) {
  return b ? xferBitmapSerializeSlice(b, 0u, b->bc, ob, cap, ow) : XFER_ERR_INVALID_ARG;
}
XferStatus xferBitmapDeserialize(XferBitmap *b, const uint8_t *ib, size_t il) {
  return b ? xferBitmapDeserializeSlice(b, 0u, b->bc, ib, il) : XFER_ERR_INVALID_ARG;
}
