#ifndef XFER_INTERNAL_HASH_H
#define XFER_INTERNAL_HASH_H

#include <stddef.h>
#include <stdint.h>

#include "compiler.h"
#include "xfer/status.h"

/* 64-byte aligned opaque storage for XXH3_state_t (576 bytes in xxHash 0.8.2). */
#define XFER_HASH_STATE_BYTES 640u

typedef struct {
  XFER_ALIGNAS(64) uint8_t opaque[XFER_HASH_STATE_BYTES];
} XferHashState;

uint64_t xferHash64(const void *data, size_t len);
void xferHash128(uint8_t out_16[16], const void *data, size_t len);
XferStatus xferHashInit(XferHashState *state);
void xferHashUpdate(XferHashState *state, const void *data, size_t len);
uint64_t xferHashFinal(XferHashState *state);

#endif /* XFER_INTERNAL_HASH_H */
