#ifndef XFER_INTERNAL_HASH_H
#define XFER_INTERNAL_HASH_H

#include <stddef.h>
#include <stdint.h>

#include "xfer/status.h"

/* Opaque storage with 63-byte padding so XXH3_state_t (576 bytes in xxHash 0.8.2)
 * can always be 64-byte aligned even when embedded in malloc/calloc structs. */
#define XFER_HASH_STATE_BYTES 640u

typedef struct {
  uint8_t opaque[XFER_HASH_STATE_BYTES + 63u];
} XferHashState;

uint64_t xferHash64(const void *data, size_t len);
void xferHash128(uint8_t out_16[16], const void *data, size_t len);
XferStatus xferHashInit(XferHashState *state);
void xferHashUpdate(XferHashState *state, const void *data, size_t len);
uint64_t xferHashFinal(XferHashState *state);

#endif /* XFER_INTERNAL_HASH_H */
