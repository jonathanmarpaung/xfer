#ifndef XFER_INTERNAL_POOL_H
#define XFER_INTERNAL_POOL_H
#include "xfer/status.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define XFER_POOL_ALIGN_BYTES 4096u
typedef enum { XFER_LANE_LARGE = 1, XFER_LANE_SMALL = 2 } XferLane;
typedef struct {
  uint8_t *data;
  uint32_t capacity;
  uint32_t slot_id;
  uint32_t generation;
  uint8_t lane;
} XferBlock;
typedef struct XferPool XferPool;
XferStatus xferPoolCreate(XferPool **out_pool, size_t block_size, size_t block_count,
                          uint32_t large_quota, uint32_t small_quota);
void xferPoolDestroy(XferPool *pool);
XferStatus xferPoolAcquire(XferPool *pool, XferBlock *out_block, XferLane lane);
XferStatus xferPoolRelease(XferPool *pool, XferBlock *block);
void xferPoolGetRegion(const XferPool *pool, void **out_base, size_t *out_total_bytes);
void xferPoolGetUsage(const XferPool *pool, uint32_t *out_large, uint32_t *out_small,
                      uint32_t *out_total);
size_t xferPoolBlockSize(const XferPool *pool);
XferStatus xferPoolComputeQuotas(uint32_t total_slots, bool dual_lane, uint32_t *out_large_quota,
                                 uint32_t *out_small_quota);
#endif
