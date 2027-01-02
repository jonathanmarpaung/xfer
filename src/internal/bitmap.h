#ifndef XFER_INTERNAL_BITMAP_H
#define XFER_INTERNAL_BITMAP_H
#include "xfer/status.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct XferBitmap XferBitmap;
XferStatus xferBitmapCreate(XferBitmap **out_bm, uint32_t bit_count);
void xferBitmapDestroy(XferBitmap *bm);
uint32_t xferBitmapBitCount(const XferBitmap *bm);
size_t xferBitmapByteSize(const XferBitmap *bm);
bool xferBitmapGet(const XferBitmap *bm, uint32_t idx);
bool xferBitmapSet(XferBitmap *bm, uint32_t idx);
bool xferBitmapClear(XferBitmap *bm, uint32_t idx);
void xferBitmapClearAll(XferBitmap *bm);
void xferBitmapSetAll(XferBitmap *bm);
uint32_t xferBitmapCountSet(const XferBitmap *bm);
bool xferBitmapFindFirstClear(const XferBitmap *bm, uint32_t *out_idx);
XferStatus xferBitmapSerialize(const XferBitmap *bm, uint8_t *out_buf, size_t buf_cap,
                               size_t *out_written);
XferStatus xferBitmapDeserialize(XferBitmap *bm, const uint8_t *in_buf, size_t in_len);
XferStatus xferBitmapSerializeSlice(const XferBitmap *bm, uint32_t bit_offset, uint32_t bit_len,
                                    uint8_t *out_buf, size_t buf_cap, size_t *out_written);
XferStatus xferBitmapDeserializeSlice(XferBitmap *bm, uint32_t bit_offset, uint32_t bit_len,
                                      const uint8_t *in_buf, size_t in_len);
#endif
