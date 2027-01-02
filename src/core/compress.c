#include "compress.h"

#include "xfer/version.h"

#include <limits.h>
#if XFER_HAS_LZ4
#include <lz4.h>
#endif
XferStatus xferCompressTryLz4(size_t *ow, uint8_t *od, size_t dc, const uint8_t *is, size_t sl,
                              uint32_t mg) {
  if (!ow) {
    return XFER_ERR_INVALID_ARG;
  }
  *ow = 0u;
#if XFER_HAS_LZ4
  {
    size_t tc;
    int rc;
    if (!od || !is) {
      return XFER_ERR_INVALID_ARG;
    }
    if (sl < XFER_COMPRESS_MIN_BYTES || sl > (size_t)INT_MAX || mg >= 100u) {
      return XFER_OK;
    }
    tc = sl - ((sl * mg) / 100u);
    if (tc > dc) {
      tc = dc;
    }
    if (tc > (size_t)INT_MAX) {
      tc = (size_t)INT_MAX;
    }
    if (!tc) {
      return XFER_OK;
    }
    rc = LZ4_compress_default((const char *)is, (char *)od, (int)sl, (int)tc);
    if (rc > 0 && (size_t)rc <= tc) {
      *ow = (size_t)rc;
    }
    return XFER_OK;
  }
#else
  (void)od;
  (void)dc;
  (void)is;
  (void)sl;
  (void)mg;
  return XFER_OK;
#endif
}
XferStatus xferDecompressLz4(uint8_t *od, size_t erl, const uint8_t *is, size_t sl) {
#if XFER_HAS_LZ4
  int rc;
  if (!od || !is || !erl || !sl || erl > (size_t)INT_MAX || sl > (size_t)INT_MAX) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  rc = LZ4_decompress_safe((const char *)is, (char *)od, (int)sl, (int)erl);
  return (rc > 0 && (size_t)rc == erl) ? XFER_OK : XFER_ERR_PROTO_MALFORMED;
#else
  (void)od;
  (void)erl;
  (void)is;
  (void)sl;
  return XFER_ERR_NOT_SUPPORTED;
#endif
}
