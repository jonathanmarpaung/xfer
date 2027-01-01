#include "spsc_ring.h"

#include "atomic.h"
#include "compiler.h"
#include "math_safe.h"

#include <stdlib.h>
#include <string.h>
struct XferSpscRing {
  uint32_t cap, mask;
  size_t esz;
  uint8_t *raw, *data;
  uint8_t p0[64];
  XferAtomicU32 head;
  uint32_t ctail;
  uint8_t p1[56];
  XferAtomicU32 tail;
  uint32_t chead;
};
XferStatus xferRingCreate(XferSpscRing **o, uint32_t cap, size_t esz) {
  XferSpscRing *r;
  size_t db = 0u, ab = 0u, aa = 0u;
  if (!o) {
    return XFER_ERR_INVALID_ARG;
  }
  *o = NULL;
  if (!xferIsPow2U32(cap) || cap > (1u << 20) || !esz || esz > 4096u) {
    return XFER_ERR_INVALID_ARG;
  }
  if (xferSafeMulSize(&db, cap, esz) != XFER_OK || xferSafeAddSize(&ab, db, 63u) != XFER_OK) {
    return XFER_ERR_OVERFLOW;
  }
  r = calloc(1u, sizeof(XferSpscRing));
  if (!r) {
    return XFER_ERR_NOMEM;
  }
  r->raw = malloc(ab);
  if (!r->raw) {
    free(r);
    return XFER_ERR_NOMEM;
  }
  if (xferAlignUpSize(&aa, (size_t)(uintptr_t)r->raw, 64u) != XFER_OK) {
    free(r->raw);
    free(r);
    return XFER_ERR_OVERFLOW;
  }
  r->cap = cap;
  r->mask = cap - 1u;
  r->esz = esz;
  r->data = (uint8_t *)(uintptr_t)aa;
  *o = r;
  return XFER_OK;
}
void xferRingDestroy(XferSpscRing *r) {
  if (r) {
    free(r->raw);
    free(r);
  }
}
XferStatus xferRingPush(XferSpscRing *r, const void *el) {
  uint32_t h;
  if (!r || !el) {
    return XFER_ERR_INVALID_ARG;
  }
  h = xferAtomicLoadU32(&r->head, XFER_MO_RELAXED);
  if ((uint32_t)(h - r->ctail) == r->cap) {
    r->ctail = xferAtomicLoadU32(&r->tail, XFER_MO_ACQUIRE);
    if ((uint32_t)(h - r->ctail) == r->cap) {
      return XFER_ERR_WOULD_BLOCK;
    }
  }
  memcpy(r->data + (size_t)(h & r->mask) * r->esz, el, r->esz);
  xferAtomicStoreU32(&r->head, h + 1u, XFER_MO_RELEASE);
  return XFER_OK;
}
XferStatus xferRingPop(XferSpscRing *r, void *oe) {
  uint32_t t;
  if (!r || !oe) {
    return XFER_ERR_INVALID_ARG;
  }
  t = xferAtomicLoadU32(&r->tail, XFER_MO_RELAXED);
  if (t == r->chead) {
    r->chead = xferAtomicLoadU32(&r->head, XFER_MO_ACQUIRE);
    if (t == r->chead) {
      return XFER_ERR_WOULD_BLOCK;
    }
  }
  memcpy(oe, r->data + (size_t)(t & r->mask) * r->esz, r->esz);
  xferAtomicStoreU32(&r->tail, t + 1u, XFER_MO_RELEASE);
  return XFER_OK;
}
uint32_t xferRingCountApprox(const XferSpscRing *r) {
  return r ? (uint32_t)(xferAtomicLoadU32(&r->head, XFER_MO_ACQUIRE) -
                        xferAtomicLoadU32(&r->tail, XFER_MO_ACQUIRE))
           : 0u;
}
uint32_t xferRingCapacity(const XferSpscRing *r) {
  return r ? r->cap : 0u;
}
