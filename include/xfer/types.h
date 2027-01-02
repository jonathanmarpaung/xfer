#ifndef XFER_TYPES_H
#define XFER_TYPES_H
#include "xfer/status.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
XFER_C_BEGIN
#define XFER_DEFAULT_UDP_PORT 47910u
#define XFER_DEFAULT_TCP_PORT 47911u
#define XFER_DISCOVERY_MCAST_IPV4 "239.255.88.70"
#define XFER_SLAB_MIN_BYTES (256u * 1024u)
#define XFER_SLAB_DEFAULT_BYTES (4u * 1024u * 1024u)
#define XFER_SLAB_MAX_BYTES (16u * 1024u * 1024u)
#define XFER_POOL_DEFAULT_BYTES (128u * 1024u * 1024u)
#define XFER_MANIFEST_DEFAULT_MAX_BYTES (64u * 1024u * 1024u)
#define XFER_MANIFEST_HARD_MAX_BYTES (256u * 1024u * 1024u)
#define XFER_MAX_DATA_CHANNELS 8u
#define XFER_PUBKEY_BYTES 32u
#define XFER_QR_PSK_BYTES 16u
#define XFER_DEFAULT_AUTH_TIMEOUT_MS 60000u

typedef struct XferSession XferSession;
typedef struct XferXencKekCache XferXencKekCache;
typedef enum { XFER_ROLE_SENDER = 1, XFER_ROLE_RECEIVER = 2 } XferRole;
typedef enum {
  XFER_STATE_IDLE = 0,
  XFER_STATE_HANDSHAKE = 1,
  XFER_STATE_AUTHENTICATING = 2,
  XFER_STATE_MANIFEST_SYNC = 3,
  XFER_STATE_TRANSFERRING = 4,
  XFER_STATE_PAUSED = 5,
  XFER_STATE_FINALIZING = 6,
  XFER_STATE_COMPLETED = 7,
  XFER_STATE_CANCELLED = 8,
  XFER_STATE_FAILED = 9
} XferState;
typedef enum {
  XFER_CRYPTO_NONE = 0,
  XFER_CRYPTO_TRANSIT = 1,
  XFER_CRYPTO_AT_REST = 2
} XferCryptoMode;
typedef enum { XFER_PAIR_SAS = 1, XFER_PAIR_QR = 2 } XferPairingMode;
typedef enum {
  XFER_CONFLICT_AUTO_RENAME = 0,
  XFER_CONFLICT_OVERWRITE = 1,
  XFER_CONFLICT_SKIP = 2,
  XFER_CONFLICT_ASK = 3
} XferConflictPolicy;
typedef enum {
  XFER_INTEGRITY_FULL_XXH3 = 0,
  XFER_INTEGRITY_FAST_TCP_ONLY = 1,
  XFER_INTEGRITY_AEAD_ONLY = 2
} XferIntegrityMode;
typedef enum { XFER_ON_ERR_FAIL_FAST = 0, XFER_ON_ERR_SKIP_AND_REPORT = 1 } XferErrorPolicy;
typedef enum {
  XFER_LOG_TRACE = 0,
  XFER_LOG_DEBUG = 1,
  XFER_LOG_INFO = 2,
  XFER_LOG_WARN = 3,
  XFER_LOG_ERROR = 4,
  XFER_LOG_FATAL = 5
} XferLogLevel;
typedef enum {
  XFER_EVT_STATE_CHANGED = 1,
  XFER_EVT_AUTH_SAS_READY = 2,
  XFER_EVT_CONFLICT_PROMPT = 3,
  XFER_EVT_FILE_WARNING = 4,
  XFER_EVT_SESSION_ENDED = 5
} XferEventType;

typedef struct {
  XferEventType type;
  XferState state;
  XferStatus status;
  uint32_t file_id;
  char path_utf8[512];
  char sas_code[8];
} XferEvent;
typedef void (*XferEventCallback)(const XferEvent *event, void *user_data);

