#include "work_queue.h"

#include "atomic.h"
#include "math_safe.h"

#include <stdlib.h>
struct XferWorkQueue {
  XferLargeTask *lt;
  uint32_t lc;
  XferAtomicU32 lcur;
  uint32_t *sf;
  uint32_t sc;
  XferAtomicU32 scur;
};
typedef struct {
  uint32_t fid;
  uint64_t sz;
} LI;
typedef struct {
  uint32_t fid, pid;
} SI;
static int cmpL(const void *a, const void *b) {
  const LI *x = a, *y = b;
  return y->sz > x->sz ? 1 : (y->sz < x->sz ? -1 : (x->fid < y->fid ? -1 : 1));
}
static int cmpS(const void *a, const void *b) {
  const SI *x = a, *y = b;
  return x->pid < y->pid ? -1 : (x->pid > y->pid ? 1 : (x->fid < y->fid ? -1 : 1));
}
XferStatus xferWorkQueueCreate(XferWorkQueue **o, const XferManifest *m, uint32_t ss, bool ar,
                               const XferBitmap *ld, const XferBitmap *sd) {
  XferWorkQueue *wq = NULL;
  uint32_t fc, i, lf = 0, sf = 0, lb = 0;
  LI *ls = NULL;
  SI *sss = NULL;
  XferStatus st = XFER_OK;
  if (!o || !m) {
    return XFER_ERR_INVALID_ARG;
  }
  *o = NULL;
  fc = xferManifestFileCount(m);
  for (i = 1; i <= fc; ++i) {
    const XferFileEntry *f = xferManifestGetFile(m, i);
    if (f->block_count) {
      uint32_t b;
      lf++;
      for (b = 0; b < f->block_count; ++b) {
        if (!ld || !xferBitmapGet(ld, f->first_block_idx + b)) {
          lb++;
        }
      }
    } else if ((f->file_size || ar) && (!sd || !xferBitmapGet(sd, i - 1))) {
      sf++;
    }
  }
  if (!(wq = calloc(1, sizeof(*wq)))) {
    return XFER_ERR_NOMEM;
  }
  if (lf && lb) {
    uint32_t idx = 0, ti = 0;
    size_t b1 = 0, b2 = 0;
    if (xferSafeMulSize(&b1, lf, sizeof(LI)) != XFER_OK ||
        xferSafeMulSize(&b2, lb, sizeof(XferLargeTask)) != XFER_OK) {
      st = XFER_ERR_OVERFLOW;
      goto cl;
    }
    ls = malloc(b1);
    wq->lt = malloc(b2);
    if (!ls || !wq->lt) {
      st = XFER_ERR_NOMEM;
      goto cl;
    }
    for (i = 1; i <= fc; ++i) {
      const XferFileEntry *f = xferManifestGetFile(m, i);
      if (f->block_count) {
        ls[idx++] = (LI){f->file_id, f->file_size};
      }
    }
    qsort(ls, lf, sizeof(LI), cmpL);
    for (i = 0; i < lf; ++i) {
      const XferFileEntry *f = xferManifestGetFile(m, ls[i].fid);
      uint32_t b;
      for (b = 0; b < f->block_count; ++b) {
        uint32_t gi = f->first_block_idx + b;
        uint64_t off, rem;
        if (ld && xferBitmapGet(ld, gi)) {
          continue;
        }
        off = (uint64_t)b * ss;
        rem = f->file_size - off;
        wq->lt[ti++] = (XferLargeTask){
          f->file_id, b, gi, off, rem > ss ? ss : (uint32_t)rem, b + 1u == f->block_count};
      }
    }
    wq->lc = ti;
  }
  if (sf) {
    uint32_t idx = 0;
    size_t b1 = 0, b2 = 0;
    if (xferSafeMulSize(&b1, sf, sizeof(SI)) != XFER_OK ||
        xferSafeMulSize(&b2, sf, sizeof(uint32_t)) != XFER_OK) {
      st = XFER_ERR_OVERFLOW;
      goto cl;
    }
    sss = malloc(b1);
    wq->sf = malloc(b2);
    if (!sss || !wq->sf) {
      st = XFER_ERR_NOMEM;
      goto cl;
    }
    for (i = 1; i <= fc; ++i) {
      const XferFileEntry *f = xferManifestGetFile(m, i);
      if (!f->block_count && (f->file_size || ar) && (!sd || !xferBitmapGet(sd, i - 1))) {
        sss[idx++] = (SI){f->file_id, f->parent_dir_id};
      }
    }
    qsort(sss, idx, sizeof(SI), cmpS);
    for (i = 0; i < idx; ++i) {
      wq->sf[i] = sss[i].fid;
    }
    wq->sc = idx;
  }
  *o = wq;
  wq = NULL;
cl:
  free(ls);
  free(sss);
  xferWorkQueueDestroy(wq);
  return st;
}
void xferWorkQueueDestroy(XferWorkQueue *wq) {
  if (wq) {
    free(wq->lt);
    free(wq->sf);
    free(wq);
  }
}
bool xferWorkQueuePopLarge(XferWorkQueue *wq, XferLargeTask *o) {
  uint32_t i;
  if (!wq || !o || !wq->lc) {
    return false;
  }
  i = xferAtomicFetchAddU32(&wq->lcur, 1u, XFER_MO_RELAXED);
  if (i >= wq->lc) {
    return false;
  }
  *o = wq->lt[i];
  return true;
}
bool xferWorkQueuePopSmall(XferWorkQueue *wq, uint32_t *o) {
  uint32_t i;
  if (!wq || !o || !wq->sc) {
    return false;
  }
  i = xferAtomicFetchAddU32(&wq->scur, 1u, XFER_MO_RELAXED);
  if (i >= wq->sc) {
    return false;
  }
  *o = wq->sf[i];
  return true;
}
uint32_t xferWorkQueueLargeCount(const XferWorkQueue *wq) {
  return wq ? wq->lc : 0u;
}
uint32_t xferWorkQueueSmallCount(const XferWorkQueue *wq) {
  return wq ? wq->sc : 0u;
}
