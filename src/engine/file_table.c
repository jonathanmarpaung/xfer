#include "file_table.h"

#include <stdlib.h>
#include <string.h>
typedef struct {
  bool used, closing, is_wr, dirty;
  uint32_t fid, ref;
  uint64_t st;
  XferPalFile *f;
} FS;
struct XferOpenFileTable {
  FS *sl;
  size_t cap;
  uint64_t tk;
  XferPalMutex *m;
  XferPalCond *cv;
  XferFileEvictCb cb;
  void *ud;
  XferFileOpenCb open_cb;
  void *open_ud;
};
XferStatus xferFileTableCreate(XferOpenFileTable **o, size_t cap, XferFileEvictCb cb, void *ud) {
  XferOpenFileTable *t;
  if (!o || !cap || cap > 128u) {
    return XFER_ERR_INVALID_ARG;
  }
  if (!(t = calloc(1, sizeof(*t)))) {
    return XFER_ERR_NOMEM;
  }
  t->sl = calloc(cap, sizeof(FS));
  if (!t->sl || xferPalMutexCreate(&t->m) != XFER_OK || xferPalCondCreate(&t->cv) != XFER_OK) {
    xferFileTableDestroy(t);
    return XFER_ERR_NOMEM;
  }
  t->cap = cap;
  t->cb = cb;
  t->ud = ud;
  *o = t;
  return XFER_OK;
}
void xferFileTableSetOpener(XferOpenFileTable *t, XferFileOpenCb cb, void *ud) {
  if (!t) {
    return;
  }
  xferPalMutexLock(t->m);
  t->open_cb = cb;
  t->open_ud = ud;
  xferPalMutexUnlock(t->m);
}
void xferFileTableDestroy(XferOpenFileTable *t) {
  size_t i;
  if (!t) {
    return;
  }
  if (t->sl) {
    for (i = 0; i < t->cap; ++i) {
      if (t->sl[i].used && t->sl[i].f) {
        xferPalFileClose(t->sl[i].f);
      }
    }
    free(t->sl);
  }
  xferPalCondDestroy(t->cv);
  xferPalMutexDestroy(t->m);
  free(t);
}
XferStatus xferFileTableAcquire(XferOpenFileTable *t, XferPalFile **of, uint32_t fid, const char *p,
                                uint32_t fl, uint64_t pre, bool wr, XferPalCancel *c) {
  if (!t || !of || !fid || (!p && !t->open_cb)) {
    return XFER_ERR_INVALID_ARG;
  }
  *of = NULL;
  xferPalMutexLock(t->m);
  for (;;) {
    size_t i, v = t->cap;
    uint64_t old = UINT64_MAX;
    bool bo = false;
    XferPalFile *evf = NULL, *nf = NULL;
    uint32_t evi = 0;
    bool evd = false;
    XferStatus st;
    if (xferPalCancelIsTriggered(c)) {
      xferPalMutexUnlock(t->m);
      return XFER_ERR_CANCELLED;
    }
    t->tk++;
    for (i = 0; i < t->cap; ++i) {
      if (t->sl[i].used && t->sl[i].fid == fid) {
        if (!t->sl[i].closing) {
          t->sl[i].ref++;
          t->sl[i].st = t->tk;
          *of = t->sl[i].f;
          xferPalMutexUnlock(t->m);
          return XFER_OK;
        }
        bo = true;
      }
      if (!t->sl[i].used) {
        v = i;
        old = 0;
      } else if (!t->sl[i].ref && !t->sl[i].closing && t->sl[i].st < old) {
        old = t->sl[i].st;
        v = i;
      }
    }
    if (bo || v == t->cap) {
      (void)xferPalCondWaitTimeout(t->cv, t->m, 15u);
      continue;
    }
    if (t->sl[v].used) {
      evf = t->sl[v].f;
      evi = t->sl[v].fid;
      evd = t->sl[v].is_wr && t->sl[v].dirty;
      memset(&t->sl[v], 0, sizeof(FS));
    }
    t->sl[v].used = true;
    t->sl[v].closing = true;
    t->sl[v].fid = fid;
    xferPalMutexUnlock(t->m);
    if (evf) {
      if (evd && xferPalFileSync(evf) == XFER_OK && t->cb) {
        t->cb(evi, t->ud);
      }
      xferPalFileClose(evf);
    }
    st = t->open_cb ? t->open_cb(t->open_ud, fid, p, fl, &nf) : xferPalFileOpen(&nf, p, fl);
    if (st == XFER_OK && wr && pre) {
      XferPalFileStat fs;
      if (xferPalFileStatHandle(nf, &fs) == XFER_OK && fs.file_size < pre) {
        (void)xferPalFilePrealloc(nf, pre, true);
      }
    }
    xferPalMutexLock(t->m);
    if (st != XFER_OK) {
      memset(&t->sl[v], 0, sizeof(FS));
      xferPalCondBroadcast(t->cv);
      xferPalMutexUnlock(t->m);
      return st;
    }
    t->sl[v] = (FS){true, false, wr, false, fid, 1u, ++t->tk, nf};
    *of = nf;
    xferPalCondBroadcast(t->cv);
    xferPalMutexUnlock(t->m);
    return XFER_OK;
  }
}
void xferFileTableMarkDirty(XferOpenFileTable *t, uint32_t fid) {
  size_t i;
  if (!t) {
    return;
  }
  xferPalMutexLock(t->m);
  for (i = 0; i < t->cap; ++i) {
    if (t->sl[i].used && t->sl[i].fid == fid) {
      t->sl[i].dirty = true;
      break;
    }
  }
  xferPalMutexUnlock(t->m);
}
void xferFileTableRelease(XferOpenFileTable *t, uint32_t fid) {
  size_t i;
  if (!t) {
    return;
  }
  xferPalMutexLock(t->m);
  for (i = 0; i < t->cap; ++i) {
    if (t->sl[i].used && t->sl[i].fid == fid && t->sl[i].ref) {
      if (--t->sl[i].ref == 0) {
        xferPalCondBroadcast(t->cv);
      }
      break;
    }
  }
  xferPalMutexUnlock(t->m);
}
XferStatus xferFileTableCloseAndRemove(XferOpenFileTable *t, uint32_t fid, bool ds, bool sm,
                                       int64_t mt) {
  XferStatus st = XFER_OK;
  if (!t) {
    return XFER_ERR_INVALID_ARG;
  }
  xferPalMutexLock(t->m);
  for (;;) {
    size_t i;
    bool fnd = false;
    for (i = 0; i < t->cap; ++i) {
      if (t->sl[i].used && t->sl[i].fid == fid) {
        fnd = true;
        t->sl[i].closing = true;
        if (!t->sl[i].ref) {
          XferPalFile *f = t->sl[i].f;
          memset(&t->sl[i], 0, sizeof(FS));
          xferPalCondBroadcast(t->cv);
          xferPalMutexUnlock(t->m);
          if (f) {
            if (sm) {
              (void)xferPalFileSetMtime(f, mt);
            }
            if (ds) {
              st = xferPalFileSync(f);
            }
            xferPalFileClose(f);
          }
          return st;
        }
        break;
      }
    }
    if (!fnd) {
      xferPalMutexUnlock(t->m);
      return XFER_OK;
    }
    (void)xferPalCondWaitTimeout(t->cv, t->m, 15u);
  }
}
void xferFileTableSyncAllDirty(XferOpenFileTable *t, XferFileEvictCb cb, void *ud) {
  size_t i;
  if (!t) {
    return;
  }
  for (i = 0; i < t->cap; ++i) {
    XferPalFile *f = NULL;
    uint32_t fid = 0;
    xferPalMutexLock(t->m);
    if (t->sl[i].used && !t->sl[i].closing && t->sl[i].is_wr && t->sl[i].dirty) {
      t->sl[i].ref++;
      t->sl[i].dirty = false;
      f = t->sl[i].f;
      fid = t->sl[i].fid;
    }
    xferPalMutexUnlock(t->m);
    if (f) {
      if (xferPalFileSync(f) == XFER_OK && cb) {
        cb(fid, ud);
      }
      xferFileTableRelease(t, fid);
    }
  }
}
void xferFileTableWakeAll(XferOpenFileTable *t) {
  if (t) {
    xferPalMutexLock(t->m);
    xferPalCondBroadcast(t->cv);
    xferPalMutexUnlock(t->m);
  }
}
