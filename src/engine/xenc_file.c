#include "math_safe.h"
#include "mem_safe.h"
#include "pal.h"
#include "xenc.h"

#include "xfer/xfer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
XFER_API XferStatus xferFileEncrypt(const char *src, const char *dst, const uint8_t *p, size_t pl,
                                    const XferVaultOpts *opts) {
  XferVaultOpts def;
  const XferVaultOpts *o = opts;
  XferPalFile *inf = NULL, *outf = NULL;
  XferPalFileStat fst;
  XferXencHeader hdr = {0};
  uint8_t hb[128], kek[32], fk[32], *buf = NULL;
  uint64_t off = 0, oo = 128, ci = 0;
  size_t wr = 0;
  XferStatus st;
  char tmp[4224];
  int tn;
  if (!src || !dst || (!p && pl)) {
    return XFER_ERR_INVALID_ARG;
  }
  if (!o) {
    xferVaultOptsInit(&def);
    o = &def;
  }
  tn = snprintf(tmp, sizeof(tmp), "%s.xfertmp", dst);
  if (tn <= 0 || (size_t)tn >= sizeof(tmp)) {
    return XFER_ERR_BUFFER_TOO_SMALL;
  }
  if ((st = xferPalFileOpen(&inf, src, XFER_OPEN_READ | XFER_OPEN_SEQUENTIAL)) != XFER_OK ||
      (st = xferPalFileStatHandle(inf, &fst)) != XFER_OK) {
    goto cl;
  }
  hdr.version = 1;
  hdr.argon2_lanes = 1;
  hdr.chunk_size = o->chunk_size ? o->chunk_size : XFER_SLAB_DEFAULT_BYTES;
  hdr.argon2_mem_kib = o->argon2_mem_kib ? o->argon2_mem_kib : 65536u;
  hdr.argon2_iters = o->argon2_iters ? o->argon2_iters : 3u;
  hdr.orig_file_size = fst.file_size;
  if (o->kek_cache && o->kek_cache->valid && o->kek_cache->mem_kib == hdr.argon2_mem_kib &&
      o->kek_cache->iters == hdr.argon2_iters) {
    memcpy(hdr.argon2_salt, o->kek_cache->salt, 16);
  } else if ((st = xferPalRandomBytes(hdr.argon2_salt, 16)) != XFER_OK) {
    goto cl;
  }
  if ((st = xferPalRandomBytes(hdr.wrap_nonce, 24)) != XFER_OK ||
      (st = xferPalRandomBytes(hdr.file_nonce_prefix, 12)) != XFER_OK ||
      (st = xferPalRandomBytes(fk, 32)) != XFER_OK ||
      (st = xferXencDeriveKek(kek, p, pl, hdr.argon2_salt, hdr.argon2_mem_kib, hdr.argon2_iters,
                              o->kek_cache)) != XFER_OK ||
      (st = xferXencWrapKey(&hdr, kek, fk)) != XFER_OK) {
    goto cl;
  }
  (void)xferXencEncodeHeader(hb, &hdr);
  if ((st = xferPalFileOpen(&outf, tmp,
                            XFER_OPEN_WRITE | XFER_OPEN_CREATE | XFER_OPEN_TRUNC |
                              XFER_OPEN_PRIVATE_MODE | XFER_OPEN_NO_FOLLOW)) != XFER_OK) {
    goto cl;
  }
  if ((st = xferPalFilePwrite(outf, &wr, hb, 128, 0, NULL)) != XFER_OK || wr != 128) {
    st = XFER_ERR_IO_WRITE;
    goto cl;
  }
  if (fst.file_size) {
    if (!(buf = malloc(hdr.chunk_size))) {
      st = XFER_ERR_NOMEM;
      goto cl;
    }
    while (off < fst.file_size) {
      size_t w_ = (fst.file_size - off > hdr.chunk_size) ? hdr.chunk_size
                                                         : (size_t)(fst.file_size - off),
             got = 0;
      uint8_t tag[16];
      if (o->cancel_flag && *o->cancel_flag) {
        st = XFER_ERR_CANCELLED;
        goto cl;
      }
      if ((st = xferPalFilePread(inf, &got, buf, w_, off, NULL)) != XFER_OK || got != w_) {
        st = XFER_ERR_IO_READ;
        goto cl;
      }
      xferXencLockChunk(buf, tag, hb, hdr.file_nonce_prefix, fk, ci++, (uint32_t)w_,
                        off + w_ == fst.file_size);
      if ((st = xferPalFilePwrite(outf, &wr, buf, w_, oo, NULL)) != XFER_OK || wr != w_) {
        st = XFER_ERR_IO_WRITE;
        goto cl;
      }
      oo += w_;
      if ((st = xferPalFilePwrite(outf, &wr, tag, 16, oo, NULL)) != XFER_OK || wr != 16) {
        st = XFER_ERR_IO_WRITE;
        goto cl;
      }
      oo += 16;
      off += w_;
    }
  }
  st = xferPalFileSync(outf);
  if (st == XFER_OK) {
    xferPalFileClose(outf);
    outf = NULL;
    st = xferPalFileRenameAtomic(tmp, dst, true);
  }
cl:
  xferMemZeroSecure(kek, 32);
  xferMemZeroSecure(fk, 32);
  free(buf);
  xferPalFileClose(inf);
  if (outf) {
    xferPalFileClose(outf);
  }
  if (st != XFER_OK) {
    (void)xferPalFileRemove(tmp);
  }
  return st;
}
XFER_API XferStatus xferFileDecrypt(const char *src, const char *dst, const uint8_t *p, size_t pl,
                                    const XferVaultOpts *opts) {
  XferVaultOpts def;
  const XferVaultOpts *o = opts;
  XferPalFile *inf = NULL, *outf = NULL;
  XferPalFileStat fst;
  XferXencHeader hdr;
  uint8_t hb[128], kek[32], fk[32], *buf = NULL;
  size_t got = 0, wr = 0;
  uint64_t ec = 0, es = 128, ci, io = 128, oo = 0;
  XferStatus st;
  char tmp[4224];
  int tn;
  if (!src || !dst || (!p && pl)) {
    return XFER_ERR_INVALID_ARG;
  }
  if (!o) {
    xferVaultOptsInit(&def);
    o = &def;
  }
  tn = snprintf(tmp, sizeof(tmp), "%s.xfertmp", dst);
  if (tn <= 0 || (size_t)tn >= sizeof(tmp)) {
    return XFER_ERR_BUFFER_TOO_SMALL;
  }
  if ((st = xferPalFileOpen(&inf, src, XFER_OPEN_READ | XFER_OPEN_SEQUENTIAL)) != XFER_OK ||
      (st = xferPalFileStatHandle(inf, &fst)) != XFER_OK) {
    goto cl;
  }
  if (fst.file_size < 128) {
    st = XFER_ERR_PROTO_MALFORMED;
    goto cl;
  }
  if ((st = xferPalFilePread(inf, &got, hb, 128, 0, NULL)) != XFER_OK || got != 128) {
    st = XFER_ERR_IO_READ;
    goto cl;
  }
  if ((st = xferXencDecodeHeader(&hdr, hb, o->max_work_mem_kib)) != XFER_OK) {
    goto cl;
  }
  if (hdr.orig_file_size) {
    (void)xferCeilDivU64(&ec, hdr.orig_file_size, hdr.chunk_size);
    es = 128 + hdr.orig_file_size + ec * 16;
  }
  if (fst.file_size != es) {
    st = XFER_ERR_PROTO_MALFORMED;
    goto cl;
  }
  if ((st = xferXencDeriveKek(kek, p, pl, hdr.argon2_salt, hdr.argon2_mem_kib, hdr.argon2_iters,
                              o->kek_cache)) != XFER_OK ||
      (st = xferXencUnwrapKey(fk, &hdr, kek)) != XFER_OK) {
    goto cl;
  }
  if ((st = xferPalFileOpen(
         &outf, tmp, XFER_OPEN_WRITE | XFER_OPEN_CREATE | XFER_OPEN_TRUNC | XFER_OPEN_NO_FOLLOW)) !=
      XFER_OK) {
    goto cl;
  }
  if (hdr.orig_file_size) {
    if (!(buf = malloc(hdr.chunk_size))) {
      st = XFER_ERR_NOMEM;
      goto cl;
    }
    for (ci = 0; ci < ec; ++ci) {
      size_t w_ = (hdr.orig_file_size - oo > hdr.chunk_size) ? hdr.chunk_size
                                                             : (size_t)(hdr.orig_file_size - oo);
      uint8_t tag[16];
      if (o->cancel_flag && *o->cancel_flag) {
        st = XFER_ERR_CANCELLED;
        goto cl;
      }
      if ((st = xferPalFilePread(inf, &got, buf, w_, io, NULL)) != XFER_OK || got != w_) {
        st = XFER_ERR_IO_READ;
        goto cl;
      }
      io += w_;
      if ((st = xferPalFilePread(inf, &got, tag, 16, io, NULL)) != XFER_OK || got != 16) {
        st = XFER_ERR_IO_READ;
        goto cl;
      }
      io += 16;
      if ((st = xferXencUnlockChunk(buf, tag, hb, hdr.file_nonce_prefix, fk, ci, (uint32_t)w_,
                                    ci + 1 == ec)) != XFER_OK) {
        goto cl;
      }
      if ((st = xferPalFilePwrite(outf, &wr, buf, w_, oo, NULL)) != XFER_OK || wr != w_) {
        st = XFER_ERR_IO_WRITE;
        goto cl;
      }
      oo += w_;
    }
  }
  st = xferPalFileSync(outf);
  if (st == XFER_OK) {
    xferPalFileClose(outf);
    outf = NULL;
    st = xferPalFileRenameAtomic(tmp, dst, true);
  }
cl:
  xferMemZeroSecure(kek, 32);
  xferMemZeroSecure(fk, 32);
  free(buf);
  xferPalFileClose(inf);
  if (outf) {
    xferPalFileClose(outf);
  }
  if (st != XFER_OK) {
    (void)xferPalFileRemove(tmp);
  }
  return st;
}
static XferStatus vWalk(XferVaultMode m, const char *sd, const char *dd, const uint8_t *p,
                        size_t pl, const XferVaultOpts *o, uint32_t *fd, uint32_t dp) {
  XferPalDirScan *sc = NULL;
  XferPalDirEntry e;
  bool done = false;
  XferStatus st;
  if (dp > 128) {
    return XFER_ERR_PATH_UNSAFE;
  }
  if ((st = xferPalDirCreateRecursive(dd, false)) != XFER_OK ||
      (st = xferPalDirScanOpen(&sc, sd)) != XFER_OK) {
    return st;
  }
  while (xferPalDirScanNext(sc, &e, &done) == XFER_OK && !done) {
    char sp[4200], d_p[4200];
    int n1, n2;
    if (o->cancel_flag && *o->cancel_flag) {
      st = XFER_ERR_CANCELLED;
      break;
    }
    if (e.is_symlink) {
      continue;
    }
    n1 = snprintf(sp, sizeof(sp), "%s/%s", sd, e.name);
    if (n1 <= 0 || (size_t)n1 >= sizeof(sp)) {
      st = XFER_ERR_BUFFER_TOO_SMALL;
      break;
    }
    if (e.is_dir) {
      n2 = snprintf(d_p, sizeof(d_p), "%s/%s", dd, e.name);
      if (n2 <= 0 || (size_t)n2 >= sizeof(d_p)) {
        st = XFER_ERR_BUFFER_TOO_SMALL;
        break;
      }
      if ((st = vWalk(m, sp, d_p, p, pl, o, fd, dp + 1)) != XFER_OK) {
        break;
      }
    } else if (e.is_regular) {
      if (m == XFER_VAULT_ENCRYPT) {
        n2 = snprintf(d_p, sizeof(d_p), "%s/%s.xferenc", dd, e.name);
        if (n2 <= 0 || (size_t)n2 >= sizeof(d_p)) {
          st = XFER_ERR_BUFFER_TOO_SMALL;
          break;
        }
        st = xferFileEncrypt(sp, d_p, p, pl, o);
      } else {
        size_t nl = strlen(e.name);
        if (nl > 8 && strcmp(e.name + nl - 8, ".xferenc") == 0) {
          char sn[256];
          memcpy(sn, e.name, nl - 8);
          sn[nl - 8] = '\0';
          n2 = snprintf(d_p, sizeof(d_p), "%s/%s", dd, sn);
          if (n2 <= 0 || (size_t)n2 >= sizeof(d_p)) {
            st = XFER_ERR_BUFFER_TOO_SMALL;
            break;
          }
          st = xferFileDecrypt(sp, d_p, p, pl, o);
        } else {
          continue;
        }
      }
      if (st != XFER_OK) {
        break;
      }
      (*fd)++;
      if (o->progress_cb) {
        o->progress_cb(*fd, 0, 0, 0, o->progress_user_data);
      }
    }
  }
  xferPalDirScanClose(sc);
  return st;
}
XFER_API XferStatus xferVaultRun(XferVaultMode m, const char *src, const char *dst,
                                 const uint8_t *p, size_t pl, const XferVaultOpts *opts) {
  XferVaultOpts loc;
  XferXencKekCache *oc = NULL;
  XferPalFileStat fst;
  uint32_t done = 0;
  XferStatus st;
  if (!src || !dst || (m != 1 && m != 2)) {
    return XFER_ERR_INVALID_ARG;
  }
  if (opts) {
    loc = *opts;
  } else {
    xferVaultOptsInit(&loc);
  }
  if (!loc.kek_cache) {
    if ((st = xferKekCacheCreate(&oc)) != XFER_OK) {
      return st;
    }
    loc.kek_cache = oc;
  }
  if ((st = xferPalPathStat(src, false, &fst)) != XFER_OK) {
    goto cl;
  }
  st = fst.is_dir ? vWalk(m, src, dst, p, pl, &loc, &done, 0)
                  : (fst.is_regular ? (m == 1 ? xferFileEncrypt(src, dst, p, pl, &loc)
                                              : xferFileDecrypt(src, dst, p, pl, &loc))
                                    : XFER_ERR_PATH_UNSAFE);
cl:
  xferKekCacheDestroy(oc);
  return st;
}
