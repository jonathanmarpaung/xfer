#include "crypto_wrap.h"
#include "hash.h"

#include <stdlib.h>
#include <string.h>
struct XferCryptoCtx {
  uint8_t d;
};
XferStatus xferCryptoCreate(XferCryptoCtx **oc, const XferCryptoInitParams *p) {
  if (!oc || !p) {
    return XFER_ERR_INVALID_ARG;
  }
  if (p->mode != XFER_CRYPTO_NONE) {
    return XFER_ERR_CRYPTO_DISABLED;
  }
  *oc = calloc(1, 1);
  return *oc ? XFER_OK : XFER_ERR_NOMEM;
}
void xferCryptoDestroy(XferCryptoCtx *c) {
  free(c);
}
bool xferCryptoIsActive(const XferCryptoCtx *c) {
  (void)c;
  return false;
}
void xferCryptoGetLocalPubkey(const XferCryptoCtx *c, uint8_t o[32]) {
  (void)c;
  if (o) {
    memset(o, 0, 32);
  }
}
bool xferCryptoGetPeerPubkey(const XferCryptoCtx *c, uint8_t o[32]) {
  (void)c;
  (void)o;
  return false;
}
void xferCryptoHash256(uint8_t o[32], const uint8_t *d, size_t l) {
  uint8_t h[16];
  xferHash128(h, d, l);
  memcpy(o, h, 16);
  xferHash128(h, h, 16);
  memcpy(o + 16, h, 16);
}
void xferCryptoFeedTranscript(XferCryptoCtx *c, const uint8_t *d, size_t l) {
  (void)c;
  (void)d;
  (void)l;
}
XferStatus xferCryptoSenderBuildInit(XferCryptoCtx *c, uint8_t o[36]) {
  (void)c;
  (void)o;
  return XFER_ERR_CRYPTO_DISABLED;
}
XferStatus xferCryptoRecvProcessInit(XferCryptoCtx *c, const uint8_t i[36], uint8_t o[52]) {
  (void)c;
  (void)i;
  (void)o;
  return XFER_ERR_CRYPTO_DISABLED;
}
XferStatus xferCryptoSenderProcessResp(XferCryptoCtx *c, const uint8_t i[52], uint8_t o[48],
                                       char s[8]) {
  (void)c;
  (void)i;
  (void)o;
  (void)s;
  return XFER_ERR_CRYPTO_DISABLED;
}
XferStatus xferCryptoRecvProcessReveal(XferCryptoCtx *c, const uint8_t i[48], char s[8]) {
  (void)c;
  (void)i;
  (void)s;
  return XFER_ERR_CRYPTO_DISABLED;
}
XferStatus xferCryptoBuildConfirm(XferCryptoCtx *c, uint8_t o[36]) {
  (void)c;
  (void)o;
  return XFER_ERR_CRYPTO_DISABLED;
}
XferStatus xferCryptoVerifyConfirm(XferCryptoCtx *c, const uint8_t i[36]) {
  (void)c;
  (void)i;
  return XFER_ERR_CRYPTO_DISABLED;
}
XferStatus xferCryptoDeriveBindToken(const XferCryptoCtx *c, uint8_t o[16], const uint8_t s[16],
                                     uint16_t ch, uint8_t l) {
  (void)c;
  (void)o;
  (void)s;
  (void)ch;
  (void)l;
  return XFER_ERR_CRYPTO_DISABLED;
}
void xferCryptoLock(const XferCryptoCtx *c, bool s, uint8_t d, uint8_t ch, uint64_t ct,
                    const uint8_t *a, size_t al, uint8_t *b, size_t l, uint8_t t[16]) {
  (void)c;
  (void)s;
  (void)d;
  (void)ch;
  (void)ct;
  (void)a;
  (void)al;
  (void)b;
  (void)l;
  memset(t, 0, 16);
}
XferStatus xferCryptoUnlock(const XferCryptoCtx *c, bool s, uint8_t d, uint8_t ch, uint64_t ct,
                            const uint8_t *a, size_t al, uint8_t *b, size_t l,
                            const uint8_t t[16]) {
  (void)c;
  (void)s;
  (void)d;
  (void)ch;
  (void)ct;
  (void)a;
  (void)al;
  (void)b;
  (void)l;
  (void)t;
  return XFER_ERR_CRYPTO_DISABLED;
}
void xferComputeTransferKey(uint8_t o[16], const uint8_t *d, size_t l) {
  xferHash128(o, d, l);
}
