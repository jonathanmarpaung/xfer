#ifndef XFER_INTERNAL_MEM_SAFE_H
#define XFER_INTERNAL_MEM_SAFE_H
#include "xfer/status.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
void xferMemZeroSecure(void *ptr, size_t len);
bool xferMemIsAllZero(const void *ptr, size_t len);
bool xferMemEqualConst(const void *a, const void *b, size_t len);
XferStatus xferStrCopy(char *out_dst, size_t dst_cap, const char *in_src, size_t *out_written);
#endif
