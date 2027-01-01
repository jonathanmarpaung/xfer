#include "atomic.h"
#include "pal.h"
#include "state_store.h"

#include "xfer/xfer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <utest.h>

typedef struct {
  XferAtomicU32 done;
  XferSession *sess;
} EvCtx;

static const char *tmpDir(void) {
  const char *d = getenv("TEMP");
  if (d == NULL || d[0] == '\0') {
    d = getenv("TMPDIR");
  }
  return (d != NULL && d[0] != '\0') ? d : "/tmp";
}

static void onEv(const XferEvent *ev, void *ud) {
  EvCtx *c = (EvCtx *)ud;
  if (ev->type == XFER_EVT_AUTH_SAS_READY) {
    (void)xferSessionConfirmAuth(c->sess, true);
  } else if (ev->type == XFER_EVT_SESSION_ENDED) {
    xferAtomicStoreU32(&c->done, 1u, XFER_MO_RELEASE);
  }
}

static void mkF(const char *p, size_t n, uint8_t sd) {
  XferPalFile *f = NULL;
  uint8_t *b = (uint8_t *)malloc(n ? n : 1u);
  size_t i = 0u, wr = 0u;
  if (b == NULL) {
    return;
  }
  for (i = 0u; i < n; ++i) {
    b[i] = (uint8_t)(sd + (uint8_t)(i * 31u));
  }
  if (xferPalFileOpen(&f, p, XFER_OPEN_WRITE | XFER_OPEN_CREATE | XFER_OPEN_TRUNC) == XFER_OK) {
    if (n > 0u) {
      (void)xferPalFilePwrite(f, &wr, b, n, 0u, NULL);
    }
    xferPalFileClose(f);
  }
  free(b);
}

static bool eqF(const char *a, const char *b) {
  XferPalFile *fa = NULL, *fb = NULL;
  XferPalFileStat sa, sb;
  bool ok = false;
  if (xferPalFileOpen(&fa, a, XFER_OPEN_READ) == XFER_OK &&
      xferPalFileOpen(&fb, b, XFER_OPEN_READ) == XFER_OK &&
      xferPalFileStatHandle(fa, &sa) == XFER_OK && xferPalFileStatHandle(fb, &sb) == XFER_OK &&
      sa.file_size == sb.file_size) {
    uint8_t *ba = (uint8_t *)malloc(sa.file_size ? (size_t)sa.file_size : 1u);
    uint8_t *bb = (uint8_t *)malloc(sb.file_size ? (size_t)sb.file_size : 1u);
    size_t ra = 0u, rb = 0u;
    if (ba != NULL && bb != NULL &&
        (sa.file_size == 0u ||
         (xferPalFilePread(fa, &ra, ba, (size_t)sa.file_size, 0u, NULL) == XFER_OK &&
          xferPalFilePread(fb, &rb, bb, (size_t)sb.file_size, 0u, NULL) == XFER_OK &&
          memcmp(ba, bb, (size_t)sa.file_size) == 0))) {
      ok = true;
    }
    free(ba);
    free(bb);
  }
  xferPalFileClose(fa);
  xferPalFileClose(fb);
  return ok;
}

