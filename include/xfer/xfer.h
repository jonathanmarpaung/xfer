#ifndef XFER_XFER_H
#define XFER_XFER_H
#include "xfer/discovery.h"
#include "xfer/export.h"
#include "xfer/status.h"
#include "xfer/types.h"
#include "xfer/version.h"
XFER_C_BEGIN
XFER_API void xferVersionGet(uint32_t *out_major, uint32_t *out_minor, uint32_t *out_patch);
XFER_API const char *xferStateString(XferState state);
XFER_API void xferSecureZero(void *ptr, size_t len);
XFER_API void xferConfigInitDefault(XferConfig *out_cfg);
XFER_API XferStatus xferSessionCreate(XferSession **out_sess, const XferConfig *cfg);
XFER_API void xferSessionDestroy(XferSession *sess);
XFER_API XferStatus xferSessionStart(XferSession *sess);
XFER_API XferStatus xferSessionPause(XferSession *sess);
XFER_API XferStatus xferSessionResume(XferSession *sess);
XFER_API XferStatus xferSessionCancel(XferSession *sess, bool keep_partial);
XFER_API XferStatus xferSessionConfirmAuth(XferSession *sess, bool accepted);
XFER_API XferStatus xferSessionResolveConflict(XferSession *sess, uint32_t file_id,
                                               XferConflictPolicy decision);
XFER_API XferStatus xferSessionSetRateLimit(XferSession *sess, uint64_t bytes_per_sec);
XFER_API XferStatus xferSessionGetStats(const XferSession *sess, XferStats *out_stats);
XFER_API XferState xferSessionGetState(const XferSession *sess);
XFER_API XferStatus xferSessionGetBoundPort(const XferSession *sess, uint16_t *out_port);
XFER_API XferStatus xferSessionGetLocalPairingInfo(const XferSession *sess,
                                                   uint8_t out_pk32[XFER_PUBKEY_BYTES],
                                                   uint8_t out_qr_psk16[XFER_QR_PSK_BYTES]);
XFER_API XferStatus xferSessionGetPeerPubkey(const XferSession *sess,
                                             uint8_t out_pk32[XFER_PUBKEY_BYTES], bool *out_valid);
XFER_API XferStatus xferPubkeyFingerprint(char out_hex[65], const uint8_t pk32[XFER_PUBKEY_BYTES]);
XFER_API XferStatus xferSessionPopLog(XferSession *sess, XferLogEntry *out_entry);
XFER_API XferStatus xferUriEncode(char *out_uri, size_t cap, size_t *out_len, const char *host,
                                  uint16_t port, const uint8_t pk32[XFER_PUBKEY_BYTES],
                                  const uint8_t qr_psk16[XFER_QR_PSK_BYTES],
                                  const char *device_name);
XFER_API XferStatus xferUriDecode(XferUriInfo *out_info, const char *uri_str);
XFER_API void xferVaultOptsInit(XferVaultOpts *out_opts);
XFER_API XferStatus xferKekCacheCreate(XferXencKekCache **out_cache);
XFER_API void xferKekCacheDestroy(XferXencKekCache *cache);
XFER_API XferStatus xferFileEncrypt(const char *src_path, const char *dst_path,
                                    const uint8_t *passphrase, size_t pass_len,
                                    const XferVaultOpts *opts);
XFER_API XferStatus xferFileDecrypt(const char *src_path, const char *dst_path,
                                    const uint8_t *passphrase, size_t pass_len,
                                    const XferVaultOpts *opts);
XFER_API XferStatus xferVaultRun(XferVaultMode mode, const char *src_path, const char *dst_path,
                                 const uint8_t *passphrase, size_t pass_len,
                                 const XferVaultOpts *opts);
XFER_C_END
#endif
