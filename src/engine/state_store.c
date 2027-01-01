#include "state_store.h"

#include "codec.h"
#include "hash.h"
#include "mem_safe.h"
#include "pal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
XferStatus xferStateSave(const char *sp, const char *pd, const XferStateMeta *m,
                         const XferBitmap *lbm, const XferBitmap *sbm) {
  char tmp[4224];
  size_t lb = xferBitmapByteSize(lbm), sb = xferBitmapByteSize(sbm), tot = 64 + lb + sb, wr = 0;
  uint8_t *buf = NULL;
  XferPalFile *f = NULL;
  XferHashState hs;
  XferStatus st = XFER_OK;
  int n;
  if (!sp || !m || !lbm || !sbm) {
    return XFER_ERR_INVALID_ARG;
  }
  n = snprintf(tmp, sizeof(tmp), "%s.tmp", sp);
  if (n <= 0 || (size_t)n >= sizeof(tmp)) {
    return XFER_ERR_BUFFER_TOO_SMALL;
  }
  if (!(buf = calloc(1, tot))) {
    return XFER_ERR_NOMEM;
  }
  xferPutLe32(buf, XFER_MAGIC_STATE);
  xferPutLe16(buf + 4, 1u);
  buf[6] = m->clean_shutdown ? 1 : 0;
  buf[7] = m->at_rest_enc ? 1 : 0;
  memcpy(buf + 8, m->transfer_key, 16);
  xferPutLe64(buf + 24, m->manifest_xxh3);
  xferPutLe32(buf + 32, m->slab_size);
  xferPutLe32(buf + 36, xferBitmapBitCount(lbm));
  xferPutLe32(buf + 40, xferBitmapBitCount(sbm));
  xferPutLe64(buf + 48, m->checkpoint_seq);
  if (lb && (st = xferBitmapSerialize(lbm, buf + 64, lb, NULL)) != XFER_OK) {
    goto cl;
  }
  if (sb && (st = xferBitmapSerialize(sbm, buf + 64 + lb, sb, NULL)) != XFER_OK) {
    goto cl;
  }
  (void)xferHashInit(&hs);
  xferHashUpdate(&hs, buf, 56);
  if (lb + sb) {
    xferHashUpdate(&hs, buf + 64, lb + sb);
  }
  xferPutLe64(buf + 56, xferHashFinal(&hs));
  if ((st = xferPalFileOpen(&f, tmp,
                            XFER_OPEN_WRITE | XFER_OPEN_CREATE | XFER_OPEN_TRUNC |
                              XFER_OPEN_PRIVATE_MODE | XFER_OPEN_NO_FOLLOW)) != XFER_OK) {
    goto cl;
  }
  if ((st = xferPalFilePwrite(f, &wr, buf, tot, 0, NULL)) != XFER_OK || wr != tot) {
    st = XFER_ERR_IO_WRITE;
    goto cl;
  }
  if ((st = xferPalFileSync(f)) != XFER_OK) {
    goto cl;
  }
  xferPalFileClose(f);
  f = NULL;
  if ((st = xferPalFileRenameAtomic(tmp, sp, true)) == XFER_OK && pd) {
    (void)xferPalDirSync(pd);
  }
cl:
  if (f) {
    xferPalFileClose(f);
    (void)xferPalFileRemove(tmp);
  }
  free(buf);
  return st;
}
XferStatus xferStateLoad(const char *sp, const uint8_t ek[16], uint64_t emh, uint32_t ess,
                         XferStateMeta *om, XferBitmap *lbm, XferBitmap *sbm) {
  XferPalFile *f = NULL;
  XferPalFileStat fs;
  uint8_t *buf = NULL;
  size_t got = 0, lb = xferBitmapByteSize(lbm), sb = xferBitmapByteSize(sbm), exp = 64 + lb + sb;
  XferHashState hs;
  XferStatus st;
  if (!sp || !om || !lbm || !sbm) {
    return XFER_ERR_INVALID_ARG;
  }
  if ((st = xferPalFileOpen(&f, sp, XFER_OPEN_READ | XFER_OPEN_NO_FOLLOW)) != XFER_OK) {
    return st;
  }
  if ((st = xferPalFileStatHandle(f, &fs)) != XFER_OK) {
    goto cl;
  }
  if (fs.file_size != exp) {
    st = XFER_ERR_PROTO_MALFORMED;
    goto cl;
  }
  if (!(buf = malloc(exp))) {
    st = XFER_ERR_NOMEM;
    goto cl;
  }
  if ((st = xferPalFilePread(f, &got, buf, exp, 0, NULL)) != XFER_OK || got != exp) {
    st = XFER_ERR_IO_READ;
    goto cl;
  }
  if (xferGetLe32(buf) != XFER_MAGIC_STATE || xferGetLe16(buf + 4) != 1u || xferGetLe32(buf + 44)) {
    st = XFER_ERR_PROTO_MALFORMED;
    goto cl;
  }
  (void)xferHashInit(&hs);
  xferHashUpdate(&hs, buf, 56);
  if (lb + sb) {
    xferHashUpdate(&hs, buf + 64, lb + sb);
  }
  if (xferHashFinal(&hs) != xferGetLe64(buf + 56)) {
    st = XFER_ERR_PROTO_CHECKSUM;
    goto cl;
  }
  if (!xferMemEqualConst(buf + 8, ek, 16) || xferGetLe64(buf + 24) != emh ||
      xferGetLe32(buf + 32) != ess || xferGetLe32(buf + 36) != xferBitmapBitCount(lbm) ||
      xferGetLe32(buf + 40) != xferBitmapBitCount(sbm)) {
    st = XFER_ERR_PROTO_MALFORMED;
    goto cl;
  }
  if ((st = xferBitmapDeserialize(lbm, buf + 64, lb)) != XFER_OK ||
      (st = xferBitmapDeserialize(sbm, buf + 64 + lb, sb)) != XFER_OK) {
    goto cl;
  }
  om->clean_shutdown = buf[6] != 0;
  om->at_rest_enc = (buf[7] & 1) != 0;
  memcpy(om->transfer_key, buf + 8, 16);
  om->manifest_xxh3 = emh;
  om->slab_size = ess;
  om->checkpoint_seq = xferGetLe64(buf + 48);
  st = XFER_OK;
cl:
  xferPalFileClose(f);
  free(buf);
  return st;
}
