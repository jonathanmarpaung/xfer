#include "ring_waiter.h"

#include "atomic.h"

#include <stdlib.h>
struct XferRingWaiter {
  XferSpscRing *r;
  XferPalMutex *m;
  XferPalCond *nf, *ne;
  XferAtomicU32 wp, wo;
};
XferStatus xferRingWaiterCreate(XferRingWaiter **o, XferSpscRing *r) {
  XferRingWaiter *w = calloc(1, sizeof(*w));
  if (!w) {
    return XFER_ERR_NOMEM;
  }
  w->r = r;
  if (xferPalMutexCreate(&w->m) != XFER_OK || xferPalCondCreate(&w->nf) != XFER_OK ||
      xferPalCondCreate(&w->ne) != XFER_OK) {
    xferRingWaiterDestroy(w);
    return XFER_ERR_SYS_THREAD;
  }
  *o = w;
  return XFER_OK;
}
void xferRingWaiterDestroy(XferRingWaiter *w) {
  if (w) {
    xferPalCondDestroy(w->nf);
    xferPalCondDestroy(w->ne);
    xferPalMutexDestroy(w->m);
    free(w);
  }
}
XferStatus xferRingWaiterPush(XferRingWaiter *w, const void *e, XferPalCancel *c) {
  XferStatus st;
  if (xferPalCancelIsTriggered(c)) {
    return XFER_ERR_CANCELLED;
  }
  if ((st = xferRingPush(w->r, e)) == XFER_OK) {
    if (xferAtomicLoadU32(&w->wo, XFER_MO_ACQUIRE)) {
      xferPalMutexLock(w->m);
      xferPalCondSignal(w->ne);
      xferPalMutexUnlock(w->m);
    }
    return XFER_OK;
  }
  if (st != XFER_ERR_WOULD_BLOCK) {
    return st;
  }
  xferPalMutexLock(w->m);
  (void)xferAtomicFetchAddU32(&w->wp, 1u, XFER_MO_ACQ_REL);
  for (;;) {
    if (xferPalCancelIsTriggered(c)) {
      st = XFER_ERR_CANCELLED;
      break;
    }
    st = xferRingPush(w->r, e);
    if (st == XFER_OK) {
      xferPalCondSignal(w->ne);
      break;
    }
    if (st != XFER_ERR_WOULD_BLOCK) {
      break;
    }
    (void)xferPalCondWaitTimeout(w->nf, w->m, 50u);
  }
  (void)xferAtomicFetchSubU32(&w->wp, 1u, XFER_MO_RELEASE);
  xferPalMutexUnlock(w->m);
  return st;
}
XferStatus xferRingWaiterPop(XferRingWaiter *w, void *oe, XferPalCancel *c) {
  XferStatus st;
  if (xferPalCancelIsTriggered(c)) {
    return XFER_ERR_CANCELLED;
  }
  if ((st = xferRingPop(w->r, oe)) == XFER_OK) {
    if (xferAtomicLoadU32(&w->wp, XFER_MO_ACQUIRE)) {
      xferPalMutexLock(w->m);
      xferPalCondSignal(w->nf);
      xferPalMutexUnlock(w->m);
    }
    return XFER_OK;
  }
  if (st != XFER_ERR_WOULD_BLOCK) {
    return st;
  }
  xferPalMutexLock(w->m);
  (void)xferAtomicFetchAddU32(&w->wo, 1u, XFER_MO_ACQ_REL);
  for (;;) {
    if (xferPalCancelIsTriggered(c)) {
      st = XFER_ERR_CANCELLED;
      break;
    }
    st = xferRingPop(w->r, oe);
    if (st == XFER_OK) {
      xferPalCondSignal(w->nf);
      break;
    }
    if (st != XFER_ERR_WOULD_BLOCK) {
      break;
    }
    (void)xferPalCondWaitTimeout(w->ne, w->m, 50u);
  }
  (void)xferAtomicFetchSubU32(&w->wo, 1u, XFER_MO_RELEASE);
  xferPalMutexUnlock(w->m);
  return st;
}
void xferRingWaiterWakeAll(XferRingWaiter *w) {
  if (w) {
    xferPalMutexLock(w->m);
    xferPalCondBroadcast(w->nf);
    xferPalCondBroadcast(w->ne);
    xferPalMutexUnlock(w->m);
  }
}
