#ifndef XFER_INTERNAL_SPSC_RING_H
#define XFER_INTERNAL_SPSC_RING_H
#include "xfer/status.h"

#include <stddef.h>
#include <stdint.h>
typedef struct XferSpscRing XferSpscRing;
XferStatus xferRingCreate(XferSpscRing **out_ring, uint32_t capacity, size_t elem_size);
void xferRingDestroy(XferSpscRing *ring);
XferStatus xferRingPush(XferSpscRing *ring, const void *elem);
XferStatus xferRingPop(XferSpscRing *ring, void *out_elem);
uint32_t xferRingCountApprox(const XferSpscRing *ring);
uint32_t xferRingCapacity(const XferSpscRing *ring);
#endif
