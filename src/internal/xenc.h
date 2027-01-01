#ifndef XFER_INTERNAL_XENC_H
#define XFER_INTERNAL_XENC_H
#include "xfer/status.h"
#include "xfer/types.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define XFER_XENC_HDR_SIZE 128u
#define XFER_XENC_TAG_SIZE 16u
#define XFER_XENC_MIN_MEM_KIB 16384u
#define XFER_XENC_DEFAULT_MEM_KIB 65536u
#define XFER_XENC_MAX_MEM_KIB 524288u
#define XFER_XENC_MIN_ITERS 2u
#define XFER_XENC_DEFAULT_ITERS 3u
#define XFER_XENC_MAX_ITERS 64u
typedef struct {
  uint8_t version, flags, argon2_lanes;
  uint32_t chunk_size, argon2_mem_kib, argon2_iters;
  uint64_t orig_file_size;
  uint8_t argon2_salt[16], wrap_nonce[24], wrapped_file_key[32], wrap_tag[16],
    file_nonce_prefix[12];
} XferXencHeader;
struct XferXencKekCache {
  bool valid;
  uint8_t salt[16];
  uint32_t mem_kib, iters;
  uint8_t pass_hash[32], kek[32];
};
XferStatus xferXencEncodeHeader(uint8_t o[128], const XferXencHeader *h);
XferStatus xferXencDecodeHeader(XferXencHeader *h, const uint8_t i[128], uint32_t cap);
XferStatus xferXencDeriveKek(uint8_t ok[32], const uint8_t *p, size_t pl, const uint8_t s[16],
                             uint32_t mk, uint32_t it, XferXencKekCache *c);
XferStatus xferXencWrapKey(XferXencHeader *h, const uint8_t k[32], const uint8_t fk[32]);
XferStatus xferXencUnwrapKey(uint8_t ofk[32], const XferXencHeader *h, const uint8_t k[32]);
void xferXencLockChunk(uint8_t *b, uint8_t ot[16], const uint8_t hb[128], const uint8_t p[12],
                       const uint8_t fk[32], uint64_t ci, uint32_t rl, bool il);
XferStatus xferXencUnlockChunk(uint8_t *b, const uint8_t t[16], const uint8_t hb[128],
                               const uint8_t p[12], const uint8_t fk[32], uint64_t ci, uint32_t rl,
                               bool il);
XferStatus xferXencChunkOffset(uint64_t *oo, uint64_t ci, uint32_t cs);
uint32_t xferXencSmallWireSize(uint64_t os);
#endif
