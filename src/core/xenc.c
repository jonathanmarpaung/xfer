#include "xenc.h"

#include "codec.h"
#include "math_safe.h"
#include "mem_safe.h"

#include "xfer/version.h"
#include "xfer/xfer.h"

#include <stdlib.h>
#include <string.h>
#if XFER_HAS_CRYPTO
#include <monocypher.h>
static void wAad(uint8_t a[56], const uint8_t h[128]) {
  memcpy(a, h, 44);
  memcpy(a + 44, h + 116, 12);
}
static void cNonce(uint8_t n[24], const uint8_t p[12], uint64_t ci, bool il) {
  memcpy(n, p, 12);
  n[12] = 3;
  n[13] = il ? 1 : 0;
  n[14] = n[15] = 0;
  xferPutLe64(n + 16, ci);
}
static void cAad(uint8_t a[141], const uint8_t h[128], uint64_t ci, uint32_t rl, bool il) {
  memcpy(a, h, 128);
  xferPutLe64(a + 128, ci);
  xferPutLe32(a + 136, rl);
  a[140] = il ? 1 : 0;
}
#endif
XFER_API void xferVaultOptsInit(XferVaultOpts *o) {
  if (!o) {
    return;
  }
  memset(o, 0, sizeof(*o));
  o->struct_size = sizeof(*o);
  o->chunk_size = XFER_SLAB_DEFAULT_BYTES;
  o->argon2_mem_kib = 65536u;
  o->argon2_iters = 3u;
  o->max_work_mem_kib = 524288u;
}
XFER_API XferStatus xferKekCacheCreate(XferXencKekCache **o) {
  if (!o) {
    return XFER_ERR_INVALID_ARG;
  }
  *o = calloc(1, sizeof(XferXencKekCache));
  return *o ? XFER_OK : XFER_ERR_NOMEM;
}
XFER_API void xferKekCacheDestroy(XferXencKekCache *c) {
  if (c) {
    xferMemZeroSecure(c, sizeof(*c));
    free(c);
  }
}
XferStatus xferXencEncodeHeader(uint8_t o[128], const XferXencHeader *h) {
  if (!o || !h) {
    return XFER_ERR_INVALID_ARG;
  }
  memset(o, 0, 128);
  xferPutLe32(o, XFER_MAGIC_XENC);
  o[4] = h->version;
  o[5] = h->flags;
  o[6] = h->argon2_lanes;
  xferPutLe32(o + 8, h->chunk_size);
  xferPutLe32(o + 12, h->argon2_mem_kib);
  xferPutLe32(o + 16, h->argon2_iters);
  xferPutLe64(o + 20, h->orig_file_size);
  memcpy(o + 28, h->argon2_salt, 16);
  memcpy(o + 44, h->wrap_nonce, 24);
  memcpy(o + 68, h->wrapped_file_key, 32);
  memcpy(o + 100, h->wrap_tag, 16);
  memcpy(o + 116, h->file_nonce_prefix, 12);
  return XFER_OK;
}
XferStatus xferXencDecodeHeader(XferXencHeader *h, const uint8_t i[128], uint32_t cap) {
  uint32_t c = (!cap || cap > 524288u) ? 524288u : cap;
  if (!h || !i) {
    return XFER_ERR_INVALID_ARG;
  }
  if (xferGetLe32(i) != XFER_MAGIC_XENC) {
    return XFER_ERR_PROTO_BAD_MAGIC;
  }
  memset(h, 0, sizeof(*h));
  h->version = i[4];
  h->flags = i[5];
  h->argon2_lanes = i[6];
  if (h->version != 1 || h->flags || h->argon2_lanes != 1 || i[7]) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  h->chunk_size = xferGetLe32(i + 8);
  h->argon2_mem_kib = xferGetLe32(i + 12);
  h->argon2_iters = xferGetLe32(i + 16);
  h->orig_file_size = xferGetLe64(i + 20);
  if (!xferIsPow2U32(h->chunk_size) || h->chunk_size < XFER_SLAB_MIN_BYTES ||
      h->chunk_size > XFER_SLAB_MAX_BYTES || h->argon2_mem_kib < 16384u || h->argon2_mem_kib > c ||
      h->argon2_iters < 2u || h->argon2_iters > 64u) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  memcpy(h->argon2_salt, i + 28, 16);
  memcpy(h->wrap_nonce, i + 44, 24);
  memcpy(h->wrapped_file_key, i + 68, 32);
  memcpy(h->wrap_tag, i + 100, 16);
  memcpy(h->file_nonce_prefix, i + 116, 12);
  return XFER_OK;
}
XferStatus xferXencDeriveKek(uint8_t ok[32], const uint8_t *p, size_t pl, const uint8_t s[16],
                             uint32_t mk, uint32_t it, XferXencKekCache *c) {
#if XFER_HAS_CRYPTO
  uint8_t ph[32];
  void *w;
  size_t wb;
  crypto_argon2_config cfg = {CRYPTO_ARGON2_ID, mk, it, 1u};
  crypto_argon2_inputs inp = {p, s, (uint32_t)pl, 16u};
  if (!ok || (!p && pl) || !s || pl > UINT32_MAX || mk < 16384u || mk > 524288u || it < 2u ||
      it > 64u) {
    return XFER_ERR_INVALID_ARG;
  }
  crypto_blake2b_keyed(ph, 32, s, 16, p, pl);
  if (c && c->valid && c->mem_kib == mk && c->iters == it && xferMemEqualConst(c->salt, s, 16) &&
      xferMemEqualConst(c->pass_hash, ph, 32)) {
    memcpy(ok, c->kek, 32);
    crypto_wipe(ph, 32);
    return XFER_OK;
  }
  wb = (size_t)mk * 1024u;
  if (!(w = malloc(wb))) {
    crypto_wipe(ph, 32);
    return XFER_ERR_NOMEM;
  }
  crypto_argon2(ok, 32, w, cfg, inp, crypto_argon2_no_extras);
  crypto_wipe(w, wb);
  free(w);
  if (c) {
    c->valid = true;
    memcpy(c->salt, s, 16);
    c->mem_kib = mk;
    c->iters = it;
    memcpy(c->pass_hash, ph, 32);
    memcpy(c->kek, ok, 32);
  }
  crypto_wipe(ph, 32);
  return XFER_OK;
#else
  (void)ok;
  (void)p;
  (void)pl;
  (void)s;
  (void)mk;
  (void)it;
  (void)c;
  return XFER_ERR_CRYPTO_DISABLED;
#endif
}
XferStatus xferXencWrapKey(XferXencHeader *h, const uint8_t k[32], const uint8_t fk[32]) {
#if XFER_HAS_CRYPTO
  uint8_t hb[128], a[56];
  if (!h || !k || !fk) {
    return XFER_ERR_INVALID_ARG;
  }
  (void)xferXencEncodeHeader(hb, h);
  wAad(a, hb);
  crypto_aead_lock(h->wrapped_file_key, h->wrap_tag, k, h->wrap_nonce, a, 56, fk, 32);
  return XFER_OK;
#else
  (void)h;
  (void)k;
  (void)fk;
  return XFER_ERR_CRYPTO_DISABLED;
#endif
}
XferStatus xferXencUnwrapKey(uint8_t ofk[32], const XferXencHeader *h, const uint8_t k[32]) {
#if XFER_HAS_CRYPTO
  uint8_t hb[128], a[56];
  if (!ofk || !h || !k) {
    return XFER_ERR_INVALID_ARG;
  }
  (void)xferXencEncodeHeader(hb, h);
  wAad(a, hb);
  if (crypto_aead_unlock(ofk, h->wrap_tag, k, h->wrap_nonce, a, 56, h->wrapped_file_key, 32) != 0) {
    crypto_wipe(ofk, 32);
    return XFER_ERR_CRYPTO_AUTH_FAILED;
  }
  return XFER_OK;
#else
  (void)ofk;
  (void)h;
  (void)k;
  return XFER_ERR_CRYPTO_DISABLED;
#endif
}
void xferXencLockChunk(uint8_t *b, uint8_t ot[16], const uint8_t hb[128], const uint8_t p[12],
                       const uint8_t fk[32], uint64_t ci, uint32_t rl, bool il) {
#if XFER_HAS_CRYPTO
  uint8_t n[24], a[141];
  cNonce(n, p, ci, il);
  cAad(a, hb, ci, rl, il);
  crypto_aead_lock(b, ot, fk, n, a, 141, b, rl);
#else
  (void)b;
  (void)ot;
  (void)hb;
  (void)p;
  (void)fk;
  (void)ci;
  (void)rl;
  (void)il;
#endif
}
XferStatus xferXencUnlockChunk(uint8_t *b, const uint8_t t[16], const uint8_t hb[128],
                               const uint8_t p[12], const uint8_t fk[32], uint64_t ci, uint32_t rl,
                               bool il) {
#if XFER_HAS_CRYPTO
  uint8_t n[24], a[141];
  cNonce(n, p, ci, il);
  cAad(a, hb, ci, rl, il);
  return crypto_aead_unlock(b, t, fk, n, a, 141, b, rl) == 0 ? XFER_OK
                                                             : XFER_ERR_CRYPTO_AUTH_FAILED;
#else
  (void)b;
  (void)t;
  (void)hb;
  (void)p;
  (void)fk;
  (void)ci;
  (void)rl;
  (void)il;
  return XFER_ERR_CRYPTO_DISABLED;
#endif
}
XferStatus xferXencChunkOffset(uint64_t *oo, uint64_t ci, uint32_t cs) {
  uint64_t pr = 0u;
  if (!oo) {
    return XFER_ERR_INVALID_ARG;
  }
  return (xferSafeMulU64(&pr, ci, (uint64_t)cs + 16u) == XFER_OK &&
          xferSafeAddU64(oo, 128u, pr) == XFER_OK)
           ? XFER_OK
           : XFER_ERR_OVERFLOW;
}
uint32_t xferXencSmallWireSize(uint64_t os) {
  return os ? ((uint32_t)(os + 144u)) : 128u;
}
