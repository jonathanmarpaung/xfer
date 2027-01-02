#define _GNU_SOURCE
#include "atomic.h"
#include "pal.h"

#include "xfer/xfer.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <utest.h>

typedef struct {
  XferAtomicU32 done;
  XferAtomicU32 conflicts_seen;
  XferConflictPolicy conflict_reply;
  XferSession *sess;
} EvCtx;

static void onEv(const XferEvent *ev, void *ud) {
  EvCtx *c = (EvCtx *)ud;
  if (ev->type == XFER_EVT_AUTH_SAS_READY) {
    (void)xferSessionConfirmAuth(c->sess, true);
  } else if (ev->type == XFER_EVT_CONFLICT_PROMPT) {
    (void)xferAtomicFetchAddU32(&c->conflicts_seen, 1u, XFER_MO_RELAXED);
    (void)xferSessionResolveConflict(c->sess, ev->file_id, c->conflict_reply);
  } else if (ev->type == XFER_EVT_SESSION_ENDED) {
    xferAtomicStoreU32(&c->done, 1u, XFER_MO_RELEASE);
  }
}

typedef struct {
  const char **real_paths;
  size_t count;
} ProvCtx;

static XferStatus openCb(void *ud, size_t idx, int *out_fd) {
  ProvCtx *pc = (ProvCtx *)ud;
  int fd;
  if (idx >= pc->count || !pc->real_paths[idx]) {
    return XFER_ERR_IO_NOT_FOUND;
  }
  fd = open(pc->real_paths[idx], O_RDONLY | O_CLOEXEC);
  if (fd < 0) {
    return XFER_ERR_IO_OPEN;
  }
  *out_fd = fd;
  return XFER_OK;
}

static void mkF(const char *p, size_t n, uint8_t sd) {
  XferPalFile *f = NULL;
  uint8_t *b = (uint8_t *)malloc(n ? n : 1u);
  size_t i, wr = 0u;
  for (i = 0u; i < n; ++i) {
    b[i] = (uint8_t)(sd + (uint8_t)(i * 17u));
  }
  if (xferPalFileOpen(&f, p, XFER_OPEN_WRITE | XFER_OPEN_CREATE | XFER_OPEN_TRUNC) == XFER_OK) {
    if (n) {
      (void)xferPalFilePwrite(f, &wr, b, n, 0u, NULL);
    }
    xferPalFileClose(f);
  }
  free(b);
}

UTEST(security, validate_at_rest_ask_and_aead_only_args) {
  XferConfig cfg;
  XferSession *s = NULL;
  const char *src[1] = {"/tmp/x"};
  xferConfigInitDefault(&cfg);
  cfg.role = XFER_ROLE_SENDER;
  cfg.host = "127.0.0.1";
  cfg.source_paths = src;
  cfg.source_count = 1u;
  cfg.crypto_mode = XFER_CRYPTO_AT_REST;
  ASSERT_EQ(xferSessionCreate(&s, &cfg), XFER_ERR_INVALID_ARG);
  ASSERT_TRUE(s == NULL);
  cfg.crypto_mode = XFER_CRYPTO_NONE;
  cfg.conflict_policy = XFER_CONFLICT_ASK;
  cfg.event_cb = NULL;
  ASSERT_EQ(xferSessionCreate(&s, &cfg), XFER_ERR_INVALID_ARG);
  ASSERT_TRUE(s == NULL);
  cfg.conflict_policy = XFER_CONFLICT_AUTO_RENAME;
  cfg.integrity_mode = XFER_INTEGRITY_AEAD_ONLY;
  ASSERT_EQ(xferSessionCreate(&s, &cfg), XFER_ERR_INVALID_ARG);
  ASSERT_TRUE(s == NULL);
}

