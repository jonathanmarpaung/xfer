#ifndef XFER_INTERNAL_LOG_RING_H
#define XFER_INTERNAL_LOG_RING_H
#include "xfer/status.h"
#include "xfer/types.h"

#include <stdint.h>
typedef struct XferLogRing XferLogRing;
XferStatus xferLogCreate(XferLogRing **out_ring, uint32_t capacity);
void xferLogDestroy(XferLogRing *ring);
void xferLogPush(XferLogRing *ring, uint64_t timestamp_ns, XferLogLevel level, uint8_t module_id,
                 int32_t status_code, uint64_t arg_u64, const char *msg);
XferStatus xferLogPop(XferLogRing *ring, XferLogEntry *out_entry);
uint64_t xferLogDropped(const XferLogRing *ring);
#endif
