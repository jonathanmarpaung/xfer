#include "hash.h"

#include <stdint.h>
#include <string.h>

#include "compiler.h"

#define XXH_STATIC_LINKING_ONLY
#include <xxhash.h>

XFER_STATIC_ASSERT(sizeof(XXH3_state_t) <= XFER_HASH_STATE_BYTES,
                   "XferHashState buffer too small for XXH3_state_t");

static XXH3_state_t *xferHashStatePtr(XferHashState *state) {
  uintptr_t addr = (uintptr_t)state->opaque;
  uintptr_t aligned = (addr + 63u) & ~(uintptr_t)63u;
  return (XXH3_state_t *)aligned;
}

uint64_t xferHash64(const void *data, size_t len) {
  static const uint8_t k_empty = 0u;
  return (uint64_t)XXH3_64bits((len == 0u) ? (const void *)&k_empty : data, len);
}

void xferHash128(uint8_t out_16[16], const void *data, size_t len) {
  static const uint8_t k_empty = 0u;
  XXH128_hash_t h;
  size_t i = 0u;
  if (out_16 == NULL) {
    return;
  }
  h = XXH3_128bits((len == 0u) ? (const void *)&k_empty : data, len);
  for (i = 0u; i < 8u; ++i) {
    out_16[i] = (uint8_t)((h.low64 >> (i * 8u)) & 0xFFu);
    out_16[8u + i] = (uint8_t)((h.high64 >> (i * 8u)) & 0xFFu);
  }
}

XferStatus xferHashInit(XferHashState *state) {
  XXH3_state_t *ctx;
  if (state == NULL) {
    return XFER_ERR_INVALID_ARG;
  }
  ctx = xferHashStatePtr(state);
  memset(ctx, 0, sizeof(*ctx));
  return (XXH3_64bits_reset(ctx) == XXH_OK) ? XFER_OK : XFER_ERR_SYS_INTERNAL;
}

void xferHashUpdate(XferHashState *state, const void *data, size_t len) {
  if (state == NULL || data == NULL || len == 0u) {
    return;
  }
  (void)XXH3_64bits_update(xferHashStatePtr(state), data, len);
}

uint64_t xferHashFinal(XferHashState *state) {
  if (state == NULL) {
    return 0u;
  }
  return (uint64_t)XXH3_64bits_digest(xferHashStatePtr(state));
}