UTEST(security, reject_both_sources_and_invalid_provider) {
  XferConfig cfg;
  XferSession *s = NULL;
  const char *src[1] = {"/tmp/x"};
  XferSourceEntry e = {"a.txt", 10u, 0, 0644u, false};
  XferSourceProvider prov = {sizeof(XferSourceProvider), &e, 1u, 0u, openCb, NULL};
  xferConfigInitDefault(&cfg);
  cfg.role = XFER_ROLE_SENDER;
  cfg.host = "127.0.0.1";
  cfg.crypto_mode = XFER_CRYPTO_NONE;
  cfg.source_paths = src;
  cfg.source_count = 1u;
  cfg.source_provider = &prov;
  ASSERT_EQ(xferSessionCreate(&s, &cfg), XFER_ERR_INVALID_ARG);
  cfg.source_paths = NULL;
  cfg.source_count = 0u;
  prov.open_fd = NULL;
  ASSERT_EQ(xferSessionCreate(&s, &cfg), XFER_ERR_INVALID_ARG);
  prov.open_fd = openCb;
  e.is_dir = true;
  e.file_size = 5u;
  ASSERT_EQ(xferSessionCreate(&s, &cfg), XFER_ERR_INVALID_ARG);
}

UTEST(security, wrap_fd_pipe_espipe) {
  int fds[2];
  XferPalFile *f = NULL;
  uint8_t buf[16];
  size_t got = 0u;
  ASSERT_EQ(pipe(fds), 0);
  ASSERT_EQ(xferPalFileWrapFd(&f, fds[0], XFER_OPEN_READ), XFER_OK);
  ASSERT_EQ(xferPalFilePread(f, &got, buf, sizeof(buf), 0u, NULL), XFER_ERR_NOT_SUPPORTED);
  xferPalFileClose(f);
  (void)close(fds[1]);
}

UTEST(security, tofu_fingerprint_deterministic) {
  uint8_t pk[32];
  char fp1[65], fp2[65];
  size_t i;
  for (i = 0u; i < 32u; ++i) {
    pk[i] = (uint8_t)(i + 1u);
  }
  ASSERT_EQ(xferPubkeyFingerprint(fp1, pk), XFER_OK);
  ASSERT_EQ(xferPubkeyFingerprint(fp2, pk), XFER_OK);
  ASSERT_EQ(strlen(fp1), 64u);
  ASSERT_STREQ(fp1, fp2);
}

