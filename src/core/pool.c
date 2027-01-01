#include "pool.h"

#include "assert.h"
#include "atomic.h"
#include "compiler.h"
#include "math_safe.h"

#include <stdlib.h>
#include <string.h>
#define XFER_POOL_EMPTY 0xFFFFFFFFu
typedef struct {
  XferAtomicU32 state;
  XferAtomicU32 next_idx;
  uint32_t generation;
  uint8_t lane;
  uint8_t pad[51];
} XferPoolSlotMeta;
XFER_STATIC_ASSERT(sizeof(XferPoolSlotMeta) == 64u, "XferPoolSlotMeta must be 64 bytes");
struct XferPool {
  uint8_t *raw_base, *aligned_base, *meta_raw;
  XferPoolSlotMeta *meta;
  size_t block_size, stride, total_aligned_bytes;
  uint32_t block_count, large_quota, small_quota;
  uint8_t pad0[64];
  XferAtomicU64 free_head;
  uint8_t pad1[56];
  XferAtomicU32 used_large;
  uint8_t pad2[60];
  XferAtomicU32 used_small;
};
static uint64_t packH(uint32_t t, uint32_t i) {
  return ((uint64_t)t << 32) | i;
}
static uint32_t hTag(uint64_t h) {
  return (uint32_t)(h >> 32);
}
static uint32_t hIdx(uint64_t h) {
  return (uint32_t)(h & 0xFFFFFFFFu);
}