typedef enum {
  XFER_SRC_FLAG_NONE = 0u,
  XFER_SRC_FLAG_SKIP_MTIME_CHECK = (1u << 0),
  XFER_SRC_FLAG_SKIP_STAT_SIZE_CHECK = (1u << 1)
} XferSourceFlags;

typedef struct {
  const char *rel_path;
  uint64_t file_size;
  int64_t mtime_ns;
  uint16_t mode_flags;
  bool is_dir;
} XferSourceEntry;

typedef struct {
  size_t struct_size;
  const XferSourceEntry *entries;
  size_t entry_count;
  uint32_t flags;
  XferStatus (*open_fd)(void *user_data, size_t entry_index, int *out_fd);
  void *user_data;
} XferSourceProvider;

typedef struct {
  size_t struct_size;
  XferRole role;
  const char *host;
  uint16_t port;
  const char *const *source_paths;
  size_t source_count;
  const char *dest_dir;
  const char *device_name;
  uint32_t slab_size;
  size_t pool_bytes;
  size_t max_manifest_bytes;
  uint16_t max_channels;
  uint64_t rate_limit_bps;
  XferCryptoMode crypto_mode;
  XferPairingMode pairing_mode;
  XferConflictPolicy conflict_policy;
  XferIntegrityMode integrity_mode;
  XferErrorPolicy error_policy;
  bool enable_lz4;
  bool enable_resume;
  const uint8_t *expected_peer_pubkey;
  const uint8_t *qr_psk;
  const uint8_t *at_rest_passphrase;
  size_t at_rest_passphrase_len;
  uint32_t auth_timeout_ms;
  XferEventCallback event_cb;
  void *event_user_data;
  void *custom_transport;
  const XferSourceProvider *source_provider;
  bool enable_bbr;
  bool enable_async_finalize;
} XferConfig;

typedef struct {
  XferState state;
  XferStatus last_error;
  uint64_t total_bytes;
  uint64_t wire_bytes_done;
  uint64_t disk_bytes_done;
  uint32_t total_files;
  uint32_t files_done;
  uint32_t files_skipped;
  uint32_t total_large_blocks;
  uint32_t large_blocks_done;
  uint64_t net_bps;
  uint64_t disk_bps;
  uint64_t eta_seconds;
  uint64_t elapsed_ms;
  uint32_t pool_used_large;
  uint32_t pool_used_small;
  uint32_t pool_total;
  uint16_t active_channels;
  uint64_t log_dropped;
  char sas_code[8];
  bool sas_valid;
  bool is_encrypted;
  bool is_at_rest;
  uint64_t prof_disk_ns;
  uint64_t prof_cpu_ns;
  uint64_t prof_crypto_ns;
  uint64_t prof_net_ns;
} XferStats;

typedef struct {
  uint64_t timestamp_ns;
  uint8_t level;
  uint8_t module_id;
  int32_t status_code;
  uint64_t arg_u64;
  char msg[192];
} XferLogEntry;
typedef struct {
  char host[128];
  uint16_t port;
  uint8_t pubkey[XFER_PUBKEY_BYTES];
  uint8_t qr_psk[XFER_QR_PSK_BYTES];
  char device_name[129];
} XferUriInfo;
typedef enum { XFER_VAULT_ENCRYPT = 1, XFER_VAULT_DECRYPT = 2 } XferVaultMode;
typedef void (*XferVaultProgressCb)(uint32_t files_done, uint32_t files_total, uint64_t bytes_done,
                                    uint64_t bytes_total, void *user_data);
typedef struct {
  size_t struct_size;
  uint32_t chunk_size;
  uint32_t argon2_mem_kib;
  uint32_t argon2_iters;
  uint32_t max_work_mem_kib;
  XferXencKekCache *kek_cache;
  XferVaultProgressCb progress_cb;
  void *progress_user_data;
  const volatile int *cancel_flag;
} XferVaultOpts;
XFER_C_END
#endif