UTEST(v2, conflict_ask_skip_and_fast_tcp_zc) {
  const char *f1 = "/tmp/xv2_cf.bin", *dd = "/tmp/xv2_cf_dst", *ex = "/tmp/xv2_cf_dst/xv2_cf.bin";
  const char *srcs[1] = {f1};
  XferConfig rc, sc;
  XferSession *rs = NULL, *ss = NULL;
  EvCtx re = {{0u}, {0u}, XFER_CONFLICT_SKIP, NULL}, se = {{0u}, {0u}, XFER_CONFLICT_SKIP, NULL};
  uint16_t port = 0u;
  int tr = 0;
  XferStats rst, sst;
  XferPalFileStat st;
  (void)xferPalDirCreateRecursive(dd, false);
  mkF(f1, 400000u, 0x11u);
  mkF(ex, 123u, 0x22u);

  xferConfigInitDefault(&rc);
  rc.role = XFER_ROLE_RECEIVER;
  rc.host = "127.0.0.1";
  rc.port = 0u;
  rc.dest_dir = dd;
  rc.slab_size = 262144u;
  rc.pool_bytes = 2097152u;
  rc.crypto_mode = XFER_CRYPTO_NONE;
  rc.enable_lz4 = false;
  rc.integrity_mode = XFER_INTEGRITY_FAST_TCP_ONLY;
  rc.conflict_policy = XFER_CONFLICT_ASK;
  rc.enable_resume = false;
  rc.event_cb = onEv;
  rc.event_user_data = &re;
  ASSERT_EQ(xferSessionCreate(&rs, &rc), XFER_OK);
  re.sess = rs;
  ASSERT_EQ(xferSessionStart(rs), XFER_OK);
  ASSERT_EQ(xferSessionGetBoundPort(rs, &port), XFER_OK);

  xferConfigInitDefault(&sc);
  sc.role = XFER_ROLE_SENDER;
  sc.host = "127.0.0.1";
  sc.port = port;
  sc.source_paths = srcs;
  sc.source_count = 1u;
  sc.slab_size = 262144u;
  sc.pool_bytes = 2097152u;
  sc.crypto_mode = XFER_CRYPTO_NONE;
  sc.enable_lz4 = false;
  sc.integrity_mode = XFER_INTEGRITY_FAST_TCP_ONLY;
  sc.event_cb = onEv;
  sc.event_user_data = &se;
  ASSERT_EQ(xferSessionCreate(&ss, &sc), XFER_OK);
  se.sess = ss;
  ASSERT_EQ(xferSessionStart(ss), XFER_OK);

  while ((!xferAtomicLoadU32(&re.done, XFER_MO_ACQUIRE) ||
          !xferAtomicLoadU32(&se.done, XFER_MO_ACQUIRE)) &&
         tr < 300) {
    xferPalSleepMs(20u);
    tr++;
  }
  (void)xferSessionGetStats(rs, &rst);
  (void)xferSessionGetStats(ss, &sst);
  xferSessionDestroy(ss);
  xferSessionDestroy(rs);
  ASSERT_EQ(rst.state, XFER_STATE_COMPLETED);
  ASSERT_EQ(sst.state, XFER_STATE_COMPLETED);
  ASSERT_EQ(xferAtomicLoadU32(&re.conflicts_seen, XFER_MO_ACQUIRE), 1u);
  ASSERT_EQ(rst.files_skipped, 1u);
  ASSERT_EQ(xferPalPathStat(ex, false, &st), XFER_OK);
  ASSERT_EQ(st.file_size, 123u);
  (void)xferPalFileRemove(ex);
}