static int runE2e(XferCryptoMode cm, const char *tag) {
  const char *td = tmpDir();
  char sd[256], dd[256], f1[300], f2[300], f0[300], o1[320], o2[320], o0[320];
  const char *srcs[1];
  XferConfig rc, sc;
  XferSession *rs = NULL, *ss = NULL;
  EvCtx re = {{0u}, NULL}, se = {{0u}, NULL};
  uint16_t port = 0u;
  int tr = 0, ret = 0;
  XferStats rst, sst;

  (void)snprintf(sd, sizeof(sd), "%s/xe_%s_s", td, tag);
  (void)snprintf(dd, sizeof(dd), "%s/xe_%s_d", td, tag);
  (void)xferPalDirCreateRecursive(sd, false);
  (void)snprintf(f1, sizeof(f1), "%s/big.bin", sd);
  (void)snprintf(f2, sizeof(f2), "%s/sm.txt", sd);
  (void)snprintf(f0, sizeof(f0), "%s/e.dat", sd);
  (void)snprintf(o1, sizeof(o1), "%s/xe_%s_s/big.bin", dd, tag);
  (void)snprintf(o2, sizeof(o2), "%s/xe_%s_s/sm.txt", dd, tag);
  (void)snprintf(o0, sizeof(o0), "%s/xe_%s_s/e.dat", dd, tag);
  (void)xferPalFileRemove(o1);
  (void)xferPalFileRemove(o2);
  (void)xferPalFileRemove(o0);
  mkF(f1, 300000u, 0x11u);
  mkF(f2, 1234u, 0x22u);
  mkF(f0, 0u, 0u);

  xferConfigInitDefault(&rc);
  rc.role = XFER_ROLE_RECEIVER;
  rc.host = "127.0.0.1";
  rc.port = 0u;
  rc.dest_dir = dd;
  rc.slab_size = 262144u;
  rc.pool_bytes = 2097152u;
  rc.crypto_mode = cm;
  rc.event_cb = onEv;
  rc.event_user_data = &re;
  if (xferSessionCreate(&rs, &rc) != XFER_OK) {
    return 1;
  }
  re.sess = rs;
  if (xferSessionStart(rs) != XFER_OK || xferSessionGetBoundPort(rs, &port) != XFER_OK ||
      port == 0u) {
    xferSessionDestroy(rs);
    return 2;
  }

  srcs[0] = sd;
  xferConfigInitDefault(&sc);
  sc.role = XFER_ROLE_SENDER;
  sc.host = "127.0.0.1";
  sc.port = port;
  sc.source_paths = srcs;
  sc.source_count = 1u;
  sc.slab_size = 262144u;
  sc.pool_bytes = 2097152u;
  sc.crypto_mode = cm;
  sc.event_cb = onEv;
  sc.event_user_data = &se;
  if (xferSessionCreate(&ss, &sc) != XFER_OK) {
    xferSessionDestroy(rs);
    return 3;
  }
  se.sess = ss;
  if (xferSessionStart(ss) != XFER_OK) {
    xferSessionDestroy(ss);
    xferSessionDestroy(rs);
    return 4;
  }

  while ((!xferAtomicLoadU32(&re.done, XFER_MO_ACQUIRE) ||
          !xferAtomicLoadU32(&se.done, XFER_MO_ACQUIRE)) &&
         tr < 200) {
    xferPalSleepMs(20u);
    tr++;
  }
  (void)xferSessionGetStats(rs, &rst);
  (void)xferSessionGetStats(ss, &sst);
  if (rst.state != XFER_STATE_COMPLETED || sst.state != XFER_STATE_COMPLETED) {
    ret = 5;
  }
  xferSessionDestroy(ss);
  xferSessionDestroy(rs);
  if (ret != 0) {
    return ret;
  }
  return (eqF(f1, o1) && eqF(f2, o2) && eqF(f0, o0)) ? 0 : 6;
}

UTEST(e2e, plain) {
  ASSERT_EQ(runE2e(XFER_CRYPTO_NONE, "pl"), 0);
}

#if XFER_HAS_CRYPTO
UTEST(e2e, transit) {
  ASSERT_EQ(runE2e(XFER_CRYPTO_TRANSIT, "tr"), 0);
}
#endif

UTEST(state, roundtrip) {
  const char *td = tmpDir();
  char sp[256];
  XferBitmap *l1 = NULL, *s1 = NULL, *l2 = NULL, *s2 = NULL;
  XferStateMeta m = {true, false, {1u, 2u, 3u}, 0xBEEFULL, 262144u, 7u}, om;
  (void)snprintf(sp, sizeof(sp), "%s/xs.st", td);
  ASSERT_EQ(xferBitmapCreate(&l1, 20u), XFER_OK);
  ASSERT_EQ(xferBitmapCreate(&s1, 12u), XFER_OK);
  ASSERT_EQ(xferBitmapCreate(&l2, 20u), XFER_OK);
  ASSERT_EQ(xferBitmapCreate(&s2, 12u), XFER_OK);
  (void)xferBitmapSet(l1, 3u);
  (void)xferBitmapSet(s1, 9u);
  ASSERT_EQ(xferStateSave(sp, td, &m, l1, s1), XFER_OK);
  ASSERT_EQ(xferStateLoad(sp, m.transfer_key, 0xBEEFULL, 262144u, &om, l2, s2), XFER_OK);
  ASSERT_TRUE(om.clean_shutdown && xferBitmapGet(l2, 3u) && xferBitmapGet(s2, 9u));
  ASSERT_EQ(xferStateLoad(sp, m.transfer_key, 0xBEEFULL, 524288u, &om, l2, s2),
            XFER_ERR_PROTO_MALFORMED);
  xferBitmapDestroy(l1);
  xferBitmapDestroy(s1);
  xferBitmapDestroy(l2);
  xferBitmapDestroy(s2);
  (void)xferPalFileRemove(sp);
}

UTEST_MAIN()
