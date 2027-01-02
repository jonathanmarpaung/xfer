#include "pool_waiter.h"

#include "atomic.h"

#include <stdlib.h>
struct XferPoolWaiter {
  XferPool *p;
  XferPalMutex *m;
  XferPalCond *cl, *cs;
  XferAtomicU32 wl, ws;
};
XferStatus xferPoolWaiterCreate(XferPoolWaiter **o, XferPool *p) {
  XferPoolWaiter *w = calloc(1, sizeof(*w));
  if (!w) {
    return XFER_ERR_NOMEM;
  }
  w->p = p;
  if (xferPalMutexCreate(&w->m) != XFER_OK || xferPalCondCreate(&w->cl) != XFER_OK ||
      xferPalCondCreate(&w->cs) != XFER_OK) {
    xferPoolWaiterDestroy(w);
    return XFER_ERR_SYS_THREAD;
  }
  *o = w;
  return XFER_OK;
}
void xferPoolWaiterDestroy(XferPoolWaiter *w) {
  if (w) {
    xferPalCondDestroy(w->cl);
    xferPalCondDestroy(w->cs);
    xferPalMutexDestroy(w->m);
    free(w);
  }
}
XferStatus xferPoolWaiterAcquire(XferPoolWaiter *w, XferBlock *ob, XferLane l, XferPalCancel *c) {
  XferStatus st;
  XferAtomicU32 *wc;
  XferPalCond *cv;
  if (!w) {
    return XFER_ERR_INVALID_ARG;
  }
  if (xferPalCancelIsTriggered(c)) {
    return XFER_ERR_CANCELLED;
  }
  if ((st = xferPoolAcquire(w->p, ob, l)) != XFER_ERR_WOULD_BLOCK) {
    return st;
  }
  wc = l == XFER_LANE_LARGE ? &w->wl : &w->ws;
  cv = l == XFER_LANE_LARGE ? w->cl : w->cs;
  xferPalMutexLock(w->m);
  (void)xferAtomicFetchAddU32(wc, 1u, XFER_MO_ACQ_REL);
  for (;;) {
    if (xferPalCancelIsTriggered(c)) {
      st = XFER_ERR_CANCELLED;
      break;
    }
    if ((st = xferPoolAcquire(w->p, ob, l)) != XFER_ERR_WOULD_BLOCK) {
      break;
    }
    (void)xferPalCondWaitTimeout(cv, w->m, 50u);
  }
  (void)xferAtomicFetchSubU32(wc, 1u, XFER_MO_RELEASE);
  xferPalMutexUnlock(w->m);
  return st;
}
XferStatus xferPoolWaiterRelease(XferPoolWaiter *w, XferBlock *b) {
  XferStatus st;
  if (!w) {
    return XFER_ERR_INVALID_ARG;
  }
  st = xferPoolRelease(w->p, b);
  if (st != XFER_OK) {
    return st;
  }
  if (xferAtomicLoadU32(&w->wl, XFER_MO_ACQUIRE) || xferAtomicLoadU32(&w->ws, XFER_MO_ACQUIRE)) {
    xferPalMutexLock(w->m);
    xferPalCondSignal(w->cl);
    xferPalCondSignal(w->cs);
    xferPalMutexUnlock(w->m);
  }
  return XFER_OK;
}
void xferPoolWaiterWakeAll(XferPoolWaiter *w) {
  if (w) {
    xferPalMutexLock(w->m);
    xferPalCondBroadcast(w->cl);
    xferPalCondBroadcast(w->cs);
    xferPalMutexUnlock(w->m);
  }
}