#if XFER_HAS_CRYPTO
UTEST(v2, aead_only_and_tofu_peer_pk) {
  const char *f1 = "/tmp/xv2_ao.bin", *dd = "/tmp/xv2_ao_dst", *dstf = "/tmp/xv2_ao_dst/xv2_ao.bin";
  const char *srcs[1] = {f1};
  XferConfig rc, sc;
  XferSession *rs = NULL, *ss = NULL;
  EvCtx re = {{0u}, {0u}, XFER_CONFLICT_OVERWRITE, NULL},
        se = {{0u}, {0u}, XFER_CONFLICT_OVERWRITE, NULL};
  uint16_t port = 0u;
  uint8_t spk[32], rpk[32], got_pk[32], psk[16];
  bool valid = false;
  int tr = 0;
  XferStats rst, sst;
  XferPalFileStat st;

  (void)xferPalFileRemove(dstf);
  mkF(f1, 300000u, 0x55u);
  xferConfigInitDefault(&rc);
  rc.role = XFER_ROLE_RECEIVER;
  rc.host = "127.0.0.1";
  rc.port = 0u;
  rc.dest_dir = dd;
  rc.slab_size = 262144u;
  rc.pool_bytes = 2097152u;
  rc.crypto_mode = XFER_CRYPTO_TRANSIT;
  rc.integrity_mode = XFER_INTEGRITY_AEAD_ONLY;
  rc.enable_resume = false;
  rc.event_cb = onEv;
  rc.event_user_data = &re;
  ASSERT_EQ(xferSessionCreate(&rs, &rc), XFER_OK);
  re.sess = rs;
  ASSERT_EQ(xferSessionGetLocalPairingInfo(rs, rpk, psk), XFER_OK);
  ASSERT_EQ(xferSessionStart(rs), XFER_OK);
  ASSERT_EQ(xferSessionGetBoundPort(rs, &port), XFER_OK);

  xferConfigInitDefault(&sc);
  sc.role = XFER_ROLE_SENDER;
  sc.host = "127.0.0.1";
  sc.port = port;
  sc.source_paths = srcs;
  sc.source_count = 1u;
  sc.slab_size = 262144u;
  sc.pool_bytes = 2097152u;
  sc.crypto_mode = XFER_CRYPTO_TRANSIT;
  sc.integrity_mode = XFER_INTEGRITY_AEAD_ONLY;
  sc.event_cb = onEv;
  sc.event_user_data = &se;
  ASSERT_EQ(xferSessionCreate(&ss, &sc), XFER_OK);
  se.sess = ss;
  ASSERT_EQ(xferSessionGetLocalPairingInfo(ss, spk, psk), XFER_OK);
  ASSERT_EQ(xferSessionStart(ss), XFER_OK);

  while ((!xferAtomicLoadU32(&re.done, XFER_MO_ACQUIRE) ||
          !xferAtomicLoadU32(&se.done, XFER_MO_ACQUIRE)) &&
         tr < 300) {
    xferPalSleepMs(20u);
    tr++;
  }
  (void)xferSessionGetStats(rs, &rst);
  (void)xferSessionGetStats(ss, &sst);
  ASSERT_EQ(xferSessionGetPeerPubkey(ss, got_pk, &valid), XFER_OK);
  ASSERT_TRUE(valid);
  ASSERT_EQ(memcmp(got_pk, rpk, 32u), 0);
  ASSERT_EQ(xferSessionGetPeerPubkey(rs, got_pk, &valid), XFER_OK);
  ASSERT_TRUE(valid);
  ASSERT_EQ(memcmp(got_pk, spk, 32u), 0);
  xferSessionDestroy(ss);
  xferSessionDestroy(rs);
  ASSERT_EQ(rst.state, XFER_STATE_COMPLETED);
  ASSERT_EQ(sst.state, XFER_STATE_COMPLETED);
  ASSERT_EQ(xferPalPathStat(dstf, false, &st), XFER_OK);
  ASSERT_EQ(st.file_size, 300000u);
}

