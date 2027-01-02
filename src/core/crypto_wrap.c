#include "crypto_wrap.h"

#include "codec.h"

#include <monocypher.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct XferCryptoCtx {
  XferRole role;
  XferCryptoMode mode;
  XferPairingMode pm;
  bool active, ready, hpk, hpsk, has_peer_pk;
  uint8_t sk[32], pk[32], peer_pk[32], ln[16], pc[32], psk[16], epk[32], th[32], ks2r[32], kr2s[32],
    salt[16], brk[32], ck[32];
  crypto_blake2b_ctx tr;
};
static void dLbl(uint8_t *o, size_t ol, const uint8_t k[32], const char *l) {
  crypto_blake2b_keyed(o, ol, k, 32, (const uint8_t *)l, strlen(l));
}
static void commit(uint8_t o[32], const uint8_t pk[32], const uint8_t n[16]) {
  crypto_blake2b_ctx s;
  crypto_blake2b_init(&s, 32);
  crypto_blake2b_update(&s, (const uint8_t *)"xfer-commit-v1", 14);
  crypto_blake2b_update(&s, pk, 32);
  crypto_blake2b_update(&s, n, 16);
  crypto_blake2b_final(&s, o);
}
static void fmtSas(char os[8], const uint8_t sk[32]) {
  uint32_t ctr = 0u;
  uint8_t b[32], m[15];
  memcpy(m, "xfer-sas-v1", 11);
  for (;;) {
    size_t i;
    xferPutLe32(m + 11, ctr++);
    crypto_blake2b_keyed(b, 32, sk, 32, m, 15);
    for (i = 0; i < 32; i += 4) {
      uint32_t v = xferGetLe32(b + i);
      if (v < 4294000000u) {
        (void)snprintf(os, 8, "%06u", (unsigned)(v % 1000000u));
        crypto_wipe(b, 32);
        return;
      }
    }
  }
}
static XferStatus finKdf(XferCryptoCtx *c, const uint8_t ppk[32], char os[8]) {
  static const uint8_t z[32] = {0};
  uint8_t sh[32], ikm[62], ms[32], sk[32];
  XferStatus st = XFER_OK;
  crypto_x25519(sh, c->sk, ppk);
  crypto_wipe(c->sk, 32);
  if (crypto_verify32(sh, z) == 0) {
    st = XFER_ERR_CRYPTO_KEY_EXCHANGE;
    goto cl;
  }
  crypto_blake2b_final(&c->tr, c->th);
  memcpy(ikm, "xfer-master-v1", 14);
  memcpy(ikm + 14, sh, 32);
  if (c->pm == XFER_PAIR_QR && c->hpsk) {
    memcpy(ikm + 46, c->psk, 16);
  } else {
    memset(ikm + 46, 0, 16);
  }
  crypto_blake2b_keyed(ms, 32, c->th, 32, ikm, 62);
  dLbl(c->ks2r, 32, ms, "xfer-k-s2r-v1");
  dLbl(c->kr2s, 32, ms, "xfer-k-r2s-v1");
  dLbl(c->salt, 16, ms, "xfer-salt-v1");
  dLbl(c->brk, 32, ms, "xfer-bind-root-v1");
  dLbl(c->ck, 32, ms, "xfer-confirm-root-v1");
  dLbl(sk, 32, ms, "xfer-sas-root-v1");
  memcpy(c->peer_pk, ppk, 32);
  c->has_peer_pk = true;
  if (os) {
    fmtSas(os, sk);
  }
  c->ready = true;
cl:
  crypto_wipe(sh, 32);
  crypto_wipe(ikm, 62);
  crypto_wipe(ms, 32);
  crypto_wipe(sk, 32);
  return st;
}
XferStatus xferCryptoCreate(XferCryptoCtx **oc, const XferCryptoInitParams *p) {
  XferCryptoCtx *c;
  if (!oc || !p) {
    return XFER_ERR_INVALID_ARG;
  }
  *oc = NULL;
  if (!(c = calloc(1, sizeof(*c)))) {
    return XFER_ERR_NOMEM;
  }
  c->role = p->role;
  c->mode = p->mode;
  c->pm = p->pairing_mode;
  c->active = (p->mode != XFER_CRYPTO_NONE);
  if (c->active) {
    memcpy(c->sk, p->local_sk, 32);
    crypto_x25519_public_key(c->pk, c->sk);
    memcpy(c->ln, p->local_nonce, 16);
    c->hpk = p->has_expected_peer_pk;
    c->hpsk = p->has_qr_psk;
    if (c->hpk) {
      memcpy(c->epk, p->expected_peer_pk, 32);
    }
    if (c->hpsk) {
      memcpy(c->psk, p->qr_psk, 16);
    }
    crypto_blake2b_init(&c->tr, 32);
    crypto_blake2b_update(&c->tr, (const uint8_t *)"xfer-transcript-v1", 18);
  }
  *oc = c;
  return XFER_OK;
}
void xferCryptoDestroy(XferCryptoCtx *c) {
  if (c) {
    crypto_wipe(c, sizeof(*c));
    free(c);
  }
}
bool xferCryptoIsActive(const XferCryptoCtx *c) {
  return c && c->active;
}
void xferCryptoGetLocalPubkey(const XferCryptoCtx *c, uint8_t o[32]) {
  if (c && o) {
    memcpy(o, c->pk, 32);
  }
}
bool xferCryptoGetPeerPubkey(const XferCryptoCtx *c, uint8_t o[32]) {
  if (!c || !c->has_peer_pk) {
    return false;
  }
  if (o) {
    memcpy(o, c->peer_pk, 32);
  }
  return true;
}
void xferCryptoHash256(uint8_t o[32], const uint8_t *d, size_t l) {
  crypto_blake2b_ctx s;
  crypto_blake2b_init(&s, 32);
  crypto_blake2b_update(&s, (const uint8_t *)"xfer-fp-v1", 10);
  if (d && l) {
    crypto_blake2b_update(&s, d, l);
  }
  crypto_blake2b_final(&s, o);
}
void xferCryptoFeedTranscript(XferCryptoCtx *c, const uint8_t *d, size_t l) {
  if (c && c->active && d && l) {
    crypto_blake2b_update(&c->tr, d, l);
  }
}
XferStatus xferCryptoSenderBuildInit(XferCryptoCtx *c, uint8_t o[36]) {
  if (!c || !c->active || c->role != XFER_ROLE_SENDER || !o) {
    return XFER_ERR_INVALID_ARG;
  }
  memset(o, 0, 36);
  commit(o, c->pk, c->ln);
  o[32] = (uint8_t)c->pm;
  xferCryptoFeedTranscript(c, o, 36);
  return XFER_OK;
}
XferStatus xferCryptoRecvProcessInit(XferCryptoCtx *c, const uint8_t i[36], uint8_t o[52]) {
  uint8_t pm;
  if (!c || !c->active || c->role != XFER_ROLE_RECEIVER || !i || !o) {
    return XFER_ERR_INVALID_ARG;
  }
  pm = i[32];
  if ((pm != 1 && pm != 2) || i[33] || i[34] || i[35]) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  c->pm = (XferPairingMode)pm;
  memcpy(c->pc, i, 32);
  xferCryptoFeedTranscript(c, i, 36);
  memset(o, 0, 52);
  memcpy(o, c->pk, 32);
  memcpy(o + 32, c->ln, 16);
  o[48] = pm;
  xferCryptoFeedTranscript(c, o, 52);
  return XFER_OK;
}
XferStatus xferCryptoSenderProcessResp(XferCryptoCtx *c, const uint8_t i[52], uint8_t o[48],
                                       char os[8]) {
  if (!c || !c->active || c->role != XFER_ROLE_SENDER || !i || !o) {
    return XFER_ERR_INVALID_ARG;
  }
  if (i[48] != (uint8_t)c->pm || i[49] || i[50] || i[51]) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  if (c->pm == XFER_PAIR_QR && (!c->hpk || crypto_verify32(i, c->epk) != 0)) {
    return XFER_ERR_AUTH_REJECTED;
  }
  xferCryptoFeedTranscript(c, i, 52);
  memcpy(o, c->pk, 32);
  memcpy(o + 32, c->ln, 16);
  xferCryptoFeedTranscript(c, o, 48);
  return finKdf(c, i, os);
}
XferStatus xferCryptoRecvProcessReveal(XferCryptoCtx *c, const uint8_t i[48], char os[8]) {
  uint8_t e[32];
  if (!c || !c->active || c->role != XFER_ROLE_RECEIVER || !i) {
    return XFER_ERR_INVALID_ARG;
  }
  commit(e, i, i + 32);
  if (crypto_verify32(e, c->pc) != 0) {
    return XFER_ERR_CRYPTO_AUTH_FAILED;
  }
  xferCryptoFeedTranscript(c, i, 48);
  return finKdf(c, i, os);
}
static void cMac(uint8_t o[32], const uint8_t ck[32], const uint8_t th[32], bool fs) {
  uint8_t m[49];
  memcpy(m, fs ? "xfer-confirm-s-v1" : "xfer-confirm-r-v1", 17);
  memcpy(m + 17, th, 32);
  crypto_blake2b_keyed(o, 32, ck, 32, m, 49);
}
XferStatus xferCryptoBuildConfirm(XferCryptoCtx *c, uint8_t o[36]) {
  if (!c || !c->ready || !o) {
    return XFER_ERR_INVALID_STATE;
  }
  memset(o, 0, 36);
  o[0] = 1;
  cMac(o + 4, c->ck, c->th, c->role == XFER_ROLE_SENDER);
  return XFER_OK;
}
XferStatus xferCryptoVerifyConfirm(XferCryptoCtx *c, const uint8_t i[36]) {
  uint8_t e[32];
  if (!c || !c->ready || !i) {
    return XFER_ERR_INVALID_STATE;
  }
  if (i[0] != 1 || i[1] || i[2] || i[3]) {
    return XFER_ERR_AUTH_REJECTED;
  }
  cMac(e, c->ck, c->th, c->role != XFER_ROLE_SENDER);
  return crypto_verify32(e, i + 4) == 0 ? XFER_OK : XFER_ERR_CRYPTO_AUTH_FAILED;
}
XferStatus xferCryptoDeriveBindToken(const XferCryptoCtx *c, uint8_t o[16], const uint8_t sid[16],
                                     uint16_t ch, uint8_t l) {
  uint8_t m[31];
  if (!c || !c->ready || !o || !sid) {
    return XFER_ERR_INVALID_STATE;
  }
  memcpy(m, "xfer-bind-v1", 12);
  memcpy(m + 12, sid, 16);
  xferPutLe16(m + 28, ch);
  m[30] = l;
  crypto_blake2b_keyed(o, 16, c->brk, 32, m, 31);
  return XFER_OK;
}
static void bNonce(uint8_t n[24], const XferCryptoCtx *c, bool s, uint8_t d, uint8_t ch,
                   uint64_t ctr) {
  bool s2r = (c->role == XFER_ROLE_SENDER) ? s : !s;
  memcpy(n, c->salt, 12);
  n[12] = s2r ? 1 : 2;
  n[13] = ch;
  n[14] = d;
  n[15] = 0;
  xferPutLe64(n + 16, ctr);
}
void xferCryptoLock(const XferCryptoCtx *c, bool s, uint8_t d, uint8_t ch, uint64_t ctr,
                    const uint8_t *a, size_t al, uint8_t *b, size_t l, uint8_t ot[16]) {
  uint8_t n[24];
  bool s2r = (c->role == XFER_ROLE_SENDER) ? s : !s;
  bNonce(n, c, s, d, ch, ctr);
  uint8_t dm = 0;
  uint8_t *bp = (l && b) ? b : &dm;
  crypto_aead_lock(bp, ot, s2r ? c->ks2r : c->kr2s, n, a, al, bp, l);
}
XferStatus xferCryptoUnlock(const XferCryptoCtx *c, bool s, uint8_t d, uint8_t ch, uint64_t ctr,
                            const uint8_t *a, size_t al, uint8_t *b, size_t l,
                            const uint8_t t[16]) {
  uint8_t n[24];
  bool s2r = (c->role == XFER_ROLE_SENDER) ? s : !s;
  bNonce(n, c, s, d, ch, ctr);
  uint8_t dm = 0;
  uint8_t *bp = (l && b) ? b : &dm;
  return crypto_aead_unlock(bp, t, s2r ? c->ks2r : c->kr2s, n, a, al, bp, l) == 0
           ? XFER_OK
           : XFER_ERR_CRYPTO_AUTH_FAILED;
}
void xferComputeTransferKey(uint8_t o[16], const uint8_t *d, size_t l) {
  crypto_blake2b_ctx s;
  crypto_blake2b_init(&s, 16);
  crypto_blake2b_update(&s, (const uint8_t *)"xfer-tkey-v1", 12);
  crypto_blake2b_update(&s, d, l);
  crypto_blake2b_final(&s, o);
}
