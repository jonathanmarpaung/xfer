#include "manifest.h"

#include "hash.h"
#include "math_safe.h"
#include "path_safe.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct AB {
  struct AB *next;
  size_t cap, used;
  uint8_t data[1];
} AB;
struct XferManifest {
  uint32_t ss, sth, osf, dc, dcap, fc, fcap, tlb, ed, ef, ec, dci, dlb;
  bool ar, fin, par;
  size_t mm, um;
  uint64_t tdb, trb, mh, drb, ddb;
  XferDirEntry *dirs;
  XferFileEntry *files;
  AB *ah;
  XferManifestMeta exp;
  XferHashState dh;
};
static XferStatus aStr(XferManifest *m, const char *s, size_t l, char **o) {
  size_t nd = l + 1u;
  AB *b = m->ah;
  if (!b || b->cap - b->used < nd) {
    size_t bc = nd > 65536u ? nd : 65536u, as = 0u, nu = 0u;
    if (xferSafeAddSize(&as, sizeof(AB), bc) != XFER_OK) {
      return XFER_ERR_OVERFLOW;
    }
    if (xferSafeAddSize(&nu, m->um, as) != XFER_OK || nu > m->mm) {
      return XFER_ERR_PROTO_TOO_LARGE;
    }
    if (!(b = malloc(as))) {
      return XFER_ERR_NOMEM;
    }
    b->next = m->ah;
    b->cap = bc;
    b->used = 0u;
    m->ah = b;
    m->um = nu;
  }
  memcpy(b->data + b->used, s, l);
  b->data[b->used + l] = '\0';
  *o = (char *)(b->data + b->used);
  b->used += nd;
  return XFER_OK;
}
static bool hasNm(const XferManifest *m, uint32_t pid, const char *nm, size_t l) {
  uint32_t i;
  for (i = 0; i < m->dc; ++i) {
    if (m->dirs[i].parent_dir_id == pid &&
        xferPathEqNoCaseAscii(m->dirs[i].name, m->dirs[i].name_len, nm, l)) {
      return true;
    }
  }
  for (i = 0; i < m->fc; ++i) {
    if (m->files[i].parent_dir_id == pid &&
        xferPathEqNoCaseAscii(m->files[i].name, m->files[i].name_len, nm, l)) {
      return true;
    }
  }
  return false;
}
static XferStatus resU(const XferManifest *m, uint32_t pid, const char *san, size_t sl, char *ob,
                       size_t oc, size_t *ol) {
  uint32_t n = 1u;
  if (!hasNm(m, pid, san, sl)) {
    if (sl + 1u > oc) {
      return XFER_ERR_BUFFER_TOO_SMALL;
    }
    memcpy(ob, san, sl + 1u);
    *ol = sl;
    return XFER_OK;
  }
  while (n < 1000000u) {
    char suf[32];
    size_t cl = 0u;
    XferStatus st;
    (void)snprintf(suf, sizeof(suf), "_xfer_c%u", n++);
    if ((st = xferPathWithSuffix(&cl, ob, oc, san, sl, suf, 255u)) != XFER_OK) {
      return st;
    }
    if (!hasNm(m, pid, ob, cl)) {
      *ol = cl;
      return XFER_OK;
    }
  }
  return XFER_ERR_MANIFEST_INVALID;
}
XferStatus xferManifestCreate(XferManifest **om, uint32_t ss, bool ar, size_t mm) {
  XferManifest *m;
  if (!om || !xferIsPow2U32(ss) || ss < XFER_SLAB_MIN_BYTES || ss > XFER_SLAB_MAX_BYTES) {
    return XFER_ERR_INVALID_ARG;
  }
  *om = NULL;
  if (!(m = calloc(1u, sizeof(XferManifest)))) {
    return XFER_ERR_NOMEM;
  }
  m->ss = ss;
  m->sth = xferEffectiveSmallThreshold(ss);
  m->ar = ar;
  m->mm = mm ? mm : XFER_MANIFEST_DEFAULT_MAX_BYTES;
  if (m->mm > XFER_MANIFEST_HARD_MAX_BYTES) {
    m->mm = XFER_MANIFEST_HARD_MAX_BYTES;
  }
  m->um = sizeof(XferManifest);
  *om = m;
  return XFER_OK;
}
void xferManifestDestroy(XferManifest *m) {
  AB *b;
  if (!m) {
    return;
  }
  b = m->ah;
  while (b) {
    AB *nx = b->next;
    free(b);
    b = nx;
  }
  free(m->dirs);
  free(m->files);
  free(m);
}
static XferStatus growD(XferManifest *m) {
  uint32_t nc = m->dcap ? m->dcap * 2u : 64u;
  size_t nb = 0u, ob = m->dcap * sizeof(XferDirEntry);
  XferDirEntry *a;
  if (nc < m->dcap || xferSafeMulSize(&nb, nc, sizeof(XferDirEntry)) != XFER_OK) {
    return XFER_ERR_OVERFLOW;
  }
  if (m->um - ob + nb > m->mm) {
    return XFER_ERR_PROTO_TOO_LARGE;
  }
  if (!(a = realloc(m->dirs, nb))) {
    return XFER_ERR_NOMEM;
  }
  m->dirs = a;
  m->um = m->um - ob + nb;
  m->dcap = nc;
  return XFER_OK;
}
static XferStatus growF(XferManifest *m) {
  uint32_t nc = m->fcap ? m->fcap * 2u : 128u;
  size_t nb = 0u, ob = m->fcap * sizeof(XferFileEntry);
  XferFileEntry *a;
  if (nc < m->fcap || xferSafeMulSize(&nb, nc, sizeof(XferFileEntry)) != XFER_OK) {
    return XFER_ERR_OVERFLOW;
  }
  if (m->um - ob + nb > m->mm) {
    return XFER_ERR_PROTO_TOO_LARGE;
  }
  if (!(a = realloc(m->files, nb))) {
    return XFER_ERR_NOMEM;
  }
  m->files = a;
  m->um = m->um - ob + nb;
  m->fcap = nc;
  return XFER_OK;
}
XferStatus xferManifestAddDir(XferManifest *m, uint32_t *od, uint32_t pid, const char *nm,
                              uint16_t nl) {
  uint8_t d = 1u;
  char *ss = NULL;
  XferStatus st;
  if (!m || m->fin || m->par || !nm || !nl || nl > 255u) {
    return XFER_ERR_INVALID_ARG;
  }
  if (pid > m->dc) {
    return XFER_ERR_MANIFEST_INVALID;
  }
  if (pid) {
    d = (uint8_t)(m->dirs[pid - 1].depth + 1u);
    if (d > 128u) {
      return XFER_ERR_PATH_UNSAFE;
    }
  }
  if (m->dc == m->dcap && (st = growD(m)) != XFER_OK) {
    return st;
  }
  if ((st = aStr(m, nm, nl, &ss)) != XFER_OK) {
    return st;
  }
  m->dirs[m->dc] = (XferDirEntry){m->dc + 1u, pid, nl, d, ss};
  m->dc++;
  m->trb += 10u + nl;
  if (od) {
    *od = m->dc;
  }
  return XFER_OK;
}
XferStatus xferManifestAddFile(XferManifest *m, uint32_t *of, uint32_t pid, const char *nm,
                               uint16_t nl, uint64_t fsz, int64_t mt, uint16_t mf) {
  uint32_t fb = 0u, bc = 0u;
  char *ss = NULL, uq[256], rn[256];
  size_t ul = 0u;
  XferStatus st;
  if (!m || m->fin || m->par || !nm || !nl || nl > 255u || pid > m->dc) {
    return XFER_ERR_INVALID_ARG;
  }
  memcpy(rn, nm, nl);
  rn[nl] = '\0';
  if ((st = resU(m, pid, rn, nl, uq, sizeof(uq), &ul)) != XFER_OK) {
    return st;
  }
  if (fsz >= m->sth) {
    uint64_t c64 = 0u;
    uint32_t nt = 0u;
    if (xferCeilDivU64(&c64, fsz, m->ss) != XFER_OK || c64 > UINT32_MAX) {
      return XFER_ERR_OVERFLOW;
    }
    bc = (uint32_t)c64;
    if (xferSafeAddU32(&nt, m->tlb, bc) != XFER_OK) {
      return XFER_ERR_OVERFLOW;
    }
    fb = m->tlb;
    m->tlb = nt;
  }
  if (m->fc == m->fcap && (st = growF(m)) != XFER_OK) {
    return st;
  }
  if ((st = aStr(m, uq, ul, &ss)) != XFER_OK) {
    return st;
  }
  if (xferSafeAddU64(&m->tdb, m->tdb, fsz) != XFER_OK) {
    return XFER_ERR_OVERFLOW;
  }
  m->files[m->fc] = (XferFileEntry){m->fc + 1u, pid, fsz, mt, mf, (uint16_t)ul, fb, bc, ss};
  m->fc++;
  m->trb += 36u + ul;
  if (of) {
    *of = m->fc;
  }
  return XFER_OK;
}
XferStatus xferManifestFinalize(XferManifest *m, XferManifestMeta *om) {
  XferHashState hs;
  uint8_t h[36];
  uint32_t i, cc, ch = 0u;
  size_t cur = 0u;
  if (!m || m->par) {
    return XFER_ERR_INVALID_ARG;
  }
  if (m->trb > m->mm) {
    return XFER_ERR_PROTO_TOO_LARGE;
  }
  cc = m->ss > XFER_SLAB_DEFAULT_BYTES ? XFER_SLAB_DEFAULT_BYTES : m->ss;
  (void)xferHashInit(&hs);
  for (i = 0; i < m->dc; ++i) {
    const XferDirEntry *d = &m->dirs[i];
    size_t e = 10u + d->name_len;
    if (cur + e > cc) {
      ch++;
      cur = 0u;
    }
    cur += e;
    xferPutLe32(h, d->dir_id);
    xferPutLe32(h + 4, d->parent_dir_id);
    xferPutLe16(h + 8, d->name_len);
    xferHashUpdate(&hs, h, 10u);
    xferHashUpdate(&hs, d->name, d->name_len);
  }
  for (i = 0; i < m->fc; ++i) {
    const XferFileEntry *f = &m->files[i];
    size_t e = 36u + f->name_len;
    if (cur + e > cc) {
      ch++;
      cur = 0u;
    }
    cur += e;
    xferPutLe32(h, f->file_id);
    xferPutLe32(h + 4, f->parent_dir_id);
    xferPutLe64(h + 8, f->file_size);
    xferPutLe64(h + 16, (uint64_t)f->mtime_ns);
    xferPutLe16(h + 24, f->mode_flags);
    xferPutLe16(h + 26, f->name_len);
    xferPutLe32(h + 28, f->first_block_idx);
    xferPutLe32(h + 32, f->block_count);
    xferHashUpdate(&hs, h, 36u);
    xferHashUpdate(&hs, f->name, f->name_len);
  }
  if (cur) {
    ch++;
  }
  m->mh = xferHashFinal(&hs);
  m->fin = true;
  m->ed = m->ef = m->ec = 0u;
  if (om) {
    *om = (XferManifestMeta){m->dc, m->fc, m->tlb, ch, m->trb, m->tdb, m->mh};
  }
  return XFER_OK;
}
XferStatus xferManifestWriteNextChunk(XferManifest *m, uint8_t *cb, size_t cc, size_t *orl,
                                      uint32_t *oci, bool *od) {
  size_t cur = 0u;
  if (!m || !m->fin || m->par || !cb || !orl || !oci || !od) {
    return XFER_ERR_INVALID_ARG;
  }
  if (cc > XFER_SLAB_DEFAULT_BYTES) {
    cc = XFER_SLAB_DEFAULT_BYTES;
  }
  if (cc > m->ss) {
    cc = m->ss;
  }
  while (m->ed < m->dc) {
    const XferDirEntry *d = &m->dirs[m->ed];
    size_t e = 10u + d->name_len;
    if (cur + e > cc) {
      break;
    }
    xferPutLe32(cb + cur, d->dir_id);
    xferPutLe32(cb + cur + 4, d->parent_dir_id);
    xferPutLe16(cb + cur + 8, d->name_len);
    memcpy(cb + cur + 10u, d->name, d->name_len);
    cur += e;
    m->ed++;
  }
  if (m->ed == m->dc) {
    while (m->ef < m->fc) {
      const XferFileEntry *f = &m->files[m->ef];
      size_t e = 36u + f->name_len;
      if (cur + e > cc) {
        break;
      }
      xferPutLe32(cb + cur, f->file_id);
      xferPutLe32(cb + cur + 4, f->parent_dir_id);
      xferPutLe64(cb + cur + 8, f->file_size);
      xferPutLe64(cb + cur + 16, (uint64_t)f->mtime_ns);
      xferPutLe16(cb + cur + 24, f->mode_flags);
      xferPutLe16(cb + cur + 26, f->name_len);
      xferPutLe32(cb + cur + 28, f->first_block_idx);
      xferPutLe32(cb + cur + 32, f->block_count);
      memcpy(cb + cur + 36u, f->name, f->name_len);
      cur += e;
      m->ef++;
    }
  }
  *orl = cur;
  *oci = m->ec;
  if (cur) {
    m->ec++;
  }
  *od = (m->ed == m->dc && m->ef == m->fc);
  return XFER_OK;
}
XferStatus xferManifestBeginParse(XferManifest **om, const XferManifestMeta *meta, uint32_t ss,
                                  bool ar, size_t mm, uint32_t osf) {
  XferManifest *m = NULL;
  size_t db = 0u, fb = 0u, tm = 0u;
  XferStatus st;
  if (!om || !meta) {
    return XFER_ERR_INVALID_ARG;
  }
  if ((st = xferManifestCreate(&m, ss, ar, mm)) != XFER_OK) {
    return st;
  }
  if (meta->total_manifest_raw > m->mm ||
      xferSafeMulSize(&db, meta->dir_count, sizeof(XferDirEntry)) != XFER_OK ||
      xferSafeMulSize(&fb, meta->file_count, sizeof(XferFileEntry)) != XFER_OK ||
      xferSafeAddSize(&tm, db, fb) != XFER_OK || tm > m->mm) {
    xferManifestDestroy(m);
    return XFER_ERR_PROTO_TOO_LARGE;
  }
  if (meta->dir_count && !(m->dirs = calloc(meta->dir_count, sizeof(XferDirEntry)))) {
    xferManifestDestroy(m);
    return XFER_ERR_NOMEM;
  }
  if (meta->file_count && !(m->files = calloc(meta->file_count, sizeof(XferFileEntry)))) {
    xferManifestDestroy(m);
    return XFER_ERR_NOMEM;
  }
  m->dcap = meta->dir_count;
  m->fcap = meta->file_count;
  m->um += tm;
  m->par = true;
  m->osf = osf;
  m->exp = *meta;
  (void)xferHashInit(&m->dh);
  *om = m;
  return XFER_OK;
}
XferStatus xferManifestFeedChunk(XferManifest *m, uint32_t ci, const uint8_t *rb, size_t rl) {
  size_t cur = 0u;
  char san[256], uq[256];
  if (!m || !m->par || m->fin || !rb) {
    return XFER_ERR_INVALID_ARG;
  }
  if (ci != m->dci || ci >= m->exp.chunk_count || xferSafeAddU64(&m->drb, m->drb, rl) != XFER_OK ||
      m->drb > m->exp.total_manifest_raw) {
    return XFER_ERR_MANIFEST_INVALID;
  }
  xferHashUpdate(&m->dh, rb, rl);
  while (cur < rl) {
    if (m->dc < m->exp.dir_count) {
      uint32_t did, pid;
      uint16_t nl;
      size_t sl = 0u, ul = 0u;
      uint8_t d = 1u;
      char *ss = NULL;
      XferStatus st;
      if (rl - cur < 10u) {
        return XFER_ERR_MANIFEST_INVALID;
      }
      did = xferGetLe32(rb + cur);
      pid = xferGetLe32(rb + cur + 4);
      nl = xferGetLe16(rb + cur + 8);
      cur += 10u;
      if (did != m->dc + 1u || pid >= did || !nl || rl - cur < nl) {
        return XFER_ERR_MANIFEST_INVALID;
      }
      if (pid) {
        d = (uint8_t)(m->dirs[pid - 1].depth + 1u);
        if (d > 128u) {
          return XFER_ERR_PATH_UNSAFE;
        }
      }
      if ((st = xferPathSanitizeSegment(&sl, san, sizeof(san), (const char *)(rb + cur), nl, m->osf,
                                        NULL)) != XFER_OK ||
          (st = resU(m, pid, san, sl, uq, sizeof(uq), &ul)) != XFER_OK ||
          (st = aStr(m, uq, ul, &ss)) != XFER_OK) {
        return st;
      }
      m->dirs[m->dc++] = (XferDirEntry){did, pid, (uint16_t)ul, d, ss};
      cur += nl;
    } else if (m->fc < m->exp.file_count) {
      uint32_t fid, pid, fb, bc, ebc = 0u, efb = 0u;
      uint64_t fsz;
      int64_t mt;
      uint16_t mf, nl;
      size_t sl = 0u, ul = 0u;
      char *ss = NULL;
      XferStatus st;
      if (rl - cur < 36u) {
        return XFER_ERR_MANIFEST_INVALID;
      }
      fid = xferGetLe32(rb + cur);
      pid = xferGetLe32(rb + cur + 4);
      fsz = xferGetLe64(rb + cur + 8);
      mt = (int64_t)xferGetLe64(rb + cur + 16);
      mf = xferGetLe16(rb + cur + 24);
      nl = xferGetLe16(rb + cur + 26);
      fb = xferGetLe32(rb + cur + 28);
      bc = xferGetLe32(rb + cur + 32);
      cur += 36u;
      if (fid != m->fc + 1u || pid > m->dc || !nl || rl - cur < nl) {
        return XFER_ERR_MANIFEST_INVALID;
      }
      if (fsz >= m->sth) {
        uint64_t c64 = 0u;
        if (xferCeilDivU64(&c64, fsz, m->ss) != XFER_OK || c64 > UINT32_MAX) {
          return XFER_ERR_OVERFLOW;
        }
        ebc = (uint32_t)c64;
        efb = m->dlb;
      }
      if (fb != efb || bc != ebc || xferSafeAddU32(&m->dlb, m->dlb, bc) != XFER_OK ||
          xferSafeAddU64(&m->ddb, m->ddb, fsz) != XFER_OK) {
        return XFER_ERR_MANIFEST_INVALID;
      }
      if ((st = xferPathSanitizeSegment(&sl, san, sizeof(san), (const char *)(rb + cur), nl, m->osf,
                                        NULL)) != XFER_OK ||
          (st = resU(m, pid, san, sl, uq, sizeof(uq), &ul)) != XFER_OK ||
          (st = aStr(m, uq, ul, &ss)) != XFER_OK) {
        return st;
      }
      m->files[m->fc++] = (XferFileEntry){fid, pid, fsz, mt, mf, (uint16_t)ul, fb, bc, ss};
      cur += nl;
    } else {
      return XFER_ERR_MANIFEST_INVALID;
    }
  }
  m->dci++;
  return XFER_OK;
}
XferStatus xferManifestFinishParse(XferManifest *m) {
  uint64_t h;
  if (!m || !m->par || m->fin) {
    return XFER_ERR_INVALID_ARG;
  }
  h = xferHashFinal(&m->dh);
  if (m->dc != m->exp.dir_count || m->fc != m->exp.file_count || m->dci != m->exp.chunk_count ||
      m->drb != m->exp.total_manifest_raw || m->dlb != m->exp.total_large_blocks ||
      m->ddb != m->exp.total_data_bytes || h != m->exp.manifest_xxh3) {
    return XFER_ERR_MANIFEST_INVALID;
  }
  m->tlb = m->dlb;
  m->tdb = m->ddb;
  m->trb = m->drb;
  m->mh = h;
  m->fin = true;
  return XFER_OK;
}
uint32_t xferManifestDirCount(const XferManifest *m) {
  return m ? m->dc : 0u;
}
uint32_t xferManifestFileCount(const XferManifest *m) {
  return m ? m->fc : 0u;
}
uint32_t xferManifestTotalLargeBlocks(const XferManifest *m) {
  return m ? m->tlb : 0u;
}
uint64_t xferManifestTotalDataBytes(const XferManifest *m) {
  return m ? m->tdb : 0u;
}
uint64_t xferManifestHash64(const XferManifest *m) {
  return m ? m->mh : 0u;
}
uint32_t xferManifestSmallThreshold(const XferManifest *m) {
  return m ? m->sth : 0u;
}
const XferDirEntry *xferManifestGetDir(const XferManifest *m, uint32_t id) {
  return (m && id && id <= m->dc) ? &m->dirs[id - 1] : NULL;
}
const XferFileEntry *xferManifestGetFile(const XferManifest *m, uint32_t id) {
  return (m && id && id <= m->fc) ? &m->files[id - 1] : NULL;
}
XferStatus xferManifestBuildRelPath(const XferManifest *m, uint32_t pid, const char *leaf, char *ob,
                                    size_t oc, size_t *ol) {
  const XferDirEntry *stk[128];
  size_t dp = 0u, pos = 0u, i;
  uint32_t cur = pid;
  if (!m || !ob || !oc) {
    return XFER_ERR_INVALID_ARG;
  }
  while (cur) {
    const XferDirEntry *d = xferManifestGetDir(m, cur);
    if (!d || dp >= 128u) {
      return XFER_ERR_PATH_UNSAFE;
    }
    stk[dp++] = d;
    cur = d->parent_dir_id;
  }
  for (i = dp; i > 0; --i) {
    const XferDirEntry *d = stk[i - 1];
    if (pos + d->name_len + 2u > oc || pos + d->name_len >= 4096u) {
      return XFER_ERR_BUFFER_TOO_SMALL;
    }
    memcpy(ob + pos, d->name, d->name_len);
    pos += d->name_len;
    if (i > 1 || (leaf && leaf[0])) {
      ob[pos++] = '/';
    }
  }
  if (leaf && leaf[0]) {
    size_t l = strlen(leaf);
    if (pos + l + 1u > oc || pos + l >= 4096u) {
      return XFER_ERR_BUFFER_TOO_SMALL;
    }
    memcpy(ob + pos, leaf, l);
    pos += l;
  }
  ob[pos] = '\0';
  if (ol) {
    *ol = pos;
  }
  return XFER_OK;
}
