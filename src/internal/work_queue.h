#ifndef XFER_INTERNAL_WORK_QUEUE_H
#define XFER_INTERNAL_WORK_QUEUE_H
#include "bitmap.h"
#include "manifest.h"

#include "xfer/status.h"

#include <stdbool.h>
#include <stdint.h>
typedef struct {
  uint32_t file_id, block_index, global_block_idx;
  uint64_t file_offset;
  uint32_t raw_size;
  bool is_last;
} XferLargeTask;
typedef struct XferWorkQueue XferWorkQueue;
XferStatus xferWorkQueueCreate(XferWorkQueue **o, const XferManifest *m, uint32_t ss, bool ar,
                               const XferBitmap *ld, const XferBitmap *sd);
void xferWorkQueueDestroy(XferWorkQueue *wq);
bool xferWorkQueuePopLarge(XferWorkQueue *wq, XferLargeTask *o);
bool xferWorkQueuePopSmall(XferWorkQueue *wq, uint32_t *o);
uint32_t xferWorkQueueLargeCount(const XferWorkQueue *wq);
uint32_t xferWorkQueueSmallCount(const XferWorkQueue *wq);
#endif
