#ifndef XFER_INTERNAL_POOL_WAITER_H
#define XFER_INTERNAL_POOL_WAITER_H
#include "pal.h"
#include "pool.h"
typedef struct XferPoolWaiter XferPoolWaiter;
XferStatus xferPoolWaiterCreate(XferPoolWaiter **o, XferPool *p);
void xferPoolWaiterDestroy(XferPoolWaiter *pw);
XferStatus xferPoolWaiterAcquire(XferPoolWaiter *pw, XferBlock *ob, XferLane l, XferPalCancel *c);
XferStatus xferPoolWaiterRelease(XferPoolWaiter *pw, XferBlock *b);
void xferPoolWaiterWakeAll(XferPoolWaiter *pw);
#endif