XferStatus xferPoolComputeQuotas(uint32_t n, bool dual, uint32_t *ol, uint32_t *os) {
  if (!ol || !os) {
    return XFER_ERR_INVALID_ARG;
  }
  if (dual) {
    if (n < 4u) {
      return XFER_ERR_INVALID_ARG;
    }
    *os = xferClampU32(n / 2u, 1u, n - 2u);
    *ol = xferClampU32(n - 2u, 2u, n);
  } else {
    if (n < 2u) {
      return XFER_ERR_INVALID_ARG;
    }
    *ol = n;
    *os = n;
  }

  return XFER_OK;
}
XferStatus xferPoolCreate(XferPool **op, size_t bs, size_t bc, uint32_t lq, uint32_t sq) {
  XferPool *p = NULL;
  XferStatus st = XFER_OK;
  size_t str = 0u, tb = 0u, ab = 0u, aa = 0u, mb = 0u, ma = 0u, maa = 0u;
  uint32_t i;
  if (!op) {
    return XFER_ERR_INVALID_ARG;
  }
  *op = NULL;
  if (!xferIsPow2Size(bs) || bs < 64u || bs > (64u * 1024u * 1024u) || !bc || bc > 65536u ||
      lq > bc || sq > bc) {
    return XFER_ERR_INVALID_ARG;
  }
  if (xferAlignUpSize(&str, bs, 4096u) != XFER_OK || xferSafeMulSize(&tb, str, bc) != XFER_OK ||
      xferSafeAddSize(&ab, tb, 4095u) != XFER_OK || xferSafeMulSize(&mb, 64u, bc) != XFER_OK ||
      xferSafeAddSize(&ma, mb, 63u) != XFER_OK) {
    return XFER_ERR_OVERFLOW;
  }
  p = calloc(1u, sizeof(XferPool));
  if (!p) {
    return XFER_ERR_NOMEM;
  }
  p->raw_base = malloc(ab);
  p->meta_raw = calloc(1u, ma);
  if (!p->raw_base || !p->meta_raw) {
    st = XFER_ERR_NOMEM;
    goto cl;
  }
  if ((st = xferAlignUpSize(&aa, (size_t)(uintptr_t)p->raw_base, 4096u)) != XFER_OK ||
      (st = xferAlignUpSize(&maa, (size_t)(uintptr_t)p->meta_raw, 64u)) != XFER_OK) {
    goto cl;
  }
  p->aligned_base = (uint8_t *)(uintptr_t)aa;
  p->meta = (XferPoolSlotMeta *)(uintptr_t)maa;
  p->block_size = bs;
  p->stride = str;
  p->total_aligned_bytes = tb;
  p->block_count = (uint32_t)bc;
  p->large_quota = lq;
  p->small_quota = sq;
  for (i = 0u; i < p->block_count; ++i) {
    xferAtomicStoreU32(&p->meta[i].state, 0u, XFER_MO_RELAXED);
    xferAtomicStoreU32(&p->meta[i].next_idx, (i + 1u < p->block_count) ? (i + 1u) : XFER_POOL_EMPTY,
                       XFER_MO_RELAXED);
    p->meta[i].generation = 1u;
  }
  xferAtomicStoreU64(&p->free_head, packH(1u, 0u), XFER_MO_RELEASE);
  *op = p;
  p = NULL;
cl:
  if (p) {
    free(p->meta_raw);
    free(p->raw_base);
    free(p);
  }
  return st;
}
void xferPoolDestroy(XferPool *p) {
  if (!p) {
    return;
  }
  XFER_ASSERT(xferAtomicLoadU32(&p->used_large, XFER_MO_ACQUIRE) == 0u);
  XFER_ASSERT(xferAtomicLoadU32(&p->used_small, XFER_MO_ACQUIRE) == 0u);
  free(p->meta_raw);
  free(p->raw_base);
  free(p);
}
static bool resQ(XferAtomicU32 *c, uint32_t q) {
  uint32_t cur = xferAtomicLoadU32(c, XFER_MO_RELAXED);
  for (;;) {
    if (cur >= q) {
      return false;
    }
    if (xferAtomicCasWeakU32(c, &cur, cur + 1u, XFER_MO_ACQ_REL, XFER_MO_RELAXED)) {
      return true;
    }
  }
}
XferStatus xferPoolAcquire(XferPool *p, XferBlock *ob, XferLane lane) {
  XferAtomicU32 *c;
  uint32_t q, idx;
  uint64_t h;
  if (!p || !ob) {
    return XFER_ERR_INVALID_ARG;
  }
  memset(ob, 0, sizeof(*ob));
  if (lane == XFER_LANE_LARGE) {
    c = &p->used_large;
    q = p->large_quota;
  } else if (lane == XFER_LANE_SMALL) {
    c = &p->used_small;
    q = p->small_quota;
  } else {
    return XFER_ERR_INVALID_ARG;
  }
  if (!resQ(c, q)) {
    return XFER_ERR_WOULD_BLOCK;
  }
  h = xferAtomicLoadU64(&p->free_head, XFER_MO_ACQUIRE);
  for (;;) {
    uint32_t nx;
    idx = hIdx(h);
    if (idx == XFER_POOL_EMPTY) {
      (void)xferAtomicFetchSubU32(c, 1u, XFER_MO_RELEASE);
      return XFER_ERR_WOULD_BLOCK;
    }
    nx = xferAtomicLoadU32(&p->meta[idx].next_idx, XFER_MO_RELAXED);
    if (xferAtomicCasWeakU64(&p->free_head, &h, packH(hTag(h) + 1u, nx), XFER_MO_ACQ_REL,
                             XFER_MO_ACQUIRE)) {
      break;
    }
  }
  {
    uint32_t prev_st = xferAtomicExchangeU32(&p->meta[idx].state, 1u, XFER_MO_ACQ_REL);
    XFER_ASSERT(prev_st == 0u);
    XFER_UNUSED(prev_st);
  }
  p->meta[idx].lane = (uint8_t)lane;
  ob->data = p->aligned_base + (size_t)idx * p->stride;
  ob->capacity = (uint32_t)p->block_size;
  ob->slot_id = idx;
  ob->generation = p->meta[idx].generation;
  ob->lane = (uint8_t)lane;
  return XFER_OK;
}
XferStatus xferPoolRelease(XferPool *p, XferBlock *b) {
  uint32_t idx;
  uint8_t sl;
  uint64_t h;
  if (!p || !b || !b->data) {
    return XFER_ERR_INVALID_ARG;
  }
  idx = b->slot_id;
  if (idx >= p->block_count || b->data != p->aligned_base + (size_t)idx * p->stride) {
    return XFER_ERR_INVALID_ARG;
  }
  if (xferAtomicExchangeU32(&p->meta[idx].state, 0u, XFER_MO_ACQ_REL) != 1u) {
    return XFER_ERR_INVALID_ARG;
  }
  if (p->meta[idx].generation != b->generation || p->meta[idx].lane != b->lane) {
    return XFER_ERR_INVALID_ARG;
  }
  sl = b->lane;
  p->meta[idx].generation++;
  p->meta[idx].lane = 0u;
  h = xferAtomicLoadU64(&p->free_head, XFER_MO_RELAXED);
  for (;;) {
    xferAtomicStoreU32(&p->meta[idx].next_idx, hIdx(h), XFER_MO_RELAXED);
    if (xferAtomicCasWeakU64(&p->free_head, &h, packH(hTag(h) + 1u, idx), XFER_MO_RELEASE,
                             XFER_MO_RELAXED)) {
      break;
    }
  }
  (void)xferAtomicFetchSubU32(sl == XFER_LANE_LARGE ? &p->used_large : &p->used_small, 1u,
                              XFER_MO_RELEASE);
  memset(b, 0, sizeof(*b));
  return XFER_OK;
}
void xferPoolGetRegion(const XferPool *p, void **ob, size_t *ot) {
  if (p) {
    if (ob) {
      *ob = p->aligned_base;
    }
    if (ot) {
      *ot = p->total_aligned_bytes;
    }
  }
}
void xferPoolGetUsage(const XferPool *p, uint32_t *ol, uint32_t *os, uint32_t *ot) {
  if (p) {
    if (ol) {
      *ol = xferAtomicLoadU32(&p->used_large, XFER_MO_RELAXED);
    }
    if (os) {
      *os = xferAtomicLoadU32(&p->used_small, XFER_MO_RELAXED);
    }
    if (ot) {
      *ot = p->block_count;
    }
  }
}
size_t xferPoolBlockSize(const XferPool *p) {
  return p ? p->block_size : 0u;
}
