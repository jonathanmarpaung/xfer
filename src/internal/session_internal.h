#ifndef XFER_INTERNAL_SESSION_INTERNAL_H
#define XFER_INTERNAL_SESSION_INTERNAL_H
#include "atomic.h"
#include "bitmap.h"
#include "codec.h"
#include "compiler.h"
#include "crypto_wrap.h"
#include "file_table.h"
#include "log_ring.h"
#include "manifest.h"
#include "pal.h"
#include "pool.h"
#include "pool_waiter.h"
#include "rate_limit.h"
#include "state_store.h"
#include "transport_dal.h"
#include "work_queue.h"
#include "xenc.h"

#include "xfer/xfer.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define XFER_CTRL_INBOX_CAP 32u
#define XFER_IDLE_TIMEOUT_MS 30000u
#define XFER_HANDSHAKE_TIMEOUT_MS 15000u
#define XFER_MAX_PENDING_BINDS 8u
#define XFER_FIN_QUEUE_CAP 256u
typedef struct {
  char **paths;
  uint32_t *entry_indices;
  uint32_t count;
} XferSourceMap;
typedef struct {
  char *rel_path;
  uint64_t file_size;
  int64_t mtime_ns;
  uint16_t mode_flags;
  bool is_dir;
} XferOwnedSourceEntry;
typedef struct {
  XferSession *sess;
  uint16_t channel_id;
  XferLane lane;
  XferConn *conn;
  XferPalThread *thr;
  uint8_t *scratch;
  size_t scratch_cap;
  uint64_t slab_seq;
  XferStatus worker_err;
} XferDataChannel;
typedef struct {
  uint8_t msg_type, payload[64];
  uint32_t payload_len;
  XferStatus rx_err;
} XferCtrlMsg;
typedef struct {
  XferCtrlMsg items[32];
  uint32_t head, tail, count;
  XferPalMutex *mtx;
  XferPalCond *not_empty, *not_full;
} XferCtrlInbox;
typedef struct {
  XferSession *sess;
  XferConn *conn;
  XferPalThread *thr;
  XferAtomicU32 active, done;
} XferPendingBind;
typedef struct {
  uint32_t items[256];
  uint32_t head, tail, count;
  bool closed;
  XferPalMutex *mtx;
  XferPalCond *not_empty, *not_full;
} XferFinQueue;
typedef struct {
  uint32_t *buckets;
  size_t cap, count;
} XferDirHash;
struct XferSession {
  XferRole role;
  char host[128];
  uint16_t port;
  char **source_paths;
  size_t source_count;
  bool has_source_provider;
  XferOwnedSourceEntry *src_entries;
  size_t src_entry_count;
  uint32_t src_provider_flags;
  XferStatus (*src_open_fd)(void *user_data, size_t entry_index, int *out_fd);
  void *src_open_ud;
  char dest_dir[4096], device_name[129];
  uint32_t req_slab_size;
  size_t pool_bytes, max_manifest_bytes;
  uint16_t req_max_channels;
  XferCryptoMode crypto_mode;
  XferPairingMode pairing_mode;
  XferConflictPolicy conflict_policy;
  XferIntegrityMode integrity_mode;
  XferErrorPolicy error_policy;
  bool enable_lz4, enable_resume, enable_bbr, enable_async_finalize, has_expected_peer_pk,
    has_qr_psk, session_encrypted, owns_transport;
  uint8_t expected_peer_pk[32], qr_psk[16], *passphrase, session_id[16], plain_bind_token[16],
    transfer_key[16];
  size_t passphrase_len;
  uint32_t auth_timeout_ms, slab_size, cap_flags, ctrl_tx_seq, ctrl_rx_seq;
  uint16_t max_channels;
  char transfer_key_hex[33], session_dir[4160], state_path[4200];
  XferEventCallback event_cb;
  void *event_user_data;
  XferTransport *transport;
  XferListener *listener;
  XferConn *ctrl_conn;
  XferCryptoCtx *crypto;
  XferAtomicU32 bound_port;
  XferPool *pool;
  XferPoolWaiter *pool_waiter;
  XferManifest *manifest;
  XferSourceMap src_map;
  char **resolved_dest_names;
  uint32_t *remaining_blocks;
  XferBitmap *written_large, *durable_large, *small_done;
  XferWorkQueue *work_queue;
  XferOpenFileTable *file_table;
  XferRateLimiter *rate_limit;
  XferLogRing *log_ring;
  XferDataChannel channels[8];
  uint16_t large_ch_count, small_ch_count, total_ch_count;
  XferPendingBind pending_binds[8];
  XferFinQueue fin_q;
  XferPalThread *fin_thr;
  bool fin_q_init;
  XferDirHash dir_ht;
  uint8_t *ar_hdrs, *ar_fks, *ar_prefs;
  uint32_t ar_count;
  XferCtrlInbox ctrl_inbox;
  XferPalThread *ctrl_rx_thr, *coord_thr;
  XferPalCancel *ctrl_rx_cancel, *cancel;
  uint64_t coord_tid, start_mono_ns, checkpoint_seq;
  XferPalMutex *ctrl_tx_mtx, *state_mtx;
  XferPalCond *state_cond;
  XferAtomicU32 state, last_error, cancel_flag, keep_partial, pause_flag, auth_decision,
    conflict_pending, conflict_decision, worker_failed;
  uint8_t pad_s[64];
  XferAtomicU64 total_bytes, wire_bytes_done, disk_bytes_done, total_slabs_sent, net_bps, disk_bps,
    sas_packed;
  XferAtomicU32 total_files, files_done, files_skipped, total_large_blocks, large_blocks_done,
    conflict_file_id, active_ch_count;
  XferAtomicU64 prof_disk_ns, prof_cpu_ns, prof_crypto_ns, prof_net_ns;
};
void xferSessSetState(XferSession *s, XferState st, XferStatus err);
void xferSessEmit(XferSession *s, const XferEvent *ev);
void xferSessLog(XferSession *s, XferLogLevel lvl, uint8_t mod, XferStatus st, uint64_t arg,
                 const char *msg);
