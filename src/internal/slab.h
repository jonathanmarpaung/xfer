#ifndef XFER_INTERNAL_SLAB_H
#define XFER_INTERNAL_SLAB_H
#include "codec.h"

#include "xfer/status.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct {
  uint8_t slab_type;
  uint16_t channel_id;
  uint32_t file_id, block_index, raw_size;
  uint64_t slab_seq, file_offset;
  bool is_last_chunk;
} XferSlabDesc;
typedef struct {
  bool enable_lz4, allow_zero_block, skip_hash, aead_protected;
  double entropy_threshold;
} XferSlabPrepOpts;
XferStatus xferSlabPrepareSend(XferSlabHeader *oh, uint8_t **owp, const XferSlabDesc *d,
                               uint8_t *rb, uint8_t *sb, size_t sc, const XferSlabPrepOpts *o);
XferStatus xferSlabVerifyAndDecode(const XferSlabHeader *h, uint8_t *orb, size_t rc,
                                   const uint8_t *iwb, size_t wl);
typedef struct {
  uint8_t *buf;
  uint32_t capacity, cursor, entry_count, pending_off, pending_size;
  bool has_pending;
} XferBundlePacker;
void xferBundlePackInit(XferBundlePacker *p, uint8_t *buf, uint32_t cap);
XferStatus xferBundlePackReserve(XferBundlePacker *p, uint8_t **op, uint32_t fid, uint32_t fsz);
void xferBundlePackCommit(XferBundlePacker *p);
void xferBundlePackAbort(XferBundlePacker *p);
typedef struct {
  const uint8_t *buf;
  uint32_t raw_size, cursor, expected_count, read_count;
} XferBundleReader;
void xferBundleReadInit(XferBundleReader *r, const uint8_t *buf, uint32_t rs, uint32_t ec);
XferStatus xferBundleReadNext(XferBundleReader *r, uint32_t *ofid, const uint8_t **od,
                              uint32_t *ofsz);
#endif
