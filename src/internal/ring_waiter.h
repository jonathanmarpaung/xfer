#ifndef XFER_INTERNAL_RING_WAITER_H
#define XFER_INTERNAL_RING_WAITER_H
#include "pal.h"
#include "spsc_ring.h"
typedef struct XferRingWaiter XferRingWaiter;
XferStatus xferRingWaiterCreate(XferRingWaiter **o, XferSpscRing *r);
void xferRingWaiterDestroy(XferRingWaiter *rw);
XferStatus xferRingWaiterPush(XferRingWaiter *rw, const void *e, XferPalCancel *c);
XferStatus xferRingWaiterPop(XferRingWaiter *rw, void *oe, XferPalCancel *c);
void xferRingWaiterWakeAll(XferRingWaiter *rw);
#endif
