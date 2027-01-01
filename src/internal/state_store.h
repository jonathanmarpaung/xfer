#ifndef XFER_INTERNAL_STATE_STORE_H
#define XFER_INTERNAL_STATE_STORE_H
#include "bitmap.h"

#include "xfer/status.h"

#include <stdbool.h>
#include <stdint.h>
#define XFER_STATE_HDR_SIZE 64u
typedef struct {
  bool clean_shutdown, at_rest_enc;
  uint8_t transfer_key[16];
  uint64_t manifest_xxh3;
  uint32_t slab_size;
  uint64_t checkpoint_seq;
} XferStateMeta;
XferStatus xferStateSave(const char *sp, const char *pd, const XferStateMeta *m,
                         const XferBitmap *lbm, const XferBitmap *sbm);
XferStatus xferStateLoad(const char *sp, const uint8_t ek[16], uint64_t emh, uint32_t ess,
                         XferStateMeta *om, XferBitmap *lbm, XferBitmap *sbm);
#endif
