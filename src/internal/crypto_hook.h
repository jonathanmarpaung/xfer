#ifndef XFER_INTERNAL_CRYPTO_HOOK_H
#define XFER_INTERNAL_CRYPTO_HOOK_H
#include "xfer/status.h"
#include "xfer/types.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define XFER_AUTH_INIT_SIZE 36u
#define XFER_AUTH_RESP_SIZE 52u
#define XFER_AUTH_REVEAL_SIZE 48u
#define XFER_AUTH_CONFIRM_SIZE 36u
typedef struct XferCryptoCtx XferCryptoCtx;
typedef struct {
  XferRole role;
  XferCryptoMode mode;
  XferPairingMode pairing_mode;
  uint8_t local_sk[32], local_nonce[16], qr_psk[16], expected_peer_pk[32];
  bool has_expected_peer_pk, has_qr_psk;
} XferCryptoInitParams;
XferStatus xferCryptoCreate(XferCryptoCtx **oc, const XferCryptoInitParams *p);
void xferCryptoDestroy(XferCryptoCtx *c);
bool xferCryptoIsActive(const XferCryptoCtx *c);
void xferCryptoGetLocalPubkey(const XferCryptoCtx *c, uint8_t o[32]);
bool xferCryptoGetPeerPubkey(const XferCryptoCtx *c, uint8_t o[32]);
void xferCryptoHash256(uint8_t o[32], const uint8_t *d, size_t l);
void xferCryptoFeedTranscript(XferCryptoCtx *c, const uint8_t *d, size_t l);
XferStatus xferCryptoSenderBuildInit(XferCryptoCtx *c, uint8_t o[36]);
XferStatus xferCryptoRecvProcessInit(XferCryptoCtx *c, const uint8_t i[36], uint8_t o[52]);
XferStatus xferCryptoSenderProcessResp(XferCryptoCtx *c, const uint8_t i[52], uint8_t o[48],
                                       char os[8]);
XferStatus xferCryptoRecvProcessReveal(XferCryptoCtx *c, const uint8_t i[48], char os[8]);
XferStatus xferCryptoBuildConfirm(XferCryptoCtx *c, uint8_t o[36]);
XferStatus xferCryptoVerifyConfirm(XferCryptoCtx *c, const uint8_t i[36]);
XferStatus xferCryptoDeriveBindToken(const XferCryptoCtx *c, uint8_t o[16], const uint8_t sid[16],
                                     uint16_t ch, uint8_t l);
void xferCryptoLock(const XferCryptoCtx *c, bool s, uint8_t d, uint8_t ch, uint64_t ctr,
                    const uint8_t *a, size_t al, uint8_t *b, size_t l, uint8_t ot[16]);
XferStatus xferCryptoUnlock(const XferCryptoCtx *c, bool s, uint8_t d, uint8_t ch, uint64_t ctr,
                            const uint8_t *a, size_t al, uint8_t *b, size_t l, const uint8_t t[16]);
void xferComputeTransferKey(uint8_t o[16], const uint8_t *d, size_t l);
#endif
