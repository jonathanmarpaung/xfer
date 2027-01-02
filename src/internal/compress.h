#ifndef XFER_INTERNAL_COMPRESS_H
#define XFER_INTERNAL_COMPRESS_H
#include "xfer/status.h"

#include <stddef.h>
#include <stdint.h>
#define XFER_COMPRESS_MIN_BYTES 256u
#define XFER_COMPRESS_MIN_GAIN_PCT 5u
XferStatus xferCompressTryLz4(size_t *out_written, uint8_t *out_dst, size_t dst_cap,
                              const uint8_t *in_src, size_t src_len, uint32_t min_gain_pct);
XferStatus xferDecompressLz4(uint8_t *out_dst, size_t expected_raw_len, const uint8_t *in_src,
                             size_t src_len);
#endif
