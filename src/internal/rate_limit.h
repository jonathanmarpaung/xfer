#ifndef XFER_INTERNAL_RATE_LIMIT_H
#define XFER_INTERNAL_RATE_LIMIT_H
#include "pal.h"

#include "xfer/status.h"

#include <stdint.h>
typedef struct XferRateLimiter XferRateLimiter;
XferStatus xferRateCreate(XferRateLimiter **o, uint64_t bps);
void xferRateDestroy(XferRateLimiter *rl);
void xferRateSet(XferRateLimiter *rl, uint64_t bps);
uint64_t xferRateGet(const XferRateLimiter *rl);
XferStatus xferRateConsume(XferRateLimiter *rl, uint64_t bytes, XferPalCancel *cancel);
void xferRateWakeAll(XferRateLimiter *rl);
#endif