UTEST(v2, streaming_at_rest_e2e_and_decrypt) {
  const char *f1 = "/tmp/xv2_ar_big.bin", *f2 = "/tmp/xv2_ar_sm.txt", *f0 = "/tmp/xv2_ar_e.dat";
  const char *dd = "/tmp/xv2_ar_dst", *pass = "super-secret-v2";
  const char *srcs[3] = {f1, f2, f0};
  XferConfig rc, sc;
  XferSession *rs = NULL, *ss = NULL;
  EvCtx re = {{0u}, {0u}, XFER_CONFLICT_OVERWRITE, NULL},
        se = {{0u}, {0u}, XFER_CONFLICT_OVERWRITE, NULL};
  uint16_t port = 0u;
  int tr = 0;
  XferStats rst, sst;
  XferPalFileStat st;

  (void)xferPalFileRemove("/tmp/xv2_ar_dst/xv2_ar_big.bin.xferenc");
  (void)xferPalFileRemove("/tmp/xv2_ar_dst/xv2_ar_sm.txt.xferenc");
  (void)xferPalFileRemove("/tmp/xv2_ar_dst/xv2_ar_e.dat.xferenc");
  (void)xferPalFileRemove("/tmp/xv2_ar_dec_big.bin");
  (void)xferPalFileRemove("/tmp/xv2_ar_dec_sm.txt");
  (void)xferPalFileRemove("/tmp/xv2_ar_dec_e.dat");
  mkF(f1, 300000u, 0x77u);
  mkF(f2, 1234u, 0x88u);
  mkF(f0, 0u, 0u);

  xferConfigInitDefault(&rc);
  rc.role = XFER_ROLE_RECEIVER;
  rc.host = "127.0.0.1";
  rc.port = 0u;
  rc.dest_dir = dd;
  rc.slab_size = 262144u;
  rc.pool_bytes = 2097152u;
  rc.crypto_mode = XFER_CRYPTO_AT_REST;
  rc.enable_resume = false;
  rc.event_cb = onEv;
  rc.event_user_data = &re;
  ASSERT_EQ(xferSessionCreate(&rs, &rc), XFER_OK);
  re.sess = rs;
  ASSERT_EQ(xferSessionStart(rs), XFER_OK);
  ASSERT_EQ(xferSessionGetBoundPort(rs, &port), XFER_OK);

  xferConfigInitDefault(&sc);
  sc.role = XFER_ROLE_SENDER;
  sc.host = "127.0.0.1";
  sc.port = port;
  sc.source_paths = srcs;
  sc.source_count = 3u;
  sc.slab_size = 262144u;
  sc.pool_bytes = 2097152u;
  sc.crypto_mode = XFER_CRYPTO_AT_REST;
  sc.at_rest_passphrase = (const uint8_t *)pass;
  sc.at_rest_passphrase_len = strlen(pass);
  sc.event_cb = onEv;
  sc.event_user_data = &se;
  ASSERT_EQ(xferSessionCreate(&ss, &sc), XFER_OK);
  se.sess = ss;
  ASSERT_EQ(xferSessionStart(ss), XFER_OK);

  while ((!xferAtomicLoadU32(&re.done, XFER_MO_ACQUIRE) ||
          !xferAtomicLoadU32(&se.done, XFER_MO_ACQUIRE)) &&
         tr < 300) {
    xferPalSleepMs(20u);
    tr++;
  }
  (void)xferSessionGetStats(rs, &rst);
  (void)xferSessionGetStats(ss, &sst);
  xferSessionDestroy(ss);
  xferSessionDestroy(rs);
  ASSERT_EQ(rst.state, XFER_STATE_COMPLETED);
  ASSERT_EQ(sst.state, XFER_STATE_COMPLETED);

  ASSERT_EQ(xferFileDecrypt("/tmp/xv2_ar_dst/xv2_ar_big.bin.xferenc", "/tmp/xv2_ar_dec_big.bin",
                            (const uint8_t *)pass, strlen(pass), NULL),
            XFER_OK);
  ASSERT_EQ(xferFileDecrypt("/tmp/xv2_ar_dst/xv2_ar_sm.txt.xferenc", "/tmp/xv2_ar_dec_sm.txt",
                            (const uint8_t *)pass, strlen(pass), NULL),
            XFER_OK);
  ASSERT_EQ(xferFileDecrypt("/tmp/xv2_ar_dst/xv2_ar_e.dat.xferenc", "/tmp/xv2_ar_dec_e.dat",
                            (const uint8_t *)pass, strlen(pass), NULL),
            XFER_OK);
  ASSERT_EQ(xferPalPathStat("/tmp/xv2_ar_dec_big.bin", false, &st), XFER_OK);
  ASSERT_EQ(st.file_size, 300000u);
  ASSERT_EQ(xferPalPathStat("/tmp/xv2_ar_dec_sm.txt", false, &st), XFER_OK);
  ASSERT_EQ(st.file_size, 1234u);
  ASSERT_EQ(xferPalPathStat("/tmp/xv2_ar_dec_e.dat", false, &st), XFER_OK);
  ASSERT_EQ(st.file_size, 0u);
}
#endif

