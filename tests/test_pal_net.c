#include "pal.h"
#include "transport_dal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <utest.h>

typedef struct {
  XferListener *l;
  XferTransport *t;
  XferPalCancel *c;
  XferStatus st;
} AccArg;

static int accFn(void *p) {
  AccArg *a = (AccArg *)p;
  XferConn *c = NULL;
  a->st = a->t->ops->accept(a->l, &c, 5000u, a->c);
  if (c != NULL) {
    a->t->ops->closeConn(c);
  }
  return 0;
}

UTEST(pal, rng_file_cancel) {
  const char *td = getenv("TEMP");
  char p1[256], p2[256];
  uint8_t r1[16], r2[16], w[4] = {1u, 2u, 3u, 4u}, rd[4] = {0u};
  XferPalFile *f = NULL;
  size_t n = 0u;
  XferTransport *t = NULL;
  XferListener *l = NULL;
  XferPalCancel *c = NULL;
  XferPalThread *th = NULL;
  AccArg a;
  if (td == NULL || td[0] == '\0') {
    td = getenv("TMPDIR");
  }
  if (td == NULL || td[0] == '\0') {
    td = "/tmp";
  }
  (void)snprintf(p1, sizeof(p1), "%s/xt1.tmp", td);
  (void)snprintf(p2, sizeof(p2), "%s/xt2.bin", td);
  ASSERT_EQ(xferPalInit(), XFER_OK);
  ASSERT_EQ(xferPalRandomBytes(r1, 16u), XFER_OK);
  ASSERT_EQ(xferPalRandomBytes(r2, 16u), XFER_OK);
  ASSERT_NE(memcmp(r1, r2, 16u), 0);
  ASSERT_EQ(
    xferPalFileOpen(&f, p1,
                    XFER_OPEN_WRITE | XFER_OPEN_CREATE | XFER_OPEN_TRUNC | XFER_OPEN_PRIVATE_MODE),
    XFER_OK);
  ASSERT_EQ(xferPalFilePwrite(f, &n, w, 4u, 0u, NULL), XFER_OK);
  ASSERT_EQ(xferPalFileSync(f), XFER_OK);
  xferPalFileClose(f);
  ASSERT_EQ(xferPalFileRenameAtomic(p1, p2, true), XFER_OK);
  ASSERT_EQ(xferPalFileOpen(&f, p2, XFER_OPEN_READ), XFER_OK);
  ASSERT_EQ(xferPalFilePread(f, &n, rd, 4u, 0u, NULL), XFER_OK);
  xferPalFileClose(f);
  ASSERT_EQ(memcmp(w, rd, 4u), 0);
  (void)xferPalFileRemove(p2);
  ASSERT_EQ(xferTransportTcpCreate(&t), XFER_OK);
  ASSERT_EQ(xferPalCancelCreate(&c), XFER_OK);
  ASSERT_EQ(t->ops->listen(t, &l, "127.0.0.1", 0u), XFER_OK);
  a = (AccArg){l, t, c, XFER_OK};
  ASSERT_EQ(xferPalThreadCreate(&th, accFn, &a, "ta"), XFER_OK);
  xferPalSleepMs(20u);
  xferPalCancelTrigger(c);
  ASSERT_EQ(xferPalThreadJoin(th, NULL), XFER_OK);
  ASSERT_EQ(a.st, XFER_ERR_CANCELLED);
  t->ops->closeListener(l);
  t->ops->destroy(t);
  xferPalCancelDestroy(c);
  xferPalShutdown();
}

UTEST_MAIN()
