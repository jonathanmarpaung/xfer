#include "hash.h"
#include "math_safe.h"
#include "mem_safe.h"
#include "path_safe.h"
#include "session_internal.h"
#include "slab.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void onEvict(uint32_t fid, void *ud) {
  XferSession *s = ud;
  const XferFileEntry *f = xferManifestGetFile(s->manifest, fid);
  uint32_t b;
  if (!f) {
    return;
  }
  xferPalMutexLock(s->state_mtx);
  for (b = 0; b < f->block_count; ++b) {
    if (xferBitmapGet(s->written_large, f->first_block_idx + b)) {
      (void)xferBitmapSet(s->durable_large, f->first_block_idx + b);
    }
  }
  xferPalMutexUnlock(s->state_mtx);
}
static void saveCkpt(XferSession *s, bool cl) {
  XferStateMeta sm = {0};
  if (!s->enable_resume || !s->durable_large || !s->small_done) {
    return;
  }
  xferFileTableSyncAllDirty(s->file_table, onEvict, s);
  sm.clean_shutdown = cl;
  sm.at_rest_enc = s->crypto_mode == 2;
  memcpy(sm.transfer_key, s->transfer_key, 16);
  sm.manifest_xxh3 = xferManifestHash64(s->manifest);
  sm.slab_size = s->slab_size;
  sm.checkpoint_seq = ++s->checkpoint_seq;
  xferPalMutexLock(s->state_mtx);
  (void)xferStateSave(s->state_path, s->session_dir, &sm, s->durable_large, s->small_done);
  xferPalMutexUnlock(s->state_mtx);
}
static XferStatus finQInit(XferFinQueue *q) {
  memset(q, 0, sizeof(*q));
  if (xferPalMutexCreate(&q->mtx) != XFER_OK || xferPalCondCreate(&q->not_empty) != XFER_OK ||
      xferPalCondCreate(&q->not_full) != XFER_OK) {
    return XFER_ERR_SYS_THREAD;
  }
  return XFER_OK;
}
static void finQDestroy(XferFinQueue *q) {
  xferPalCondDestroy(q->not_empty);
  xferPalCondDestroy(q->not_full);
  xferPalMutexDestroy(q->mtx);
  memset(q, 0, sizeof(*q));
}
static XferStatus finQPush(XferFinQueue *q, uint32_t fid, XferPalCancel *c) {
  xferPalMutexLock(q->mtx);
  while (q->count == 256u && !q->closed) {
    if (xferPalCancelIsTriggered(c)) {
      xferPalMutexUnlock(q->mtx);
      return XFER_ERR_CANCELLED;
    }
    (void)xferPalCondWaitTimeout(q->not_full, q->mtx, 25u);
  }
  if (q->closed) {
    xferPalMutexUnlock(q->mtx);
    return XFER_ERR_CANCELLED;
  }
  q->items[q->tail] = fid;
  q->tail = (q->tail + 1u) & 255u;
  q->count++;
  xferPalCondSignal(q->not_empty);
  xferPalMutexUnlock(q->mtx);
  return XFER_OK;
}
static bool finQPop(XferFinQueue *q, uint32_t *ofid) {
  xferPalMutexLock(q->mtx);
  while (!q->count && !q->closed) {
    (void)xferPalCondWaitTimeout(q->not_empty, q->mtx, 50u);
  }
  if (!q->count) {
    xferPalMutexUnlock(q->mtx);
    return false;
  }
  *ofid = q->items[q->head];
  q->head = (q->head + 1u) & 255u;
  q->count--;
  xferPalCondSignal(q->not_full);
  xferPalMutexUnlock(q->mtx);
  return true;
}
static void finQClose(XferFinQueue *q) {
  xferPalMutexLock(q->mtx);
  q->closed = true;
  xferPalCondBroadcast(q->not_empty);
  xferPalCondBroadcast(q->not_full);
  xferPalMutexUnlock(q->mtx);
}
static XferStatus finLarge(XferSession *s, uint32_t fid) {
  const XferFileEntry *f = xferManifestGetFile(s->manifest, fid);
  char pp[4200], fp[4200];
  XferStatus st;
  if (!f) {
    return XFER_ERR_INVALID_ARG;
  }
  if ((st = xferFileTableCloseAndRemove(s->file_table, fid, true, true, f->mtime_ns)) != XFER_OK ||
      (st = xferSessPartPath(s, fid, pp, 4200)) != XFER_OK ||
      (st = xferSessFinalPath(s, fid, fp, 4200)) != XFER_OK) {
    return st;
  }
  if ((st = xferPalFileRenameAtomic(pp, fp, false)) == XFER_OK) {
    char *sl = strrchr(fp, '/');
    if (sl) {
      *sl = '\0';
      (void)xferPalDirSync(fp);
    }
    onEvict(fid, s);
    (void)xferAtomicFetchAddU32(&s->files_done, 1, XFER_MO_RELAXED);
  }
  return st;
}
static int finWorker(void *arg) {
  XferSession *s = arg;
  uint32_t fid = 0u;
  while (finQPop(&s->fin_q, &fid)) {
    XferStatus st = finLarge(s, fid);
    if (st != XFER_OK) {
      xferSessFail(s, st, "Receiver async finalizer failed");
      break;
    }
  }
  return 0;
}
static int ctrlReader(void *arg) {
  XferSession *s = arg;
  for (;;) {
    XferControlHeader ch;
    XferCtrlMsg m = {0};
    XferStatus st = xferSessRecvCtrl(s, &ch, m.payload, 64, 30000, s->ctrl_rx_cancel);
    if (st == XFER_ERR_CANCELLED) {
      break;
    }
    if (st != XFER_OK) {
      m.rx_err = st;
      (void)xferInboxPush(&s->ctrl_inbox, &m, s->ctrl_rx_cancel);
      break;
    }
    m.msg_type = ch.msg_type;
    m.payload_len = ch.payload_len;
    if (xferInboxPush(&s->ctrl_inbox, &m, s->ctrl_rx_cancel) != XFER_OK) {
      break;
    }
    if (ch.msg_type == XFER_MSG_SENDER_DRAINED || ch.msg_type == XFER_MSG_CANCEL) {
      break;
    }
  }
  return 0;
}
static int recvDW(void *arg) {
  XferDataChannel *ch = arg;
  XferSession *s = ch->sess;
  XferPalIoCtx *ic = NULL;
  uint64_t es = 1;
  XferStatus st = XFER_OK;
  (void)xferPalIoCtxCreate(&ic);
  while (!xferAtomicLoadU32(&s->cancel_flag, XFER_MO_ACQUIRE)) {
    uint8_t hb[48], tag[16], xtag[16], *wd = NULL;
    XferSlabHeader hdr;
    XferBlock blk = {0};
    bool lz, zr, is_ar;
    uint64_t n0, n1, c0, c1;
    if (!xferSessWaitIfPaused(s)) {
      st = XFER_ERR_CANCELLED;
      break;
    }
    n0 = xferPalMonoNs();
    st = s->transport->ops->recvBuf(ch->conn, hb, 48, 30000, s->cancel);
    if (st == XFER_ERR_TIMEOUT &&
        xferAtomicLoadU32(&s->state, XFER_MO_ACQUIRE) == (uint32_t)XFER_STATE_PAUSED) {
      st = XFER_OK;
      continue;
    }
    if (st == XFER_ERR_NET_CLOSED) {
      st = XFER_OK;
      break;
    }
    if (st != XFER_OK) {
      break;
    }
    if ((st = xferCodecDecodeSlab(&hdr, hb, 48, s->slab_size)) != XFER_OK) {
      break;
    }
    if (hdr.channel_id != ch->channel_id || hdr.slab_seq != es ||
        (s->session_encrypted && !(hdr.flags & 4))) {
      st = XFER_ERR_CRYPTO_AUTH_FAILED;
      break;
    }
    if (!s->session_encrypted && (hdr.flags & 4)) {
      st = XFER_ERR_PROTO_MALFORMED;
      break;
    }
    es++;
    lz = (hdr.flags & 1) != 0;
    zr = (hdr.flags & 2) != 0;
    is_ar = (hdr.flags & XFER_SLAB_FLAG_AT_REST) != 0;
    if (hdr.slab_type == 1 && is_ar != (s->crypto_mode == XFER_CRYPTO_AT_REST)) {
      st = XFER_ERR_PROTO_MALFORMED;
      break;
    }
    if (!zr) {
      if ((st = xferPoolWaiterAcquire(s->pool_waiter, &blk, ch->lane, s->cancel)) != XFER_OK) {
        break;
      }
      wd = lz ? ch->scratch : blk.data;
      if (hdr.wire_size && !wd) {
        st = XFER_ERR_NOMEM;
        (void)xferPoolWaiterRelease(s->pool_waiter, &blk);
        break;
      }
    }
    if (s->transport->ops->recvVec) {
      XferIoVec v[3];
      size_t vn = 0u;
      if (!zr && hdr.wire_size) {
        v[vn++] = (XferIoVec){wd, hdr.wire_size};
      }
      if (hdr.flags & 4) {
        v[vn++] = (XferIoVec){tag, 16u};
      }
      if (is_ar) {
        v[vn++] = (XferIoVec){xtag, 16u};
      }
      if (vn > 0u) {
        st = s->transport->ops->recvVec(ch->conn, v, vn, 30000, s->cancel);
      }
    } else {
      if (!zr && hdr.wire_size) {
        st = s->transport->ops->recvBuf(ch->conn, wd, hdr.wire_size, 30000, s->cancel);
      }
      if (st == XFER_OK && (hdr.flags & 4)) {
        st = s->transport->ops->recvBuf(ch->conn, tag, 16, 30000, s->cancel);
      }
      if (st == XFER_OK && is_ar) {
        st = s->transport->ops->recvBuf(ch->conn, xtag, 16, 30000, s->cancel);
      }
    }
    n1 = xferPalMonoNs();
    if (n1 > n0) {
      (void)xferAtomicFetchAddU64(&s->prof_net_ns, n1 - n0, XFER_MO_RELAXED);
    }
    if (st != XFER_OK) {
      if (blk.data) {
        (void)xferPoolWaiterRelease(s->pool_waiter, &blk);
      }
      break;
    }
    if (!zr && hdr.wire_size) {
      (void)xferAtomicFetchAddU64(&s->wire_bytes_done, hdr.wire_size, XFER_MO_RELAXED);
    }
    if (hdr.flags & 4) {
      c0 = xferPalMonoNs();
      st = xferCryptoUnlock(s->crypto, false, XFER_NONCE_DOMAIN_DATA, (uint8_t)ch->channel_id,
                            hdr.slab_seq, hb, 48, wd, hdr.wire_size, tag);
      c1 = xferPalMonoNs();
      if (c1 > c0) {
        (void)xferAtomicFetchAddU64(&s->prof_crypto_ns, c1 - c0, XFER_MO_RELAXED);
      }
      if (st != XFER_OK) {
        if (blk.data) {
          (void)xferPoolWaiterRelease(s->pool_waiter, &blk);
        }
        break;
      }
    }
    c0 = xferPalMonoNs();
    if (!zr && (st = xferSlabVerifyAndDecode(&hdr, blk.data, blk.capacity, wd, hdr.wire_size)) !=
                 XFER_OK) {
      (void)xferPoolWaiterRelease(s->pool_waiter, &blk);
      break;
    }
    c1 = xferPalMonoNs();
    if (c1 > c0) {
      (void)xferAtomicFetchAddU64(&s->prof_cpu_ns, c1 - c0, XFER_MO_RELAXED);
    }
    if (hdr.slab_type == 1) {
      const XferFileEntry *f = xferManifestGetFile(s->manifest, hdr.file_id);
      uint64_t eo = 0, woff = hdr.file_offset, pre = 0;
      char pp[4200];
      XferPalFile *pf = NULL;
      size_t wr = 0;
      bool df = false;
      if (!f || hdr.block_index >= f->block_count ||
          hdr.file_offset != (uint64_t)hdr.block_index * s->slab_size ||
          xferSafeAddU64(&eo, hdr.file_offset, hdr.raw_size) != XFER_OK || eo > f->file_size) {
        st = XFER_ERR_PROTO_MALFORMED;
        if (blk.data) {
          (void)xferPoolWaiterRelease(s->pool_waiter, &blk);
        }
        break;
      }
      if (is_ar) {
        if ((st = xferXencChunkOffset(&woff, hdr.block_index, s->slab_size)) != XFER_OK) {
          if (blk.data) {
            (void)xferPoolWaiterRelease(s->pool_waiter, &blk);
          }
          break;
        }
        pre = 128u + f->file_size + (uint64_t)f->block_count * 16u;
      } else {
        pre = f->file_size;
      }
      if ((st = xferSessPartPath(s, hdr.file_id, pp, 4200)) == XFER_OK) {
        st = xferFileTableAcquire(s->file_table, &pf, hdr.file_id, pp,
                                  XFER_OPEN_WRITE | XFER_OPEN_CREATE | XFER_OPEN_CONCURRENT |
                                    XFER_OPEN_PRIVATE_MODE | XFER_OPEN_NO_FOLLOW,
                                  pre, true, s->cancel);
      }
      if (st == XFER_OK) {
        if (!zr) {
          uint64_t d0 = xferPalMonoNs(), d1;
          st = xferPalFilePwrite(pf, &wr, blk.data, hdr.raw_size, woff, ic);
          if (st == XFER_OK && wr != hdr.raw_size) {
            st = XFER_ERR_IO_WRITE;
          }
          if (st == XFER_OK && is_ar) {
            st = xferPalFilePwrite(pf, &wr, xtag, 16u, woff + hdr.raw_size, ic);
            if (st == XFER_OK && wr != 16u) {
              st = XFER_ERR_IO_WRITE;
            }
          }
          if (st == XFER_OK) {
            xferPalFileFlushRangeAsync(pf, woff, hdr.raw_size + (is_ar ? 16u : 0u));
          }
          d1 = xferPalMonoNs();
          if (d1 > d0) {
            (void)xferAtomicFetchAddU64(&s->prof_disk_ns, d1 - d0, XFER_MO_RELAXED);
          }
        }
        if (st == XFER_OK) {
          xferFileTableMarkDirty(s->file_table, hdr.file_id);
        }
        xferFileTableRelease(s->file_table, hdr.file_id);
      }
      if (blk.data) {
        (void)xferPoolWaiterRelease(s->pool_waiter, &blk);
      }
      if (st != XFER_OK) {
        break;
      }
      xferPalMutexLock(s->state_mtx);
      if (!xferBitmapSet(s->written_large, f->first_block_idx + hdr.block_index)) {
        (void)xferAtomicFetchAddU32(&s->large_blocks_done, 1, XFER_MO_RELAXED);
        (void)xferAtomicFetchAddU64(&s->disk_bytes_done, hdr.raw_size, XFER_MO_RELAXED);
        if (s->remaining_blocks[hdr.file_id - 1] && --s->remaining_blocks[hdr.file_id - 1] == 0) {
          df = true;
        }
      }
      xferPalMutexUnlock(s->state_mtx);
      if (df) {
        st = s->enable_async_finalize ? finQPush(&s->fin_q, hdr.file_id, s->cancel)
                                      : finLarge(s, hdr.file_id);
        if (st != XFER_OK) {
          break;
        }
      }
    } else {
      XferBundleReader br;
      uint32_t fid = 0, esz = 0;
      const uint8_t *ed = NULL;
      xferBundleReadInit(&br, blk.data, hdr.raw_size, hdr.block_index);
      while ((st = xferBundleReadNext(&br, &fid, &ed, &esz)) == XFER_OK) {
        const XferFileEntry *f = xferManifestGetFile(s->manifest, fid);
        char fp[4200], pp[4200];
        XferPalFile *pf = NULL;
        size_t wr = 0;
        bool up = false;
        bool skip_dup = false;
        uint64_t ex_sz = f ? ((s->crypto_mode == XFER_CRYPTO_AT_REST)
                                ? (uint64_t)xferXencSmallWireSize(f->file_size)
                                : f->file_size)
                           : 0u;
        if (!f || f->block_count != 0u || (uint64_t)esz != ex_sz) {
          st = XFER_ERR_PROTO_MALFORMED;
          break;
        }
        xferPalMutexLock(s->state_mtx);
        skip_dup = xferBitmapGet(s->small_done, fid - 1);
        xferPalMutexUnlock(s->state_mtx);
        if (skip_dup) {
          continue;
        }
        if ((st = xferSessFinalPath(s, fid, fp, 4200)) != XFER_OK) {
          break;
        }
        if (s->conflict_policy == 1 || s->conflict_policy == 3) {
          XferPalFileStat ex;
          if (xferPalPathStat(fp, false, &ex) == XFER_OK) {
            up = (xferSessPartPath(s, fid, pp, 4200) == XFER_OK);
          }
        }
        if ((st = xferPalFileOpen(&pf, up ? pp : fp,
                                  XFER_OPEN_WRITE | XFER_OPEN_CREATE | XFER_OPEN_TRUNC |
                                    XFER_OPEN_NO_FOLLOW)) != XFER_OK) {
          break;
        }
        st = xferPalFilePwrite(pf, &wr, ed, esz, 0, NULL);
        if (st == XFER_OK && wr != esz) {
          st = XFER_ERR_IO_WRITE;
        }
        if (st == XFER_OK) {
          (void)xferPalFileSetMtime(pf, f->mtime_ns);
        }
        xferPalFileClose(pf);
        if (st == XFER_OK && up) {
          st = xferPalFileRenameAtomic(pp, fp, false);
        }
        if (st != XFER_OK) {
          break;
        }
        xferPalMutexLock(s->state_mtx);
        if (!xferBitmapSet(s->small_done, fid - 1)) {
          (void)xferAtomicFetchAddU32(&s->files_done, 1, XFER_MO_RELAXED);
          (void)xferAtomicFetchAddU64(&s->disk_bytes_done, f->file_size, XFER_MO_RELAXED);
        }
        xferPalMutexUnlock(s->state_mtx);
      }
      (void)xferPoolWaiterRelease(s->pool_waiter, &blk);
      if (st == XFER_ERR_WOULD_BLOCK) {
        st = XFER_OK;
      }
      if (st != XFER_OK) {
        break;
      }
    }
  }
  xferPalIoCtxDestroy(ic);
  if (st != XFER_OK && st != XFER_ERR_CANCELLED) {
    ch->worker_err = st;
    xferSessFail(s, st, "Receiver data worker failed");
  }
  return 0;
}
static XferStatus authR(XferSession *s) {
  uint8_t ib[36], rb[52], rv[48], ct[36], cr[36];
  char sas[8] = {0};
  XferControlHeader ch;
  uint8_t pm;
  XferStatus st;
  if ((st = xferSessRecvCtrl(s, &ch, ib, 36, s->auth_timeout_ms, s->cancel)) != XFER_OK) {
    return st;
  }
  if (ch.msg_type != XFER_MSG_AUTH_INIT || ch.payload_len != 36) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  pm = ib[32];
  if ((st = xferCryptoRecvProcessInit(s->crypto, ib, rb)) != XFER_OK ||
      (st = xferSessSendCtrl(s, XFER_MSG_AUTH_RESP, rb, 52, s->auth_timeout_ms)) != XFER_OK ||
      (st = xferSessRecvCtrl(s, &ch, rv, 48, s->auth_timeout_ms, s->cancel)) != XFER_OK) {
    return st;
  }
  if (ch.msg_type != XFER_MSG_AUTH_REVEAL || ch.payload_len != 48 ||
      (st = xferCryptoRecvProcessReveal(s->crypto, rv, sas)) != XFER_OK) {
    return st != XFER_OK ? st : XFER_ERR_PROTO_MALFORMED;
  }
  if (pm == XFER_PAIR_SAS) {
    XferEvent ev = {0};
    uint64_t dl = xferPalMonoNs() + (uint64_t)s->auth_timeout_ms * UINT64_C(1000000);
    xferSessStoreSas(s, sas, true);
    ev.type = XFER_EVT_AUTH_SAS_READY;
    ev.state = XFER_STATE_AUTHENTICATING;
    (void)xferStrCopy(ev.sas_code, 8, sas, NULL);
    xferSessEmit(s, &ev);
    xferPalMutexLock(s->state_mtx);
    while (!xferAtomicLoadU32(&s->auth_decision, XFER_MO_ACQUIRE) &&
           !xferAtomicLoadU32(&s->cancel_flag, XFER_MO_ACQUIRE) && xferPalMonoNs() < dl) {
      (void)xferPalCondWaitTimeout(s->state_cond, s->state_mtx, 50);
    }
    xferPalMutexUnlock(s->state_mtx);
    if (xferAtomicLoadU32(&s->cancel_flag, XFER_MO_ACQUIRE)) {
      return XFER_ERR_CANCELLED;
    }
    if (xferAtomicLoadU32(&s->auth_decision, XFER_MO_ACQUIRE) != 1) {
      return XFER_ERR_AUTH_REJECTED;
    }
  }
  s->session_encrypted = true;
  if ((st = xferSessRecvCtrl(s, &ch, cr, 36, s->auth_timeout_ms, s->cancel)) != XFER_OK) {
    return st;
  }
  if (ch.msg_type != XFER_MSG_AUTH_CONFIRM || ch.payload_len != 36 ||
      (st = xferCryptoVerifyConfirm(s->crypto, cr)) != XFER_OK ||
      (st = xferCryptoBuildConfirm(s->crypto, ct)) != XFER_OK) {
    return st != XFER_OK ? st : XFER_ERR_CRYPTO_AUTH_FAILED;
  }
  return xferSessSendCtrl(s, XFER_MSG_AUTH_CONFIRM, ct, 36, s->auth_timeout_ms);
}
static XferStatus resResume(XferSession *s) {
  uint32_t fc = xferManifestFileCount(s->manifest), i;
  XferStateMeta sm;
  bool ld = false;
  if (s->enable_resume &&
      xferStateLoad(s->state_path, s->transfer_key, xferManifestHash64(s->manifest), s->slab_size,
                    &sm, s->durable_large, s->small_done) == XFER_OK) {
    ld = true;
    s->checkpoint_seq = sm.checkpoint_seq;
    for (i = 0; i < xferBitmapBitCount(s->durable_large); ++i) {
      if (xferBitmapGet(s->durable_large, i)) {
        (void)xferBitmapSet(s->written_large, i);
      }
    }
    if (!sm.clean_shutdown) {
      for (i = 1; i <= fc; ++i) {
        const XferFileEntry *f = xferManifestGetFile(s->manifest, i);
        if (!f->block_count && xferBitmapGet(s->small_done, i - 1)) {
          char fp[4200];
          XferPalFileStat ex;
          if (xferSessFinalPath(s, i, fp, 4200) != XFER_OK ||
              xferPalPathStat(fp, false, &ex) != XFER_OK ||
              ex.file_size != ((s->crypto_mode == XFER_CRYPTO_AT_REST)
                                 ? (uint64_t)xferXencSmallWireSize(f->file_size)
                                 : f->file_size)) {
            (void)xferBitmapClear(s->small_done, i - 1);
          }
        }
      }
    }
  }
  s->resolved_dest_names = fc ? calloc(fc, sizeof(char *)) : NULL;
  for (i = 1; i <= fc; ++i) {
    const XferFileEntry *f = xferManifestGetFile(s->manifest, i);
    char fp[4200];
    XferPalFileStat ex;
    if (f->block_count) {
      uint32_t b, rem = 0;
      for (b = 0; b < f->block_count; ++b) {
        if (!xferBitmapGet(s->written_large, f->first_block_idx + b)) {
          rem++;
        } else {
          (void)xferAtomicFetchAddU32(&s->large_blocks_done, 1, XFER_MO_RELAXED);
        }
      }
      s->remaining_blocks[i - 1] = rem;
      if (!rem) {
        (void)xferAtomicFetchAddU32(&s->files_done, 1, XFER_MO_RELAXED);
        continue;
      }
    } else if (xferBitmapGet(s->small_done, i - 1)) {
      (void)xferAtomicFetchAddU32(&s->files_done, 1, XFER_MO_RELAXED);
      continue;
    }
    if (!ld && xferSessFinalPath(s, i, fp, 4200) == XFER_OK &&
        xferPalPathStat(fp, false, &ex) == XFER_OK) {
      XferConflictPolicy pol = s->conflict_policy;
      if (pol == XFER_CONFLICT_ASK) {
        XferEvent ev = {0};
        char rel[4096];
        uint64_t dl = xferPalMonoNs() + (uint64_t)s->auth_timeout_ms * UINT64_C(1000000);
        ev.type = XFER_EVT_CONFLICT_PROMPT;
        ev.state = XFER_STATE_MANIFEST_SYNC;
        ev.file_id = i;
        if (xferManifestBuildRelPath(s->manifest, f->parent_dir_id, f->name, rel, 4096, NULL) ==
            XFER_OK) {
          (void)xferStrCopy(ev.path_utf8, 512, rel, NULL);
        }
        xferPalMutexLock(s->state_mtx);
        xferAtomicStoreU32(&s->conflict_file_id, i, XFER_MO_RELEASE);
        xferAtomicStoreU32(&s->conflict_pending, 1u, XFER_MO_RELEASE);
        xferPalMutexUnlock(s->state_mtx);
        xferSessEmit(s, &ev);
        xferPalMutexLock(s->state_mtx);
        while (xferAtomicLoadU32(&s->conflict_pending, XFER_MO_ACQUIRE) &&
               !xferAtomicLoadU32(&s->cancel_flag, XFER_MO_ACQUIRE) && xferPalMonoNs() < dl) {
          (void)xferPalCondWaitTimeout(s->state_cond, s->state_mtx, 50u);
        }
        xferPalMutexUnlock(s->state_mtx);
        if (xferAtomicLoadU32(&s->cancel_flag, XFER_MO_ACQUIRE)) {
          return XFER_ERR_CANCELLED;
        }
        if (xferAtomicLoadU32(&s->conflict_pending, XFER_MO_ACQUIRE)) {
          pol = XFER_CONFLICT_SKIP;
        } else {
          pol = (XferConflictPolicy)xferAtomicLoadU32(&s->conflict_decision, XFER_MO_ACQUIRE);
        }
      }
      if (pol == XFER_CONFLICT_SKIP) {
        uint32_t b;
        for (b = 0; b < f->block_count; ++b) {
          (void)xferBitmapSet(s->durable_large, f->first_block_idx + b);
        }
        if (f->block_count) {
          (void)xferAtomicFetchAddU32(&s->large_blocks_done, f->block_count, XFER_MO_RELAXED);
        }
        (void)xferBitmapSet(s->small_done, i - 1);
        s->remaining_blocks[i - 1] = 0;
        (void)xferAtomicFetchAddU32(&s->files_skipped, 1, XFER_MO_RELAXED);
      } else if (pol == XFER_CONFLICT_AUTO_RENAME && s->resolved_dest_names) {
        uint32_t n = 1;
        while (n < 10000u) {
          char suf[32], cand[256], cf[4200], rel[4096];
          size_t cl = 0;
          int nn;
          (void)snprintf(suf, 32, " (%u)", n++);
          if (xferPathWithSuffix(&cl, cand, 256, f->name, f->name_len, suf, 255) != XFER_OK ||
              xferManifestBuildRelPath(s->manifest, f->parent_dir_id, cand, rel, 4096, NULL) !=
                XFER_OK) {
            break;
          }
          nn = snprintf(cf, 4200, s->crypto_mode == XFER_CRYPTO_AT_REST ? "%s/%s.xferenc" : "%s/%s",
                        s->dest_dir, rel);
          if (nn <= 0 || nn >= 4200) {
            break;
          }
          if (xferPalPathStat(cf, false, &ex) != XFER_OK) {
            if ((s->resolved_dest_names[i - 1] = malloc(cl + 1))) {
              memcpy(s->resolved_dest_names[i - 1], cand, cl + 1);
            }
            break;
          }
        }
      }
    }
    if (!f->block_count && !f->file_size && s->crypto_mode != 2 &&
        !xferBitmapGet(s->small_done, i - 1)) {
      XferPalFile *pf = NULL;
      if (xferSessFinalPath(s, i, fp, 4200) == XFER_OK &&
          xferPalFileOpen(&pf, fp,
                          XFER_OPEN_WRITE | XFER_OPEN_CREATE | XFER_OPEN_TRUNC |
                            XFER_OPEN_NO_FOLLOW) == XFER_OK) {
        (void)xferPalFileSetMtime(pf, f->mtime_ns);
        xferPalFileClose(pf);
        (void)xferBitmapSet(s->small_done, i - 1);
        (void)xferAtomicFetchAddU32(&s->files_done, 1, XFER_MO_RELAXED);
      }
    }
  }
  return XFER_OK;
}
static int bindWorker(void *arg) {
  XferPendingBind *pb = arg;
  XferSession *s = pb->sess;
  XferConn *dc = pb->conn;
  uint8_t bb[40], ab[8], et[16];
  XferDataBind db;
  bool claimed = false;
  XferDataChannel *ch = NULL;
  if (s->transport->ops->recvBuf(dc, bb, 40, 1000, s->cancel) == XFER_OK &&
      xferCodecDecodeDataBind(&db, bb, 40) == XFER_OK &&
      xferMemEqualConst(db.session_id, s->session_id, 16)) {
    xferSessDeriveChannelToken(s, db.channel_id, (XferLane)db.lane, et);
    if (xferMemEqualConst(db.bind_token, et, 16) && db.channel_id >= 1u && db.channel_id <= 8u) {
      ch = &s->channels[db.channel_id - 1u];
      xferPalMutexLock(s->state_mtx);
      if (!ch->conn && !xferAtomicLoadU32(&s->cancel_flag, XFER_MO_ACQUIRE)) {
        ch->sess = s;
        ch->channel_id = db.channel_id;
        ch->lane = (XferLane)db.lane;
        ch->conn = dc;
        claimed = true;
      }
      xferPalMutexUnlock(s->state_mtx);
      if (claimed) {
        uint8_t *scr = s->enable_lz4 ? malloc(s->slab_size) : NULL;
        (void)s->transport->ops->setOpt(dc, XFER_OPT_NODELAY, 1);
        if (s->enable_bbr) {
          (void)s->transport->ops->setOpt(dc, XFER_OPT_CONGESTION_BBR, 1);
        }
        (void)xferCodecEncodeDataAck(ab, 8, 0);
        if (s->transport->ops->sendBuf(dc, ab, 8, 1000, s->cancel) == XFER_OK) {
          xferPalMutexLock(s->state_mtx);
          ch->scratch = scr;
          ch->scratch_cap = scr ? s->slab_size : 0u;
          if (!xferAtomicLoadU32(&s->cancel_flag, XFER_MO_ACQUIRE) &&
              xferPalThreadCreate(&ch->thr, recvDW, ch, "xfer-rd") == XFER_OK) {
            (void)xferAtomicFetchAddU32(&s->active_ch_count, 1u, XFER_MO_RELAXED);
            xferPalMutexUnlock(s->state_mtx);
            pb->conn = NULL;
            xferAtomicStoreU32(&pb->done, 1u, XFER_MO_RELEASE);
            return 0;
          }
          free(ch->scratch);
          ch->scratch = NULL;
          ch->scratch_cap = 0u;
          ch->conn = NULL;
          xferPalMutexUnlock(s->state_mtx);
        } else {
          free(scr);
          xferPalMutexLock(s->state_mtx);
          ch->conn = NULL;
          xferPalMutexUnlock(s->state_mtx);
        }
        s->transport->ops->closeConn(dc);
        pb->conn = NULL;
        xferAtomicStoreU32(&pb->done, 1u, XFER_MO_RELEASE);
        return 0;
      }
    }
  }
  (void)xferCodecEncodeDataAck(ab, 8, XFER_ERR_BIND_FAILED);
  (void)s->transport->ops->sendBuf(dc, ab, 8, 500, s->cancel);
  s->transport->ops->closeConn(dc);
  pb->conn = NULL;
  xferAtomicStoreU32(&pb->done, 1u, XFER_MO_RELEASE);
  return 0;
}
static void sendPeerErr(XferSession *s, XferStatus code, const char *msg) {
  XferErrorPayload ep;
  uint8_t eb[288];
  size_t el = 0u, ml = 0u;
  if (!s || !s->ctrl_conn) {
    return;
  }
  memset(&ep, 0, sizeof(ep));
  ep.status_code = (int32_t)code;
  if (msg && msg[0]) {
    ml = strlen(msg);
    if (ml > 256u) {
      ml = 256u;
    }
    memcpy(ep.msg, msg, ml);
    ep.msg_len = (uint16_t)ml;
  }
  if (xferCodecEncodeError(eb, sizeof(eb), &el, &ep) == XFER_OK) {
    (void)xferSessSendCtrl(s, XFER_MSG_ERROR, eb, (uint32_t)el, 2000u);
  }
}
int xferSessRunReceiver(XferSession *s) {
  XferHelloPayload hi, ack = {0};
  uint8_t hb[320], *cb = NULL;
  size_t hl = 0;
  XferControlHeader chdr;
  XferManifestMeta meta;
  uint32_t i;
  uint16_t ci;
  uint64_t fb = 0, lt = 0, lc = 0, lw = 0, ld = 0;
  XferStatus st;
  if ((st = xferPalDirCreateRecursive(s->dest_dir, false)) != XFER_OK) {
    xferSessLog(s, XFER_LOG_ERROR, 3, st, 0, "Cannot create destination folder");
    goto fin;
  }
  for (;;) {
    st = s->transport->ops->accept(s->listener, &s->ctrl_conn, 500, s->cancel);
    if (st == XFER_ERR_TIMEOUT) {
      continue;
    }
    if (st != XFER_OK) {
      xferSessLog(s, XFER_LOG_ERROR, 3, st, 0, "TCP accept failed");
      goto fin;
    }
    break;
  }
  (void)s->transport->ops->setOpt(s->ctrl_conn, XFER_OPT_NODELAY, 1);
  if ((st = xferSessRecvCtrl(s, &chdr, hb, sizeof(hb), XFER_HANDSHAKE_TIMEOUT_MS, s->cancel)) !=
      XFER_OK) {
    xferSessLog(s, XFER_LOG_ERROR, 3, st, 0, "Failed to receive HELLO");
    goto fin;
  }
  if (chdr.msg_type != XFER_MSG_HELLO) {
    st = XFER_ERR_PROTO_MALFORMED;
    xferSessLog(s, XFER_LOG_ERROR, 3, st, chdr.msg_type, "Expected HELLO");
    sendPeerErr(s, st, "Expected HELLO frame");
    goto fin;
  }
  if ((st = xferCodecDecodeHello(&hi, hb, chdr.payload_len, false)) != XFER_OK) {
    xferSessLog(s, XFER_LOG_ERROR, 3, st, chdr.payload_len, "Invalid HELLO payload");
    sendPeerErr(s, st, "Invalid HELLO payload");
    goto fin;
  }
  if (hi.crypto_mode != (uint8_t)s->crypto_mode) {
    char em[96];
    st = XFER_ERR_CRYPTO_DOWNGRADE;
    (void)snprintf(em, sizeof(em), "Encryption mode mismatch (receiver=%u, sender=%u)",
                   (unsigned)s->crypto_mode, (unsigned)hi.crypto_mode);
    xferSessLog(s, XFER_LOG_ERROR, 3, st, hi.crypto_mode, em);
    sendPeerErr(s, st, em);
    goto fin;
  }
  xferCryptoFeedTranscript(s->crypto, hb, chdr.payload_len);
  s->slab_size = hi.slab_size < s->req_slab_size ? hi.slab_size : s->req_slab_size;
  if (!xferIsPow2U32(s->slab_size) || s->slab_size < XFER_SLAB_MIN_BYTES) {
    st = XFER_ERR_PROTO_MALFORMED;
    xferSessLog(s, XFER_LOG_ERROR, 3, st, s->slab_size, "Invalid slab size");
    sendPeerErr(s, st, "Invalid slab size");
    goto fin;
  }
  {
    uint16_t mc = s->req_max_channels ? s->req_max_channels : 8u;
    uint32_t cp = (s->enable_lz4 ? 1u : 0u) | (s->enable_resume ? 2u : 0u) |
                  (s->integrity_mode == 1 ? 4u : 0u) |
                  (s->crypto_mode == XFER_CRYPTO_AT_REST ? XFER_CAP_FLAG_AT_REST : 0u);
    s->max_channels = (uint16_t)xferClampU32(hi.max_channels < mc ? hi.max_channels : mc, 1, 8);
    s->cap_flags = hi.cap_flags & cp;
  }
  memcpy(ack.session_id, s->session_id, 16);
  ack.cap_flags = s->cap_flags;
  ack.slab_size = s->slab_size;
  ack.max_channels = s->max_channels;
  ack.crypto_mode = (uint8_t)s->crypto_mode;
  if (!s->crypto_mode) {
    (void)xferPalRandomBytes(s->plain_bind_token, 16);
    memcpy(ack.bind_token, s->plain_bind_token, 16);
  }
  ack.device_name_len = (uint16_t)strlen(s->device_name);
  memcpy(ack.device_name, s->device_name, ack.device_name_len);
  if ((st = xferCodecEncodeHello(hb, sizeof(hb), &hl, &ack, true)) != XFER_OK) {
    goto fin;
  }
  xferCryptoFeedTranscript(s->crypto, hb, hl);
  if ((st = xferSessSendCtrl(s, XFER_MSG_HELLO_ACK, hb, (uint32_t)hl, XFER_HANDSHAKE_TIMEOUT_MS)) !=
      XFER_OK) {
    xferSessLog(s, XFER_LOG_ERROR, 3, st, 0, "Failed to send HELLO_ACK");
    goto fin;
  }
  if (s->crypto_mode) {
    xferSessSetState(s, XFER_STATE_AUTHENTICATING, XFER_OK);
    if ((st = authR(s)) != XFER_OK) {
      xferSessLog(s, XFER_LOG_ERROR, 3, st, 0, "Authentication failed");
      goto fin;
    }
  }
  xferSessSetState(s, XFER_STATE_MANIFEST_SYNC, XFER_OK);
  if ((st = xferSessRecvCtrl(s, &chdr, hb, sizeof(hb), 30000, s->cancel)) != XFER_OK) {
    xferSessLog(s, XFER_LOG_ERROR, 3, st, 0, "Failed to receive MANIFEST_META");
    goto fin;
  }
  if (chdr.msg_type != XFER_MSG_MANIFEST_META) {
    st = XFER_ERR_PROTO_MALFORMED;
    xferSessLog(s, XFER_LOG_ERROR, 3, st, chdr.msg_type, "Expected MANIFEST_META");
    goto fin;
  }
  if ((st = xferCodecDecodeManifestMeta(&meta, hb, chdr.payload_len)) != XFER_OK) {
    goto fin;
  }
  {
    uint64_t need = 0u;
    if (xferSafeAddU64(&need, meta.total_data_bytes, UINT64_C(4194304)) != XFER_OK) {
      st = XFER_ERR_OVERFLOW;
      goto fin;
    }
    if (s->crypto_mode == XFER_CRYPTO_AT_REST) {
      if (xferSafeAddU64(&need, need, (uint64_t)meta.file_count * 144u) != XFER_OK ||
          xferSafeAddU64(&need, need, (uint64_t)meta.total_large_blocks * 16u) != XFER_OK) {
        st = XFER_ERR_OVERFLOW;
        goto fin;
      }
    }
    if (xferPalDiskFreeSpace(&fb, NULL, s->dest_dir) == XFER_OK && meta.total_data_bytes &&
        fb < need) {
      st = XFER_ERR_IO_DISK_FULL;
      sendPeerErr(s, st, "Insufficient free disk space on receiver");
      goto fin;
    }
  }
  {
#if defined(_WIN32)
    uint32_t osf = XFER_PATH_WINDOWS;
#else
    uint32_t osf = XFER_PATH_POSIX;
#endif
    uint32_t mc = s->slab_size < XFER_SLAB_DEFAULT_BYTES ? s->slab_size : XFER_SLAB_DEFAULT_BYTES;
    if ((st = xferManifestBeginParse(&s->manifest, &meta, s->slab_size, s->crypto_mode == 2,
                                     s->max_manifest_bytes, osf)) != XFER_OK) {
      goto fin;
    }
    if (!(cb = malloc(20 + mc))) {
      st = XFER_ERR_NOMEM;
      goto fin;
    }
    for (i = 0; i < meta.chunk_count; ++i) {
      XferManifestChunkHdr mch;
      if ((st = xferSessRecvCtrl(s, &chdr, cb, 20 + mc, 30000, s->cancel)) != XFER_OK) {
        goto fin;
      }
      if (chdr.msg_type != XFER_MSG_MANIFEST_CHUNK) {
        st = XFER_ERR_PROTO_MALFORMED;
        goto fin;
      }
      if ((st = xferCodecDecodeManifestChunkHdr(&mch, cb, chdr.payload_len, mc)) != XFER_OK) {
        goto fin;
      }
      if (xferHash64(cb + 20, mch.raw_size) != mch.chunk_xxh3) {
        st = XFER_ERR_PROTO_CHECKSUM;
        goto fin;
      }
      if ((st = xferManifestFeedChunk(s->manifest, mch.chunk_index, cb + 20, mch.raw_size)) !=
          XFER_OK) {
        goto fin;
      }
    }
    free(cb);
    cb = NULL;
    if ((st = xferManifestFinishParse(s->manifest)) != XFER_OK) {
      goto fin;
    }
  }
  xferSessComputeTKey(s);
  {
    char sr[4128];
    int nn = snprintf(sr, 4128, "%s/.xfer_sessions", s->dest_dir);
    (void)nn;
    (void)xferPalDirCreateRecursive(sr, true);
    if ((st = xferPalDirCreateRecursive(s->session_dir, true)) != XFER_OK) {
      goto fin;
    }
  }
  for (i = 1; i <= meta.dir_count; ++i) {
    char rel[4096], full[4200];
    int nn;
    if ((st = xferManifestBuildRelPath(s->manifest, i, NULL, rel, 4096, NULL)) != XFER_OK) {
      goto fin;
    }
    nn = snprintf(full, 4200, "%s/%s", s->dest_dir, rel);
    if (nn <= 0 || nn >= 4200) {
      st = XFER_ERR_BUFFER_TOO_SMALL;
      goto fin;
    }
    if ((st = xferPalDirCreateRecursive(full, false)) != XFER_OK) {
      goto fin;
    }
  }
  if ((st = xferBitmapCreate(&s->written_large, meta.total_large_blocks)) != XFER_OK ||
      (st = xferBitmapCreate(&s->durable_large, meta.total_large_blocks)) != XFER_OK ||
      (st = xferBitmapCreate(&s->small_done, meta.file_count)) != XFER_OK) {
    goto fin;
  }
  if (meta.file_count && !(s->remaining_blocks = calloc(meta.file_count, 4))) {
    st = XFER_ERR_NOMEM;
    goto fin;
  }
  if ((st = resResume(s)) != XFER_OK) {
    goto fin;
  }
  {
    uint8_t k;
    for (k = 1; k <= 2; ++k) {
      XferBitmap *bm = k == 1 ? s->durable_large : s->small_done;
      size_t bl = xferBitmapByteSize(bm);
      XferResumeBitmapHdr rh = {k, xferBitmapBitCount(bm), 0, (uint32_t)bl};
      if (!(cb = malloc(16 + bl))) {
        st = XFER_ERR_NOMEM;
        goto fin;
      }
      (void)xferCodecEncodeResumeHdr(cb, 16, &rh);
      if (bl) {
        (void)xferBitmapSerialize(bm, cb + 16, bl, NULL);
      }
      st = xferSessSendCtrl(s, XFER_MSG_RESUME_BITMAP, cb, (uint32_t)(16 + bl), 30000);
      free(cb);
      cb = NULL;
      if (st != XFER_OK) {
        goto fin;
      }
    }
  }
  xferAtomicStoreU64(&s->total_bytes, meta.total_data_bytes, XFER_MO_RELEASE);
  xferAtomicStoreU32(&s->total_files, meta.file_count, XFER_MO_RELEASE);
  xferAtomicStoreU32(&s->total_large_blocks, meta.total_large_blocks, XFER_MO_RELEASE);
  if (s->crypto_mode == XFER_CRYPTO_AT_REST && meta.file_count > 0u) {
    if (!(cb = malloc(4u + 1024u * 132u))) {
      st = XFER_ERR_NOMEM;
      goto fin;
    }
    for (;;) {
      uint32_t bcnt, bi;
      if ((st = xferSessRecvCtrl(s, &chdr, cb, 4u + 1024u * 132u, 30000, s->cancel)) != XFER_OK) {
        goto fin;
      }
      if (chdr.msg_type != XFER_MSG_AT_REST_META || chdr.payload_len < 4u) {
        st = XFER_ERR_PROTO_MALFORMED;
        goto fin;
      }
      bcnt = xferGetLe32(cb);
      if (!bcnt) {
        break;
      }
      if (bcnt > 1024u || chdr.payload_len != 4u + bcnt * 132u) {
        st = XFER_ERR_PROTO_MALFORMED;
        goto fin;
      }
      for (bi = 0u; bi < bcnt; ++bi) {
        uint32_t fid = xferGetLe32(cb + 4u + bi * 132u);
        const uint8_t *xh = cb + 8u + bi * 132u;
        const XferFileEntry *fe = xferManifestGetFile(s->manifest, fid);
        XferXencHeader dec;
        char pp[4200];
        XferPalFile *pf = NULL;
        size_t wr = 0u;
        if (!fe || !fe->block_count || xferXencDecodeHeader(&dec, xh, 0u) != XFER_OK ||
            dec.orig_file_size != fe->file_size || dec.chunk_size != s->slab_size) {
          st = XFER_ERR_PROTO_MALFORMED;
          goto fin;
        }
        if ((st = xferSessPartPath(s, fid, pp, 4200)) != XFER_OK) {
          goto fin;
        }
        if ((st = xferPalFileOpen(&pf, pp,
                                  XFER_OPEN_WRITE | XFER_OPEN_CREATE | XFER_OPEN_TRUNC |
                                    XFER_OPEN_PRIVATE_MODE | XFER_OPEN_NO_FOLLOW)) != XFER_OK) {
          goto fin;
        }
        st = xferPalFilePwrite(pf, &wr, xh, 128u, 0u, NULL);
        xferPalFileClose(pf);
        if (st != XFER_OK || wr != 128u) {
          st = XFER_ERR_IO_WRITE;
          goto fin;
        }
      }
    }
    free(cb);
    cb = NULL;
  }
  {
    XferOpenFileTable *ft = NULL;
    if ((st = xferFileTableCreate(&ft, 64, onEvict, s)) != XFER_OK) {
      goto fin;
    }
    xferPalMutexLock(s->state_mtx);
    s->file_table = ft;
    xferPalMutexUnlock(s->state_mtx);
  }
  if ((st = xferSessAllocPool(s, meta.total_large_blocks > 0, true)) != XFER_OK ||
      (st = xferPalThreadCreate(&s->ctrl_rx_thr, ctrlReader, s, "xfer-crx")) != XFER_OK) {
    goto fin;
  }
  if (s->enable_async_finalize) {
    if ((st = finQInit(&s->fin_q)) != XFER_OK) {
      goto fin;
    }
    s->fin_q_init = true;
    if ((st = xferPalThreadCreate(&s->fin_thr, finWorker, s, "xfer-fin")) != XFER_OK) {
      goto fin;
    }
  }
  xferSessSetState(s, XFER_STATE_TRANSFERRING, XFER_OK);
  lt = lc = xferPalMonoNs();
  for (;;) {
    XferConn *dc = NULL;
    XferCtrlMsg cm;
    uint64_t now;
    if (xferAtomicLoadU32(&s->cancel_flag, XFER_MO_ACQUIRE)) {
      st = (XferStatus)(int32_t)xferAtomicLoadU32(&s->last_error, XFER_MO_ACQUIRE);
      if (st == XFER_OK) {
        st = XFER_ERR_CANCELLED;
      }
      break;
    }
    now = xferPalMonoNs();
    if (now - lt >= UINT64_C(100000000)) {
      uint64_t cw = xferAtomicLoadU64(&s->wire_bytes_done, XFER_MO_RELAXED),
               cd = xferAtomicLoadU64(&s->disk_bytes_done, XFER_MO_RELAXED),
               dt = (now - lt) / UINT64_C(1000000);
      if (dt) {
        uint64_t iw = ((cw - lw) * 1000) / dt, id = ((cd - ld) * 1000) / dt,
                 pw = xferAtomicLoadU64(&s->net_bps, XFER_MO_RELAXED),
                 pd = xferAtomicLoadU64(&s->disk_bps, XFER_MO_RELAXED);
        xferAtomicStoreU64(&s->net_bps, pw ? (3 * pw + iw) / 4 : iw, XFER_MO_RELAXED);
        xferAtomicStoreU64(&s->disk_bps, pd ? (3 * pd + id) / 4 : id, XFER_MO_RELAXED);
      }
      lw = cw;
      ld = cd;
      lt = now;
    }
    if (now - lc >= UINT64_C(4000000000)) {
      saveCkpt(s, false);
      lc = now;
    }
    for (ci = 0u; ci < XFER_MAX_PENDING_BINDS; ++ci) {
      if (xferAtomicLoadU32(&s->pending_binds[ci].done, XFER_MO_ACQUIRE)) {
        if (s->pending_binds[ci].thr) {
          (void)xferPalThreadJoin(s->pending_binds[ci].thr, NULL);
          s->pending_binds[ci].thr = NULL;
        }
        xferAtomicStoreU32(&s->pending_binds[ci].done, 0u, XFER_MO_RELAXED);
        xferAtomicStoreU32(&s->pending_binds[ci].active, 0u, XFER_MO_RELEASE);
      }
    }
    if (s->transport->ops->accept(s->listener, &dc, 10, s->cancel) == XFER_OK && dc) {
      int slot = -1;
      for (ci = 0u; ci < XFER_MAX_PENDING_BINDS; ++ci) {
        if (!xferAtomicLoadU32(&s->pending_binds[ci].active, XFER_MO_ACQUIRE)) {
          slot = (int)ci;
          break;
        }
      }
      if (slot < 0) {
        uint8_t ab[8];
        (void)xferCodecEncodeDataAck(ab, 8, XFER_ERR_BIND_FAILED);
        (void)s->transport->ops->sendBuf(dc, ab, 8, 200, s->cancel);
        s->transport->ops->closeConn(dc);
      } else {
        XferPendingBind *pb = &s->pending_binds[slot];
        pb->sess = s;
        pb->conn = dc;
        xferAtomicStoreU32(&pb->done, 0u, XFER_MO_RELAXED);
        xferAtomicStoreU32(&pb->active, 1u, XFER_MO_RELEASE);
        if (xferPalThreadCreate(&pb->thr, bindWorker, pb, "xfer-db") != XFER_OK) {
          pb->conn = NULL;
          xferAtomicStoreU32(&pb->active, 0u, XFER_MO_RELEASE);
          s->transport->ops->closeConn(dc);
        }
      }
    }
    if (xferInboxPop(&s->ctrl_inbox, &cm, 10) == XFER_OK) {
      if (cm.rx_err != XFER_OK) {
        st = cm.rx_err;
        break;
      }
      if (cm.msg_type == XFER_MSG_FILE_SKIPPED) {
        (void)xferAtomicFetchAddU32(&s->files_skipped, 1, XFER_MO_RELAXED);
      } else if (cm.msg_type == XFER_MSG_SENDER_DRAINED) {
        st = XFER_OK;
        break;
      } else if (cm.msg_type == XFER_MSG_PAUSE) {
        saveCkpt(s, true);
        xferSessSetState(s, XFER_STATE_PAUSED, XFER_OK);
      } else if (cm.msg_type == XFER_MSG_RESUME) {
        xferSessSetState(s, XFER_STATE_TRANSFERRING, XFER_OK);
      } else if (cm.msg_type == XFER_MSG_CANCEL) {
        st = XFER_ERR_CANCELLED;
        break;
      }
    }
  }
  xferPalCancelTrigger(s->ctrl_rx_cancel);
  xferInboxWakeAll(&s->ctrl_inbox);
  if (s->ctrl_rx_thr) {
    (void)xferPalThreadJoin(s->ctrl_rx_thr, NULL);
    s->ctrl_rx_thr = NULL;
  }
  if (st != XFER_OK) {
    xferPalCancelTrigger(s->cancel);
  }
  for (ci = 0u; ci < XFER_MAX_PENDING_BINDS; ++ci) {
    if (s->pending_binds[ci].thr) {
      (void)xferPalThreadJoin(s->pending_binds[ci].thr, NULL);
      s->pending_binds[ci].thr = NULL;
    }
    xferAtomicStoreU32(&s->pending_binds[ci].active, 0u, XFER_MO_RELEASE);
  }
  for (ci = 0; ci < 8; ++ci) {
    XferPalThread *th = NULL;
    xferPalMutexLock(s->state_mtx);
    th = s->channels[ci].thr;
    s->channels[ci].thr = NULL;
    xferPalMutexUnlock(s->state_mtx);
    if (th) {
      (void)xferPalThreadJoin(th, NULL);
    }
  }
  if (s->fin_q_init) {
    finQClose(&s->fin_q);
    if (s->fin_thr) {
      (void)xferPalThreadJoin(s->fin_thr, NULL);
      s->fin_thr = NULL;
    }
    finQDestroy(&s->fin_q);
    s->fin_q_init = false;
  }
  if (st == XFER_OK) {
    st = (XferStatus)(int32_t)xferAtomicLoadU32(&s->last_error, XFER_MO_ACQUIRE);
  }
  if (st == XFER_OK) {
    uint32_t fd = xferAtomicLoadU32(&s->files_done, XFER_MO_ACQUIRE),
             fsk = xferAtomicLoadU32(&s->files_skipped, XFER_MO_ACQUIRE),
             lbd = xferAtomicLoadU32(&s->large_blocks_done, XFER_MO_ACQUIRE);
    if (fd + fsk != xferManifestFileCount(s->manifest) ||
        lbd != xferManifestTotalLargeBlocks(s->manifest)) {
      st = XFER_ERR_PROTO_MALFORMED;
    }
  }
  if (st == XFER_OK) {
    xferSessSetState(s, XFER_STATE_FINALIZING, XFER_OK);
    st = xferSessSendCtrl(s, XFER_MSG_SESSION_DONE, NULL, 0, 30000);
  }
  if (st == XFER_OK) {
    (void)xferPalFileRemove(s->state_path);
    (void)xferPalDirRemoveEmpty(s->session_dir);
    xferSessSetState(s, XFER_STATE_COMPLETED, XFER_OK);
    return 0;
  }
  if (xferAtomicLoadU32(&s->keep_partial, XFER_MO_ACQUIRE) || st != XFER_ERR_CANCELLED) {
    saveCkpt(s, false);
  } else if (s->manifest) {
    uint32_t fc = xferManifestFileCount(s->manifest);
    for (i = 1; i <= fc; ++i) {
      char pp[4200];
      if (xferSessPartPath(s, i, pp, 4200) == XFER_OK) {
        (void)xferPalFileRemove(pp);
      }
    }
    (void)xferPalFileRemove(s->state_path);
    (void)xferPalDirRemoveEmpty(s->session_dir);
  }
fin:
  if (s->fin_q_init) {
    finQClose(&s->fin_q);
    if (s->fin_thr) {
      (void)xferPalThreadJoin(s->fin_thr, NULL);
      s->fin_thr = NULL;
    }
    finQDestroy(&s->fin_q);
    s->fin_q_init = false;
  }
  if (st != XFER_OK && s->ctrl_conn) {
    s->transport->ops->shutdownConn(s->ctrl_conn);
  }
  free(cb);
  if (st == XFER_ERR_CANCELLED && !xferAtomicLoadU32(&s->worker_failed, XFER_MO_ACQUIRE)) {
    xferSessSetState(s, XFER_STATE_CANCELLED, XFER_ERR_CANCELLED);
  } else if (st != XFER_OK) {
    xferSessSetState(s, XFER_STATE_FAILED, st);
  }
  return st == XFER_OK ? 0 : -1;
}