UTEST(provider, e2e_lazy_fd_and_fake_mtime) {
  const char *f1 = "/tmp/xp_big.bin", *f2 = "/tmp/xp_sm.txt", *f0 = "/tmp/xp_e.dat",
             *dd = "/tmp/xp_dst";
  const char *rpaths[4] = {f1, f2, f0, NULL};
  ProvCtx pctx = {rpaths, 4u};
  XferSourceEntry *entries = (XferSourceEntry *)calloc(4u, sizeof(XferSourceEntry));
  XferSourceProvider prov = {sizeof(XferSourceProvider),     entries, 4u,
                             XFER_SRC_FLAG_SKIP_MTIME_CHECK, openCb,  &pctx};
  XferConfig rc, sc;
  XferSession *rs = NULL, *ss = NULL;
  EvCtx re = {{0u}, {0u}, XFER_CONFLICT_OVERWRITE, NULL},
        se = {{0u}, {0u}, XFER_CONFLICT_OVERWRITE, NULL};
  uint16_t port = 0u;
  int tr = 0;
  XferStats rst, sst;
  XferPalFileStat st;

  (void)xferPalFileRemove("/tmp/xp_dst/sub/big.bin");
  (void)xferPalFileRemove("/tmp/xp_dst/sm.txt");
  (void)xferPalFileRemove("/tmp/xp_dst/empty.dat");
  mkF(f1, 300000u, 0x33u);
  mkF(f2, 1234u, 0x44u);
  mkF(f0, 0u, 0u);
  entries[0] = (XferSourceEntry){"sub/big.bin", 300000u, 123456789LL, 0644u, false};
  entries[1] = (XferSourceEntry){"sm.txt", 1234u, 0, 0644u, false};
  entries[2] = (XferSourceEntry){"empty.dat", 0u, 0, 0644u, false};
  entries[3] = (XferSourceEntry){"emptydir", 0u, 0, 0755u, true};

  xferConfigInitDefault(&rc);
  rc.role = XFER_ROLE_RECEIVER;
  rc.host = "127.0.0.1";
  rc.port = 0u;
  rc.dest_dir = dd;
  rc.slab_size = 262144u;
  rc.pool_bytes = 2097152u;
  rc.crypto_mode = XFER_CRYPTO_NONE;
  rc.enable_resume = false;
  rc.event_cb = onEv;
  rc.event_user_data = &re;
  ASSERT_EQ(xferSessionCreate(&rs, &rc), XFER_OK);
  re.sess = rs;
  ASSERT_EQ(xferSessionStart(rs), XFER_OK);
  ASSERT_EQ(xferSessionGetBoundPort(rs, &port), XFER_OK);

  xferConfigInitDefault(&sc);
  sc.role = XFER_ROLE_SENDER;
  sc.host = "127.0.0.1";
  sc.port = port;
  sc.source_provider = &prov;
  sc.slab_size = 262144u;
  sc.pool_bytes = 2097152u;
  sc.crypto_mode = XFER_CRYPTO_NONE;
  sc.event_cb = onEv;
  sc.event_user_data = &se;
  ASSERT_EQ(xferSessionCreate(&ss, &sc), XFER_OK);
  se.sess = ss;
  free(entries);

  ASSERT_EQ(xferSessionStart(ss), XFER_OK);
  while ((!xferAtomicLoadU32(&re.done, XFER_MO_ACQUIRE) ||
          !xferAtomicLoadU32(&se.done, XFER_MO_ACQUIRE)) &&
         tr < 300) {
    xferPalSleepMs(20u);
    tr++;
  }
  (void)xferSessionGetStats(rs, &rst);
  (void)xferSessionGetStats(ss, &sst);
  xferSessionDestroy(ss);
  xferSessionDestroy(rs);
  ASSERT_EQ(rst.state, XFER_STATE_COMPLETED);
  ASSERT_EQ(sst.state, XFER_STATE_COMPLETED);
  ASSERT_EQ(xferPalPathStat("/tmp/xp_dst/sub/big.bin", false, &st), XFER_OK);
  ASSERT_EQ(st.file_size, 300000u);
  ASSERT_EQ(xferPalPathStat("/tmp/xp_dst/emptydir", false, &st), XFER_OK);
  ASSERT_TRUE(st.is_dir);
}

UTEST_MAIN()