void xferSessStoreSas(XferSession *s, const char sas[8], bool valid);
bool xferSessWaitIfPaused(XferSession *s);
void xferSessFail(XferSession *s, XferStatus err, const char *msg);
void xferSessComputeTKey(XferSession *s);
XferStatus xferSessAllocPool(XferSession *s, bool hl, bool hs);
void xferSessDeriveChannelToken(XferSession *s, uint16_t ch, XferLane l, uint8_t ot[16]);
XferStatus xferSessSendCtrl(XferSession *s, XferMsgType t, const uint8_t *p, uint32_t l,
                            uint32_t ms);
XferStatus xferSessRecvCtrl(XferSession *s, XferControlHeader *oh, uint8_t *pb, size_t pc,
                            uint32_t ms, XferPalCancel *c);
XferStatus xferSessSendRateLimited(XferSession *s, XferConn *c, const uint8_t *b, size_t l,
                                   uint32_t ms);
XferStatus xferSessPartPath(const XferSession *s, uint32_t fid, char *o, size_t cap);
XferStatus xferSessFinalPath(const XferSession *s, uint32_t fid, char *o, size_t cap);
XferStatus xferInboxInit(XferCtrlInbox *ib);
void xferInboxDestroy(XferCtrlInbox *ib);
void xferInboxWakeAll(XferCtrlInbox *ib);
XferStatus xferInboxPush(XferCtrlInbox *ib, const XferCtrlMsg *m, XferPalCancel *c);
XferStatus xferInboxPop(XferCtrlInbox *ib, XferCtrlMsg *om, uint32_t ms);
int xferSessRunSender(XferSession *s);
int xferSessRunReceiver(XferSession *s);
#endif
