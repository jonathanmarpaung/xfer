#include "log_ring.h"

#include "atomic.h"
#include "math_safe.h"
#include "mem_safe.h"

#include <stdlib.h>
#include <string.h>
typedef struct {
  XferAtomicU32 seq;
  XferLogEntry e;
} LSlot;
struct XferLogRing {
  uint32_t cap, mask;
  LSlot *slots;
  uint8_t p0[64];
  XferAtomicU32 enq;
  uint8_t p1[60];
  XferAtomicU32 deq;
  uint8_t p2[60];
  XferAtomicU64 drop;
};
XferStatus xferLogCreate(XferLogRing **o, uint32_t cap) {
  XferLogRing *r;
  uint32_t i;
  if (!o || !xferIsPow2U32(cap) || cap > 65536u) {
    return XFER_ERR_INVALID_ARG;
  }
  *o = NULL;
  r = calloc(1u, sizeof(XferLogRing));
  if (!r) {
    return XFER_ERR_NOMEM;
  }
  if (!(r->slots = calloc(cap, sizeof(LSlot)))) {
    free(r);
    return XFER_ERR_NOMEM;
  }
  for (i = 0u; i < cap; ++i) {
    xferAtomicStoreU32(&r->slots[i].seq, i, XFER_MO_RELAXED);
  }
  r->cap = cap;
  r->mask = cap - 1u;
  *o = r;
  return XFER_OK;
}
void xferLogDestroy(XferLogRing *r) {
  if (r) {
    free(r->slots);
    free(r);
  }
}
void xferLogPush(XferLogRing *r, uint64_t ts, XferLogLevel lv, uint8_t mod, int32_t sc, uint64_t a,
                 const char *msg) {
  LSlot *sl;
  uint32_t pos;
  if (!r) {
    return;
  }
  pos = xferAtomicLoadU32(&r->enq, XFER_MO_RELAXED);
  for (;;) {
    int32_t d;
    sl = &r->slots[pos & r->mask];
    d = (int32_t)(xferAtomicLoadU32(&sl->seq, XFER_MO_ACQUIRE) - pos);
    if (d == 0) {
      if (xferAtomicCasWeakU32(&r->enq, &pos, pos + 1u, XFER_MO_RELAXED, XFER_MO_RELAXED)) {
        break;
      }
    } else if (d < 0) {
      (void)xferAtomicFetchAddU64(&r->drop, 1u, XFER_MO_RELAXED);
      return;
    } else {
      pos = xferAtomicLoadU32(&r->enq, XFER_MO_RELAXED);
    }
  }
  sl->e.timestamp_ns = ts;
  sl->e.level = (uint8_t)lv;
  sl->e.module_id = mod;
  sl->e.status_code = sc;
  sl->e.arg_u64 = a;
  if (msg) {
    (void)xferStrCopy(sl->e.msg, sizeof(sl->e.msg), msg, NULL);
  } else {
    sl->e.msg[0] = '\0';
  }
  xferAtomicStoreU32(&sl->seq, pos + 1u, XFER_MO_RELEASE);
}
XferStatus xferLogPop(XferLogRing *r, XferLogEntry *oe) {
  uint32_t pos;
  LSlot *sl;
  if (!r || !oe) {
    return XFER_ERR_INVALID_ARG;
  }
  pos = xferAtomicLoadU32(&r->deq, XFER_MO_RELAXED);
  sl = &r->slots[pos & r->mask];
  if ((int32_t)(xferAtomicLoadU32(&sl->seq, XFER_MO_ACQUIRE) - (pos + 1u)) != 0) {
    return XFER_ERR_WOULD_BLOCK;
  }
  memcpy(oe, &sl->e, sizeof(*oe));
  xferAtomicStoreU32(&r->deq, pos + 1u, XFER_MO_RELAXED);
  xferAtomicStoreU32(&sl->seq, pos + r->mask + 1u, XFER_MO_RELEASE);
  return XFER_OK;
}
uint64_t xferLogDropped(const XferLogRing *r) {
  return r ? xferAtomicLoadU64(&r->drop, XFER_MO_RELAXED) : 0u;
}
