#include "rate_limit.h"

#include "atomic.h"

#include <stdlib.h>
struct XferRateLimiter {
  XferAtomicU64 rate;
  XferPalMutex *mtx;
  XferPalCond *cv;
  double tok;
  uint64_t last;
};
XferStatus xferRateCreate(XferRateLimiter **o, uint64_t bps) {
  XferRateLimiter *r = calloc(1, sizeof(*r));
  if (!r) {
    return XFER_ERR_NOMEM;
  }
  if (xferPalMutexCreate(&r->mtx) != XFER_OK || xferPalCondCreate(&r->cv) != XFER_OK) {
    xferRateDestroy(r);
    return XFER_ERR_SYS_THREAD;
  }
  xferAtomicStoreU64(&r->rate, bps, XFER_MO_RELEASE);
  r->last = xferPalMonoNs();
  r->tok = (double)bps * 0.25;
  *o = r;
  return XFER_OK;
}
void xferRateDestroy(XferRateLimiter *r) {
  if (r) {
    xferPalCondDestroy(r->cv);
    xferPalMutexDestroy(r->mtx);
    free(r);
  }
}
void xferRateSet(XferRateLimiter *r, uint64_t bps) {
  if (!r) {
    return;
  }
  xferPalMutexLock(r->mtx);
  xferAtomicStoreU64(&r->rate, bps, XFER_MO_RELEASE);
  r->tok = (double)bps * 0.25;
  r->last = xferPalMonoNs();
  xferPalCondBroadcast(r->cv);
  xferPalMutexUnlock(r->mtx);
}
uint64_t xferRateGet(const XferRateLimiter *r) {
  return r ? xferAtomicLoadU64(&r->rate, XFER_MO_ACQUIRE) : 0u;
}
void xferRateWakeAll(XferRateLimiter *r) {
  if (r) {
    xferPalMutexLock(r->mtx);
    xferPalCondBroadcast(r->cv);
    xferPalMutexUnlock(r->mtx);
  }
}
XferStatus xferRateConsume(XferRateLimiter *r, uint64_t b, XferPalCancel *c) {
  if (!r || !b || !xferAtomicLoadU64(&r->rate, XFER_MO_ACQUIRE)) {
    return XFER_OK;
  }
  xferPalMutexLock(r->mtx);
  for (;;) {
    uint64_t rt = xferAtomicLoadU64(&r->rate, XFER_MO_ACQUIRE), now;
    double br;
    if (xferPalCancelIsTriggered(c)) {
      xferPalMutexUnlock(r->mtx);
      return XFER_ERR_CANCELLED;
    }
    if (!rt) {
      xferPalMutexUnlock(r->mtx);
      return XFER_OK;
    }
    now = xferPalMonoNs();
    if (now > r->last) {
      r->tok += ((double)(now - r->last) / 1e9) * (double)rt;
      br = (double)rt * 0.5;
      if (br < (double)b) {
        br = (double)b;
      }
      if (r->tok > br) {
        r->tok = br;
      }
      r->last = now;
    }
    if (r->tok >= (double)b) {
      r->tok -= (double)b;
      xferPalMutexUnlock(r->mtx);
      return XFER_OK;
    }
    {
      uint32_t ms = (uint32_t)((((double)b - r->tok) / (double)rt) * 1000.0) + 1u;
      if (ms > 50u) {
        ms = 50u;
      }
      (void)xferPalCondWaitTimeout(r->cv, r->mtx, ms);
    }
  }
}
