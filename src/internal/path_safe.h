#ifndef XFER_INTERNAL_PATH_SAFE_H
#define XFER_INTERNAL_PATH_SAFE_H
#include "xfer/status.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define XFER_MAX_PATH_BYTES 4096u
#define XFER_MAX_SEGMENT_BYTES 255u
#define XFER_MAX_DIR_DEPTH 128u
#define XFER_PATH_POSIX (1u << 0)
#define XFER_PATH_WINDOWS (1u << 1)
bool xferPathIsValidUtf8(const char *str, size_t len);
bool xferPathHasNoControl(const char *str, size_t len);
XferStatus xferPathSanitizeSegment(size_t *out_written, char *out_buf, size_t out_cap,
                                   const char *in_name, size_t in_len, uint32_t target_os_flags,
                                   bool *out_was_modified);
bool xferPathEqNoCaseAscii(const char *a, size_t a_len, const char *b, size_t b_len);
XferStatus xferPathWithSuffix(size_t *out_written, char *out_buf, size_t out_cap, const char *name,
                              size_t name_len, const char *suffix, size_t max_bytes);
#endif
