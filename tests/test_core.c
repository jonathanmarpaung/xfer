#include "bitmap.h"
#include "codec.h"
#include "crypto_wrap.h"
#include "discovery_codec.h"
#include "hash.h"
#include "log_ring.h"
#include "manifest.h"
#include "math_safe.h"
#include "mem_safe.h"
#include "path_safe.h"
#include "pool.h"
#include "slab.h"
#include "spsc_ring.h"
#include "xenc.h"

#include "xfer/xfer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <utest.h>

UTEST(smoke, version_and_status) {
  uint32_t a = 0, b = 0, c = 0;
  xferVersionGet(&a, &b, &c);
  ASSERT_EQ(a, XFER_VERSION_MAJOR);
  ASSERT_EQ(b, XFER_VERSION_MINOR);
  ASSERT_EQ(c, XFER_VERSION_PATCH);
  xferVersionGet(NULL, NULL, NULL);
  ASSERT_STREQ(xferStatusString(XFER_OK), "XFER_OK");
  ASSERT_STREQ(xferStatusString((XferStatus)-9999), "XFER_ERR_UNKNOWN");
  ASSERT_TRUE(strlen(xferStatusHint(XFER_ERR_TIMEOUT)) > 10u);
}
UTEST(math_mem, overflow_align_entropy) {
  size_t s = 0, wr = 0;
  uint64_t u = 0;
  double h = 0;
  uint8_t z[1024] = {0}, sq[1024];
  size_t i;
  char dst[6];
  ASSERT_EQ(xferSafeAddSize(&s, SIZE_MAX, 1), XFER_ERR_OVERFLOW);
  ASSERT_EQ(xferSafeMulSize(&s, SIZE_MAX / 2 + 1, 2), XFER_ERR_OVERFLOW);
  ASSERT_EQ(xferSafeSubSize(&s, 2, 5), XFER_ERR_OVERFLOW);
  ASSERT_EQ(xferCeilDivU64(&u, UINT64_MAX, 10), XFER_OK);
  ASSERT_EQ(xferCeilDivU64(&u, 10, 0), XFER_ERR_INVALID_ARG);
  ASSERT_EQ(xferAlignUpSize(&s, 13, 4096), XFER_OK);
  ASSERT_EQ(s, 4096u);
  ASSERT_EQ(xferAlignUpSize(&s, 13, 3), XFER_ERR_INVALID_ARG);
  ASSERT_TRUE(xferMemIsAllZero(z + 1, 1021));
  ASSERT_EQ(xferMathEntropy(&h, z, 1024), XFER_OK);
  ASSERT_TRUE(h < 0.001);
  for (i = 0; i < 1024; ++i) {
    sq[i] = (uint8_t)i;
  }
  ASSERT_FALSE(xferMemIsAllZero(sq, 1024));
  ASSERT_EQ(xferMathEntropy(&h, sq, 1024), XFER_OK);
  ASSERT_TRUE(h > 7.9);
  ASSERT_EQ(xferStrCopy(dst, 6, "abcdefghi", &wr), XFER_ERR_BUFFER_TOO_SMALL);
  ASSERT_STREQ(dst, "abcde");
  xferSecureZero(sq, 1024);
  ASSERT_TRUE(xferMemIsAllZero(sq, 1024));
}
UTEST(pool, alignment_quota_double_free) {
  XferPool *p = NULL;
  XferBlock b1, b2, b3, dup;
  uint32_t lq = 0, sq = 0;
  ASSERT_EQ(xferPoolComputeQuotas(32, true, &lq, &sq), XFER_OK);
  ASSERT_EQ(lq, 30u);
  ASSERT_EQ(sq, 16u);
  ASSERT_EQ(xferPoolCreate(&p, 4096, 4, 2, 2), XFER_OK);
  ASSERT_EQ(xferPoolAcquire(p, &b1, XFER_LANE_LARGE), XFER_OK);
  ASSERT_EQ((uintptr_t)b1.data % 4096u, 0u);
  ASSERT_EQ(xferPoolAcquire(p, &b2, XFER_LANE_LARGE), XFER_OK);
  ASSERT_EQ(xferPoolAcquire(p, &b3, XFER_LANE_LARGE), XFER_ERR_WOULD_BLOCK);
  dup = b1;
  ASSERT_EQ(xferPoolRelease(p, &b1), XFER_OK);
  ASSERT_EQ(xferPoolRelease(p, &dup), XFER_ERR_INVALID_ARG);
  ASSERT_EQ(xferPoolRelease(p, &b2), XFER_OK);
  xferPoolDestroy(p);
}
UTEST(spsc_ring, fifo) {
  XferSpscRing *r = NULL;
  uint32_t v = 0, i;
  ASSERT_EQ(xferRingCreate(&r, 3, 4), XFER_ERR_INVALID_ARG);
  ASSERT_EQ(xferRingCreate(&r, 4, 4), XFER_OK);
  for (i = 1; i <= 4; ++i) {
    ASSERT_EQ(xferRingPush(r, &i), XFER_OK);
  }
  i = 9;
  ASSERT_EQ(xferRingPush(r, &i), XFER_ERR_WOULD_BLOCK);
  for (i = 1; i <= 4; ++i) {
    ASSERT_EQ(xferRingPop(r, &v), XFER_OK);
    ASSERT_EQ(v, i);
  }
  xferRingDestroy(r);
}
UTEST(bitmap, padding_mask) {
  XferBitmap *b = NULL;
  uint8_t raw[2] = {0xFF, 0xFF};
  uint32_t idx = 0;
  ASSERT_EQ(xferBitmapCreate(&b, 10), XFER_OK);
  ASSERT_EQ(xferBitmapDeserialize(b, raw, 2), XFER_OK);
  ASSERT_EQ(xferBitmapCountSet(b), 10u);
  ASSERT_FALSE(xferBitmapFindFirstClear(b, &idx));
  ASSERT_TRUE(xferBitmapClear(b, 7));
  ASSERT_TRUE(xferBitmapFindFirstClear(b, &idx));
  ASSERT_EQ(idx, 7u);
  xferBitmapDestroy(b);
}
UTEST(log_ring, drop_newest) {
  XferLogRing *r = NULL;
  XferLogEntry e;
  uint32_t i;
  ASSERT_EQ(xferLogCreate(&r, 4), XFER_OK);
  for (i = 0; i < 6; ++i) {
    xferLogPush(r, i, XFER_LOG_INFO, 1, 0, i, "hi");
  }
  ASSERT_EQ(xferLogDropped(r), 2u);
  for (i = 0; i < 4; ++i) {
    ASSERT_EQ(xferLogPop(r, &e), XFER_OK);
    ASSERT_EQ(e.arg_u64, i);
  }
  xferLogDestroy(r);
}
UTEST(codec_path_slab, security_checks) {
  XferSlabHeader sh = {0}, out;
  uint8_t buf[48], dbuf[40], raw[4096] = {0}, *wp = NULL;
  XferDataBind db = {2, 1, {0}, {0}}, dbo;
  char san[260];
  size_t wl = 0;
  const char ol[2] = {(char)0xC0, (char)0xAF};
  XferSlabDesc d = {1, 1, 1, 0, 4096, 1, 0, true};
  XferSlabPrepOpts o = {false, true, false, false, 7.2};
  sh.slab_type = 1;
  sh.channel_id = 1;
  sh.file_id = 1;
  sh.raw_size = 1024;
  sh.wire_size = 1024;
  sh.slab_seq = 1;
  sh.raw_xxh3 = 9;
  ASSERT_EQ(xferCodecEncodeSlab(buf, 48, &sh), XFER_OK);
  ASSERT_EQ(xferCodecDecodeSlab(&out, buf, 48, 4096), XFER_OK);
  sh.flags = XFER_SLAB_FLAG_NO_HASH | XFER_SLAB_FLAG_LZ4;
  sh.raw_xxh3 = 0;
  ASSERT_EQ(xferCodecValidateSlabFlags(&sh, 4096), XFER_ERR_PROTO_MALFORMED);
  sh.flags = XFER_SLAB_FLAG_NO_HASH | XFER_SLAB_FLAG_AEAD;
  sh.raw_xxh3 = 0;
  ASSERT_EQ(xferCodecValidateSlabFlags(&sh, 4096), XFER_OK);
  ASSERT_EQ(xferCodecEncodeDataBind(dbuf, 40, &db), XFER_OK);
  ASSERT_EQ(xferGetLe32(dbuf), XFER_MAGIC_DATA_BIND);
  ASSERT_EQ(xferCodecDecodeDataBind(&dbo, dbuf, 40), XFER_OK);
  ASSERT_EQ(dbo.channel_id, 2u);
  ASSERT_FALSE(xferPathIsValidUtf8(ol, 2));
  ASSERT_EQ(xferPathSanitizeSegment(&wl, san, 260, "..", 2, XFER_PATH_POSIX, NULL),
            XFER_ERR_PATH_UNSAFE);
  ASSERT_EQ(xferPathSanitizeSegment(&wl, san, 260, "con.txt", 7, XFER_PATH_WINDOWS, NULL), XFER_OK);
  ASSERT_STREQ(san, "_con.txt");
  ASSERT_EQ(xferSlabPrepareSend(&sh, &wp, &d, raw, NULL, 0, &o), XFER_OK);
  ASSERT_EQ(sh.wire_size, 0u);
  ASSERT_EQ(xferSlabVerifyAndDecode(&sh, raw, 4096, NULL, 0), XFER_OK);
}
UTEST(manifest_uri_xenc, roundtrip) {
  XferManifest *ms = NULL, *mr = NULL;
  XferManifestMeta m;
  uint8_t cb[65536];
  size_t rl = 0;
  uint32_t ci = 0, did = 0;
  bool dn = 0;
  uint8_t pk[32], psk[16], xh[128];
  char uri[512];
  XferUriInfo ui;
  XferXencHeader h = {0}, ho;
  size_t i;
  ASSERT_EQ(xferManifestCreate(&ms, 262144, false, 1048576), XFER_OK);
  ASSERT_EQ(xferManifestAddDir(ms, &did, 0, "docs", 4), XFER_OK);
  ASSERT_EQ(xferManifestAddFile(ms, NULL, did, "a.txt", 5, 100, 123, 0644), XFER_OK);
  ASSERT_EQ(xferManifestFinalize(ms, &m), XFER_OK);
  ASSERT_EQ(xferManifestBeginParse(&mr, &m, 262144, false, 1048576, XFER_PATH_WINDOWS), XFER_OK);
  while (!dn) {
    ASSERT_EQ(xferManifestWriteNextChunk(ms, cb, sizeof(cb), &rl, &ci, &dn), XFER_OK);
    if (rl) {
      ASSERT_EQ(xferManifestFeedChunk(mr, ci, cb, rl), XFER_OK);
    }
  }
  ASSERT_EQ(xferManifestFinishParse(mr), XFER_OK);
  ASSERT_EQ(xferManifestFileCount(mr), 1u);
  xferManifestDestroy(ms);
  xferManifestDestroy(mr);
  for (i = 0; i < 32; ++i) {
    pk[i] = (uint8_t)(i + 1);
  }
  for (i = 0; i < 16; ++i) {
    psk[i] = (uint8_t)(i + 0xA0);
  }
  ASSERT_EQ(xferUriEncode(uri, 512, NULL, "192.168.137.1", 47911, pk, psk, "My Laptop"), XFER_OK);
  ASSERT_EQ(xferUriDecode(&ui, uri), XFER_OK);
  ASSERT_STREQ(ui.device_name, "My Laptop");
  h.version = 1;
  h.argon2_lanes = 1;
  h.chunk_size = XFER_SLAB_DEFAULT_BYTES;
  h.argon2_mem_kib = 10485760u;
  h.argon2_iters = 3;
  ASSERT_EQ(xferXencEncodeHeader(xh, &h), XFER_OK);
  ASSERT_EQ(xferXencDecodeHeader(&ho, xh, 524288u), XFER_ERR_PROTO_MALFORMED);
}
#if XFER_HAS_CRYPTO
UTEST(crypto, sas_and_aead) {
  XferCryptoInitParams ps = {0}, pr = {0};
  XferCryptoCtx *cs = NULL, *cr = NULL;
  uint8_t ib[36], rb[52], rv[48], ct[36], crb[36], tag[16], pl[32];
  char ss[8] = {0}, sr[8] = {0};
  size_t i;
  ps.role = 1;
  ps.mode = 1;
  ps.pairing_mode = 1;
  pr.role = 2;
  pr.mode = 1;
  pr.pairing_mode = 1;
  for (i = 0; i < 32; ++i) {
    ps.local_sk[i] = (uint8_t)(i + 3);
    pr.local_sk[i] = (uint8_t)(i + 9);
  }
  ASSERT_EQ(xferCryptoCreate(&cs, &ps), XFER_OK);
  ASSERT_EQ(xferCryptoCreate(&cr, &pr), XFER_OK);
  ASSERT_EQ(xferCryptoSenderBuildInit(cs, ib), XFER_OK);
  ASSERT_EQ(xferCryptoRecvProcessInit(cr, ib, rb), XFER_OK);
  ASSERT_EQ(xferCryptoSenderProcessResp(cs, rb, rv, ss), XFER_OK);
  ASSERT_EQ(xferCryptoRecvProcessReveal(cr, rv, sr), XFER_OK);
  ASSERT_STREQ(ss, sr);
  ASSERT_EQ(xferCryptoBuildConfirm(cs, ct), XFER_OK);
  ASSERT_EQ(xferCryptoVerifyConfirm(cr, ct), XFER_OK);
  ASSERT_EQ(xferCryptoBuildConfirm(cr, crb), XFER_OK);
  ASSERT_EQ(xferCryptoVerifyConfirm(cs, crb), XFER_OK);
  memset(pl, 0x5A, 32);
  xferCryptoLock(cs, true, 2, 1, 1, ib, 36, pl, 32, tag);
  ASSERT_EQ(xferCryptoUnlock(cr, false, 2, 1, 1, ib, 36, pl, 32, tag), XFER_OK);
  ASSERT_EQ(pl[0], 0x5Au);
  tag[0] ^= 1;
  ASSERT_EQ(xferCryptoUnlock(cr, false, 2, 1, 1, ib, 36, pl, 32, tag), XFER_ERR_CRYPTO_AUTH_FAILED);
  xferCryptoDestroy(cs);
  xferCryptoDestroy(cr);
}
#endif
UTEST_MAIN()
