#define _GNU_SOURCE
#include "atomic.h"
#include "gui_json.h"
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
  XferSession *sess;
} EvCtx;

static void onEv(const XferEvent *ev, void *ud) {
  EvCtx *c = (EvCtx *)ud;
  if (ev->type == XFER_EVT_AUTH_SAS_READY) {
    (void)xferSessionConfirmAuth(c->sess, true);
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
  size_t i, wr = 0;
  for (i = 0; i < n; ++i) {
    b[i] = (uint8_t)(sd + (uint8_t)(i * 17u));
  }
  if (xferPalFileOpen(&f, p, XFER_OPEN_WRITE | XFER_OPEN_CREATE | XFER_OPEN_TRUNC) == XFER_OK) {
    if (n) {
      (void)xferPalFilePwrite(f, &wr, b, n, 0, NULL);
    }
    xferPalFileClose(f);
  }
  free(b);
}

UTEST(security, reject_at_rest_and_ask_policy) {
  XferConfig cfg;
  XferSession *s = NULL;
  const char *src[1] = {"/tmp/x"};
  xferConfigInitDefault(&cfg);
  cfg.role = XFER_ROLE_SENDER;
  cfg.host = "127.0.0.1";
  cfg.source_paths = src;
  cfg.source_count = 1;
  cfg.crypto_mode = XFER_CRYPTO_AT_REST;
  ASSERT_EQ(xferSessionCreate(&s, &cfg), XFER_ERR_NOT_SUPPORTED);
  ASSERT_TRUE(s == NULL);
  cfg.crypto_mode = XFER_CRYPTO_NONE;
  cfg.conflict_policy = XFER_CONFLICT_ASK;
  ASSERT_EQ(xferSessionCreate(&s, &cfg), XFER_ERR_NOT_SUPPORTED);
  ASSERT_TRUE(s == NULL);
}

UTEST(security, reject_both_sources_and_invalid_provider) {
  XferConfig cfg;
  XferSession *s = NULL;
  const char *src[1] = {"/tmp/x"};
  XferSourceEntry e = {"a.txt", 10, 0, 0644, false};
  XferSourceProvider prov = {sizeof(XferSourceProvider), &e, 1, 0, openCb, NULL};
  xferConfigInitDefault(&cfg);
  cfg.role = XFER_ROLE_SENDER;
  cfg.host = "127.0.0.1";
  cfg.crypto_mode = XFER_CRYPTO_NONE;
  cfg.source_paths = src;
  cfg.source_count = 1;
  cfg.source_provider = &prov;
  ASSERT_EQ(xferSessionCreate(&s, &cfg), XFER_ERR_INVALID_ARG);
  cfg.source_paths = NULL;
  cfg.source_count = 0;
  prov.open_fd = NULL;
  ASSERT_EQ(xferSessionCreate(&s, &cfg), XFER_ERR_INVALID_ARG);
  prov.open_fd = openCb;
  e.is_dir = true;
  e.file_size = 5;
  ASSERT_EQ(xferSessionCreate(&s, &cfg), XFER_ERR_INVALID_ARG);
}

UTEST(security, wrap_fd_pipe_espipe) {
  int fds[2];
  XferPalFile *f = NULL;
  uint8_t buf[16];
  size_t got = 0;
  ASSERT_EQ(pipe(fds), 0);
  ASSERT_EQ(xferPalFileWrapFd(&f, fds[0], XFER_OPEN_READ), XFER_OK);
  ASSERT_EQ(xferPalFilePread(f, &got, buf, sizeof(buf), 0, NULL), XFER_ERR_NOT_SUPPORTED);
  xferPalFileClose(f);
  (void)close(fds[1]);
}

UTEST(security, gui_json_string_aware) {
  char out[64];
  const char *j =
    "[{\"name\":\"hello \\\"target\\\":\\\"evil\\\"\",\"target\":\"10.0.0.5:47911\"}]";
  ASSERT_TRUE(guiJsonGetStr(j, "target", out, sizeof(out)));
  ASSERT_STREQ(out, "10.0.0.5:47911");
  ASSERT_FALSE(
    guiJsonGetStr("[{\"note\":\"\\\"missing\\\":\\\"x\\\"\"}]", "missing", out, sizeof(out)));
}

UTEST(provider, e2e_lazy_fd_and_fake_mtime) {
  const char *f1 = "/tmp/xp_big.bin", *f2 = "/tmp/xp_sm.txt", *f0 = "/tmp/xp_e.dat";
  const char *dd = "/tmp/xp_dst";
  const char *rpaths[4] = {f1, f2, f0, NULL};
  ProvCtx pctx = {rpaths, 4};
  XferSourceEntry *entries = (XferSourceEntry *)calloc(4, sizeof(XferSourceEntry));
  XferSourceProvider prov = {sizeof(XferSourceProvider),     entries, 4,
                             XFER_SRC_FLAG_SKIP_MTIME_CHECK, openCb,  &pctx};
  XferConfig rc, sc;
  XferSession *rs = NULL, *ss = NULL;
  EvCtx re = {{0u}, NULL}, se = {{0u}, NULL};
  uint16_t port = 0;
  int tr = 0;
  XferStats rst, sst;
  XferPalFileStat st;

  (void)xferPalFileRemove("/tmp/xp_dst/sub/big.bin");
  (void)xferPalFileRemove("/tmp/xp_dst/sm.txt");
  (void)xferPalFileRemove("/tmp/xp_dst/empty.dat");
  mkF(f1, 300000u, 0x33u);
  mkF(f2, 1234u, 0x44u);
  mkF(f0, 0u, 0u);

  entries[0] = (XferSourceEntry){"sub/big.bin", 300000u, 123456789LL, 0644, false};
  entries[1] = (XferSourceEntry){"sm.txt", 1234u, 0, 0644, false};
  entries[2] = (XferSourceEntry){"empty.dat", 0u, 0, 0644, false};
  entries[3] = (XferSourceEntry){"emptydir", 0u, 0, 0755, true};

  xferConfigInitDefault(&rc);
  rc.role = XFER_ROLE_RECEIVER;
  rc.host = "127.0.0.1";
  rc.port = 0;
  rc.dest_dir = dd;
  rc.slab_size = 262144u;
  rc.pool_bytes = 2097152u;
  rc.crypto_mode = XFER_CRYPTO_NONE;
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
         tr < 200) {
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
