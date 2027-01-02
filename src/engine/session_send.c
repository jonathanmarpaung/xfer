#include "hash.h"
#include "math_safe.h"
#include "mem_safe.h"
#include "path_safe.h"
#include "session_internal.h"
#include "slab.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const char *bName(const char *p) {
  const char *a = strrchr(p, '/'), *b = strrchr(p, '\\');
  if (b && (!a || b > a)) {
    a = b;
  }
  return a ? a + 1 : p;
}
static XferStatus smPush(XferSourceMap *sm, const char *p) {
  size_t nb = 0, l = strlen(p);
  char **np;
  if (sm->count == UINT32_MAX ||
      xferSafeMulSize(&nb, (size_t)sm->count + 1u, sizeof(char *)) != XFER_OK) {
    return XFER_ERR_OVERFLOW;
  }
  np = realloc(sm->paths, nb);
  if (!np) {
    return XFER_ERR_NOMEM;
  }
  sm->paths = np;
  if (!(sm->paths[sm->count] = malloc(l + 1))) {
    return XFER_ERR_NOMEM;
  }
  memcpy(sm->paths[sm->count++], p, l + 1);
  return XFER_OK;
}
static XferStatus smPushIdx(XferSourceMap *sm, uint32_t idx) {
  size_t nb = 0;
  uint32_t *ni;
  if (sm->count == UINT32_MAX ||
      xferSafeMulSize(&nb, (size_t)sm->count + 1u, sizeof(uint32_t)) != XFER_OK) {
    return XFER_ERR_OVERFLOW;
  }
  ni = realloc(sm->entry_indices, nb);
  if (!ni) {
    return XFER_ERR_NOMEM;
  }
  sm->entry_indices = ni;
  sm->entry_indices[sm->count++] = idx;
  return XFER_OK;
}
static uint64_t dirSegHash(uint32_t pid, const char *seg, size_t sl) {
  uint8_t buf[260];
  xferPutLe32(buf, pid);
  memcpy(buf + 4, seg, sl);
  return xferHash64(buf, 4u + sl);
}
static XferStatus dirHtGrow(XferDirHash *ht, const XferManifest *m) {
  size_t nc = ht->cap ? (ht->cap * 2u) : 64u, mask = nc - 1u, i, nb = 0u;
  uint32_t *b;
  if (xferSafeMulSize(&nb, nc, sizeof(uint32_t)) != XFER_OK) {
    return XFER_ERR_OVERFLOW;
  }
  if (!(b = calloc(1u, nb))) {
    return XFER_ERR_NOMEM;
  }
  for (i = 0u; i < ht->cap; ++i) {
    uint32_t did = ht->buckets[i];
    if (did) {
      const XferDirEntry *d = xferManifestGetDir(m, did);
      size_t slot = (size_t)(dirSegHash(d->parent_dir_id, d->name, d->name_len) & mask);
      while (b[slot]) {
        slot = (slot + 1u) & mask;
      }
      b[slot] = did;
    }
  }
  free(ht->buckets);
  ht->buckets = b;
  ht->cap = nc;
  return XFER_OK;
}
static XferStatus ensureDirSeg(XferSession *s, uint32_t *odid, uint32_t pid, const char *seg,
                               size_t sl) {
  XferManifest *m = s->manifest;
  XferDirHash *ht = &s->dir_ht;
  size_t i;
  uint64_t h;
  XferStatus st;
  if (!sl || sl > 255u || (sl == 1u && seg[0] == '.') ||
      (sl == 2u && seg[0] == '.' && seg[1] == '.')) {
    return XFER_ERR_PATH_UNSAFE;
  }
  for (i = 0u; i < sl; ++i) {
    if (seg[i] == '\\' || seg[i] == '/' || !seg[i]) {
      return XFER_ERR_PATH_UNSAFE;
    }
  }
  h = dirSegHash(pid, seg, sl);
  if (ht->cap) {
    size_t mask = ht->cap - 1u, slot = (size_t)(h & mask);
    while (ht->buckets[slot]) {
      uint32_t did = ht->buckets[slot];
      const XferDirEntry *d = xferManifestGetDir(m, did);
      if (d->parent_dir_id == pid && d->name_len == sl && memcmp(d->name, seg, sl) == 0) {
        *odid = did;
        return XFER_OK;
      }
      slot = (slot + 1u) & mask;
    }
  }
  if ((st = xferManifestAddDir(m, odid, pid, seg, (uint16_t)sl)) != XFER_OK) {
    return st;
  }
  if (ht->count * 2u >= ht->cap && (st = dirHtGrow(ht, m)) != XFER_OK) {
    return st;
  }
  {
    size_t mask = ht->cap - 1u, slot = (size_t)(h & mask);
    while (ht->buckets[slot]) {
      slot = (slot + 1u) & mask;
    }
    ht->buckets[slot] = *odid;
    ht->count++;
  }
  return XFER_OK;
}
static XferStatus addProviderEntry(XferSession *s, size_t idx) {
  const XferOwnedSourceEntry *e = &s->src_entries[idx];
  const char *p = e->rel_path;
  uint32_t pid = 0, depth = 0;
  XferStatus st;
  if (!p || !p[0] || p[0] == '/' || p[0] == '\\') {
    return XFER_ERR_PATH_UNSAFE;
  }
  for (;;) {
    const char *sl = strchr(p, '/');
    size_t len = sl ? (size_t)(sl - p) : strlen(p);
    if (!len || len > 255u || (len == 1 && p[0] == '.') ||
        (len == 2 && p[0] == '.' && p[1] == '.')) {
      return XFER_ERR_PATH_UNSAFE;
    }
    if (sl) {
      if (++depth > 128u) {
        return XFER_ERR_PATH_UNSAFE;
      }
      if ((st = ensureDirSeg(s, &pid, pid, p, len)) != XFER_OK) {
        return st;
      }
      p = sl + 1;
      if (!p[0]) {
        return XFER_ERR_PATH_UNSAFE;
      }
    } else {
      size_t k;
      for (k = 0; k < len; ++k) {
        if (p[k] == '\\') {
          return XFER_ERR_PATH_UNSAFE;
        }
      }
      if (e->is_dir) {
        uint32_t did = 0;
        if (++depth > 128u) {
          return XFER_ERR_PATH_UNSAFE;
        }
        return ensureDirSeg(s, &did, pid, p, len);
      }
      if ((st = xferManifestAddFile(s->manifest, NULL, pid, p, (uint16_t)len, e->file_size,
                                    e->mtime_ns, e->mode_flags ? e->mode_flags : 0644)) !=
          XFER_OK) {
        return st;
      }
      return smPushIdx(&s->src_map, (uint32_t)idx);
    }
  }
}
static XferStatus openProviderFd(void *ud, uint32_t fid, const char *path, uint32_t fl,
                                 XferPalFile **of) {
  XferSession *s = ud;
  int fd = -1;
  XferStatus st;
  (void)path;
  if (!fid || fid > s->src_map.count || !s->src_open_fd) {
    return XFER_ERR_INVALID_ARG;
  }
  st = s->src_open_fd(s->src_open_ud, s->src_map.entry_indices[fid - 1], &fd);
  if (st != XFER_OK) {
    return st;
  }
  if (fd < 0) {
    return XFER_ERR_IO_OPEN;
  }
  return xferPalFileWrapFd(of, fd, fl);
}
static XferStatus scanDir(XferSession *s, const char *dp, uint32_t pid, uint32_t d) {
  XferPalDirScan *sc = NULL;
  XferPalDirEntry e;
  bool done = false;
  XferStatus st;
  if (d > 128) {
    return XFER_ERR_PATH_UNSAFE;
  }
  if ((st = xferPalDirScanOpen(&sc, dp)) != XFER_OK) {
    return st;
  }
  while (xferPalDirScanNext(sc, &e, &done) == XFER_OK && !done) {
    char full[4200];
    size_t nl = strlen(e.name);
    int nn;
    if (e.is_symlink) {
      XferEvent ev = {0};
      ev.type = XFER_EVT_FILE_WARNING;
      ev.status = XFER_ERR_PATH_UNSAFE;
      (void)xferStrCopy(ev.path_utf8, 512, e.name, NULL);
      xferSessEmit(s, &ev);
      continue;
    }
    nn = snprintf(full, sizeof(full), "%s/%s", dp, e.name);
    if (nn <= 0 || (size_t)nn >= sizeof(full)) {
      st = XFER_ERR_BUFFER_TOO_SMALL;
      break;
    }
    if (e.is_dir) {
      uint32_t did = 0;
      if ((st = xferManifestAddDir(s->manifest, &did, pid, e.name, (uint16_t)nl)) != XFER_OK ||
          (st = scanDir(s, full, did, d + 1)) != XFER_OK) {
        break;
      }
    } else if (e.is_regular) {
      if ((st = xferManifestAddFile(s->manifest, NULL, pid, e.name, (uint16_t)nl, e.file_size,
                                    e.mtime_ns, 0644)) != XFER_OK ||
          (st = smPush(&s->src_map, full)) != XFER_OK) {
        break;
      }
    }
  }
  xferPalDirScanClose(sc);
  return st;
}
static XferStatus sendSlabEx(XferDataChannel *ch, const XferSlabDesc *desc, uint8_t *rb,
                             const uint8_t *xtag) {
  XferSession *s = ch->sess;
  XferSlabHeader hdr;
  bool is_ar = (xtag != NULL);
  bool skip_h = (s->integrity_mode == XFER_INTEGRITY_FAST_TCP_ONLY) ||
                (s->integrity_mode == XFER_INTEGRITY_AEAD_ONLY && s->session_encrypted);
  XferSlabPrepOpts o = {s->enable_lz4 && (s->cap_flags & XFER_CAP_FLAG_LZ4) && !is_ar,
                        s->crypto_mode != XFER_CRYPTO_AT_REST, skip_h, s->session_encrypted, 7.2};
  uint8_t *wp = NULL, hb[48], tag[16];
  XferStatus st;
  uint64_t t0, t1;
  t0 = xferPalMonoNs();
  if ((st = xferSlabPrepareSend(&hdr, &wp, desc, rb, ch->scratch, ch->scratch_cap, &o)) !=
      XFER_OK) {
    return st;
  }
  if (s->session_encrypted) {
    hdr.flags |= XFER_SLAB_FLAG_AEAD;
  }
  if (is_ar) {
    hdr.flags |= XFER_SLAB_FLAG_AT_REST;
  }
  if ((st = xferCodecEncodeSlab(hb, 48, &hdr)) != XFER_OK) {
    return st;
  }
  t1 = xferPalMonoNs();
  if (t1 > t0) {
    (void)xferAtomicFetchAddU64(&s->prof_cpu_ns, t1 - t0, XFER_MO_RELAXED);
  }
  if (s->session_encrypted) {
    uint64_t c0 = t1, c1;
    xferCryptoLock(s->crypto, true, XFER_NONCE_DOMAIN_DATA, (uint8_t)ch->channel_id, hdr.slab_seq,
                   hb, 48, wp, hdr.wire_size, tag);
    c1 = xferPalMonoNs();
    if (c1 > c0) {
      (void)xferAtomicFetchAddU64(&s->prof_crypto_ns, c1 - c0, XFER_MO_RELAXED);
    }
    t1 = c1;
  }
  if (!xferRateGet(s->rate_limit) && s->transport->ops->sendVec) {
    XferConstIoVec v[4];
    size_t n = 0u;
    v[n++] = (XferConstIoVec){hb, 48u};
    if (hdr.wire_size) {
      v[n++] = (XferConstIoVec){wp, hdr.wire_size};
    }
    if (s->session_encrypted) {
      v[n++] = (XferConstIoVec){tag, 16u};
    }
    if (is_ar) {
      v[n++] = (XferConstIoVec){xtag, 16u};
    }
    st = s->transport->ops->sendVec(ch->conn, v, n, XFER_IDLE_TIMEOUT_MS, s->cancel);
    if (st == XFER_OK && hdr.wire_size) {
      (void)xferAtomicFetchAddU64(&s->wire_bytes_done, hdr.wire_size, XFER_MO_RELAXED);
    }
  } else {
    st = s->transport->ops->sendBuf(ch->conn, hb, 48, XFER_IDLE_TIMEOUT_MS, s->cancel);
    if (st == XFER_OK && hdr.wire_size) {
      st = xferSessSendRateLimited(s, ch->conn, wp, hdr.wire_size, XFER_IDLE_TIMEOUT_MS);
    }
    if (st == XFER_OK && s->session_encrypted) {
      st = s->transport->ops->sendBuf(ch->conn, tag, 16, XFER_IDLE_TIMEOUT_MS, s->cancel);
    }
    if (st == XFER_OK && is_ar) {
      st = s->transport->ops->sendBuf(ch->conn, xtag, 16, XFER_IDLE_TIMEOUT_MS, s->cancel);
    }
  }
  {
    uint64_t n1 = xferPalMonoNs();
    if (n1 > t1) {
      (void)xferAtomicFetchAddU64(&s->prof_net_ns, n1 - t1, XFER_MO_RELAXED);
    }
  }
  if (st == XFER_OK) {
    (void)xferAtomicFetchAddU64(&s->total_slabs_sent, 1, XFER_MO_RELAXED);
  }
  return st;
}
static XferStatus sendSlab(XferDataChannel *ch, const XferSlabDesc *desc, uint8_t *rb) {
  return sendSlabEx(ch, desc, rb, NULL);
}
static XferStatus bindCh(XferDataChannel *ch) {
  XferSession *s = ch->sess;
  XferDataBind db = {ch->channel_id, (uint8_t)ch->lane, {0}, {0}};
  uint8_t bb[40], ab[8];
  int32_t ack = 0;
  XferStatus st = XFER_ERR_BIND_FAILED;
  static const uint32_t k_backoff[4] = {250u, 500u, 800u, 1200u};
  int att;
  memcpy(db.session_id, s->session_id, 16);
  xferSessDeriveChannelToken(s, ch->channel_id, ch->lane, db.bind_token);
  (void)xferCodecEncodeDataBind(bb, 40, &db);
  for (att = 0; att < 5; ++att) {
    if (xferAtomicLoadU32(&s->cancel_flag, XFER_MO_ACQUIRE)) {
      return XFER_ERR_CANCELLED;
    }
    if ((st = s->transport->ops->connect(s->transport, &ch->conn, s->host, s->port, 5000,
                                         s->cancel)) == XFER_OK) {
      (void)s->transport->ops->setOpt(ch->conn, XFER_OPT_NODELAY, 1);
      if (s->enable_bbr) {
        (void)s->transport->ops->setOpt(ch->conn, XFER_OPT_CONGESTION_BBR, 1);
      }
      (void)s->transport->ops->setOpt(ch->conn, XFER_OPT_SNDBUF, 0);
      if ((st = s->transport->ops->sendBuf(ch->conn, bb, 40, 5000, s->cancel)) == XFER_OK &&
          (st = s->transport->ops->recvBuf(ch->conn, ab, 8, 5000, s->cancel)) == XFER_OK) {
        if (xferCodecDecodeDataAck(&ack, ab, 8) == XFER_OK && ack == 0) {
          return XFER_OK;
        }
        st = XFER_ERR_BIND_FAILED;
      }
      s->transport->ops->closeConn(ch->conn);
      ch->conn = NULL;
    }
    if (st != XFER_ERR_BIND_FAILED || att == 4) {
      break;
    }
    xferPalSleepMs(k_backoff[att]);
  }
  return st;
}
static int sendLW(void *arg) {
  XferDataChannel *ch = arg;
  XferSession *s = ch->sess;
  XferPalIoCtx *ic = NULL;
  XferLargeTask t;
  XferStatus st = XFER_OK;
  XferTransportCaps tcaps = {0};
  bool use_zc;
  if (s->transport->ops->getCaps) {
    s->transport->ops->getCaps(s->transport, &tcaps);
  }
  use_zc =
    (!s->session_encrypted && !s->enable_lz4 && s->integrity_mode == XFER_INTEGRITY_FAST_TCP_ONLY &&
     s->crypto_mode == XFER_CRYPTO_NONE && !s->has_source_provider &&
     (tcaps.cap_flags & XFER_TRANS_CAP_ZEROCOPY) != 0u &&
     s->transport->ops->sendFileZeroCopy != NULL);
  (void)xferPalIoCtxCreate(&ic);
  ch->slab_seq = 1;
  while (xferSessWaitIfPaused(s) && xferWorkQueuePopLarge(s->work_queue, &t)) {
    const XferFileEntry *f = xferManifestGetFile(s->manifest, t.file_id);
    XferPalFile *pf = NULL;
    XferBlock blk = {0};
    size_t got = 0;
    XferSlabDesc d;
    if (use_zc && !xferRateGet(s->rate_limit)) {
      uint8_t hb[48];
      XferSlabHeader hdr = {0};
      uint64_t n0, n1;
      st = xferFileTableAcquire(s->file_table, &pf, t.file_id, s->src_map.paths[t.file_id - 1],
                                XFER_OPEN_READ | XFER_OPEN_CONCURRENT | XFER_OPEN_SHARE_READ_ONLY,
                                0, false, s->cancel);
      if (st != XFER_OK) {
        break;
      }
      hdr.slab_type = 1u;
      hdr.flags = (uint8_t)(XFER_SLAB_FLAG_NO_HASH | (t.is_last ? XFER_SLAB_FLAG_LAST_CHUNK : 0u));
      hdr.channel_id = ch->channel_id;
      hdr.file_id = t.file_id;
      hdr.block_index = t.block_index;
      hdr.raw_size = t.raw_size;
      hdr.wire_size = t.raw_size;
      hdr.slab_seq = ch->slab_seq++;
      hdr.file_offset = t.file_offset;
      (void)xferCodecEncodeSlab(hb, 48, &hdr);
      n0 = xferPalMonoNs();
      st = s->transport->ops->sendBuf(ch->conn, hb, 48, XFER_IDLE_TIMEOUT_MS, s->cancel);
      if (st == XFER_OK && t.raw_size) {
        st = s->transport->ops->sendFileZeroCopy(ch->conn, pf, t.file_offset, t.raw_size,
                                                 XFER_IDLE_TIMEOUT_MS, s->cancel);
      }
      n1 = xferPalMonoNs();
      if (n1 > n0) {
        (void)xferAtomicFetchAddU64(&s->prof_net_ns, n1 - n0, XFER_MO_RELAXED);
      }
      if (st == XFER_OK && t.is_last) {
        XferPalFileStat fs;
        if (xferPalFileStatHandle(pf, &fs) != XFER_OK || fs.file_size != f->file_size ||
            fs.mtime_ns != f->mtime_ns) {
          st = XFER_ERR_SOURCE_CHANGED;
        }
      }
      xferPalFileDropCache(pf, t.file_offset, t.raw_size);
      xferFileTableRelease(s->file_table, t.file_id);
      if (st != XFER_OK) {
        break;
      }
      (void)xferAtomicFetchAddU64(&s->wire_bytes_done, t.raw_size, XFER_MO_RELAXED);
      (void)xferAtomicFetchAddU64(&s->total_slabs_sent, 1, XFER_MO_RELAXED);
      (void)xferAtomicFetchAddU32(&s->large_blocks_done, 1, XFER_MO_RELAXED);
      (void)xferAtomicFetchAddU64(&s->disk_bytes_done, t.raw_size, XFER_MO_RELAXED);
      continue;
    }
    if ((st = xferPoolWaiterAcquire(s->pool_waiter, &blk, XFER_LANE_LARGE, s->cancel)) != XFER_OK) {
      break;
    }
    st = xferFileTableAcquire(s->file_table, &pf, t.file_id,
                              s->has_source_provider ? NULL : s->src_map.paths[t.file_id - 1],
                              XFER_OPEN_READ | XFER_OPEN_CONCURRENT | XFER_OPEN_SHARE_READ_ONLY, 0,
                              false, s->cancel);
    if (st != XFER_OK) {
      (void)xferPoolWaiterRelease(s->pool_waiter, &blk);
      break;
    }
    {
      uint64_t d0 = xferPalMonoNs(), d1;
      st = xferPalFilePread(pf, &got, blk.data, t.raw_size, t.file_offset, ic);
      d1 = xferPalMonoNs();
      if (d1 > d0) {
        (void)xferAtomicFetchAddU64(&s->prof_disk_ns, d1 - d0, XFER_MO_RELAXED);
      }
    }
    if (st == XFER_OK && got != t.raw_size) {
      st = XFER_ERR_SOURCE_CHANGED;
    }
    if (st == XFER_OK && t.is_last) {
      bool sm = (s->src_provider_flags & XFER_SRC_FLAG_SKIP_MTIME_CHECK) != 0,
           ss = (s->src_provider_flags & XFER_SRC_FLAG_SKIP_STAT_SIZE_CHECK) != 0;
      if (!sm || !ss) {
        XferPalFileStat fs;
        if (xferPalFileStatHandle(pf, &fs) != XFER_OK || (!ss && fs.file_size != f->file_size) ||
            (!sm && fs.mtime_ns != f->mtime_ns)) {
          st = XFER_ERR_SOURCE_CHANGED;
        }
      }
    }
    xferPalFileDropCache(pf, t.file_offset, t.raw_size);
    xferFileTableRelease(s->file_table, t.file_id);
    if (st != XFER_OK) {
      (void)xferPoolWaiterRelease(s->pool_waiter, &blk);
      break;
    }
    d = (XferSlabDesc){1,          ch->channel_id, t.file_id,     t.block_index,
                       t.raw_size, ch->slab_seq++, t.file_offset, t.is_last};
    if (s->crypto_mode == XFER_CRYPTO_AT_REST) {
      uint8_t xtag[16];
      size_t fi = (size_t)(t.file_id - 1u);
      uint64_t c0 = xferPalMonoNs(), c1;
      xferXencLockChunk(blk.data, xtag, s->ar_hdrs + fi * 128u, s->ar_prefs + fi * 12u,
                        s->ar_fks + fi * 32u, t.block_index, t.raw_size, t.is_last);
      c1 = xferPalMonoNs();
      if (c1 > c0) {
        (void)xferAtomicFetchAddU64(&s->prof_crypto_ns, c1 - c0, XFER_MO_RELAXED);
      }
      st = sendSlabEx(ch, &d, blk.data, xtag);
    } else {
      st = sendSlab(ch, &d, blk.data);
    }
    (void)xferPoolWaiterRelease(s->pool_waiter, &blk);
    if (st != XFER_OK) {
      break;
    }
    (void)xferAtomicFetchAddU32(&s->large_blocks_done, 1, XFER_MO_RELAXED);
    (void)xferAtomicFetchAddU64(&s->disk_bytes_done, t.raw_size, XFER_MO_RELAXED);
  }
  xferPalIoCtxDestroy(ic);
  if (st != XFER_OK && st != XFER_ERR_CANCELLED) {
    ch->worker_err = st;
    xferSessFail(s, st, "Sender large worker failed");
  }
  return 0;
}
static int sendSW(void *arg) {
  XferDataChannel *ch = arg;
  XferSession *s = ch->sess;
  XferBlock blk = {0};
  XferBundlePacker pk = {0};
  bool have = false;
  uint32_t fid = 0;
  XferStatus st = XFER_OK;
  ch->slab_seq = 1;
  while (xferSessWaitIfPaused(s) && xferWorkQueuePopSmall(s->work_queue, &fid)) {
    const XferFileEntry *f = xferManifestGetFile(s->manifest, fid);
    uint8_t *dst = NULL;
    XferPalFile *pf = NULL;
    size_t got = 0;
    bool ar = (s->crypto_mode == XFER_CRYPTO_AT_REST);
    uint32_t wsz = ar ? xferXencSmallWireSize(f->file_size) : (uint32_t)f->file_size;
    if (!have) {
      if ((st = xferPoolWaiterAcquire(s->pool_waiter, &blk, XFER_LANE_SMALL, s->cancel)) !=
          XFER_OK) {
        break;
      }
      xferBundlePackInit(&pk, blk.data, blk.capacity);
      have = true;
    }
    if ((st = xferBundlePackReserve(&pk, &dst, fid, wsz)) == XFER_ERR_BUFFER_TOO_SMALL) {
      XferSlabDesc d = {2, ch->channel_id, 0, pk.entry_count, pk.cursor, ch->slab_seq++, 0, false};
      if ((st = sendSlab(ch, &d, blk.data)) != XFER_OK) {
        break;
      }
      xferBundlePackInit(&pk, blk.data, blk.capacity);
      st = xferBundlePackReserve(&pk, &dst, fid, wsz);
    }
    if (st != XFER_OK) {
      break;
    }
    if (ar) {
      size_t fi = (size_t)(fid - 1u);
      memcpy(dst, s->ar_hdrs + fi * 128u, 128u);
      if (f->file_size > 0u) {
        if ((st = s->has_source_provider
                    ? openProviderFd(s, fid, NULL, XFER_OPEN_READ, &pf)
                    : xferPalFileOpen(&pf, s->src_map.paths[fid - 1],
                                      XFER_OPEN_READ | XFER_OPEN_SHARE_READ_ONLY)) == XFER_OK) {
          uint64_t d0 = xferPalMonoNs(), d1;
          st = xferPalFilePread(pf, &got, dst + 128u, (size_t)f->file_size, 0, NULL);
          d1 = xferPalMonoNs();
          if (d1 > d0) {
            (void)xferAtomicFetchAddU64(&s->prof_disk_ns, d1 - d0, XFER_MO_RELAXED);
          }
          if (st == XFER_OK && got != f->file_size) {
            st = XFER_ERR_SOURCE_CHANGED;
          }
          xferPalFileClose(pf);
        }
        if (st == XFER_OK) {
          uint64_t c0 = xferPalMonoNs(), c1;
          xferXencLockChunk(dst + 128u, dst + 128u + f->file_size, dst, s->ar_prefs + fi * 12u,
                            s->ar_fks + fi * 32u, 0u, (uint32_t)f->file_size, true);
          c1 = xferPalMonoNs();
          if (c1 > c0) {
            (void)xferAtomicFetchAddU64(&s->prof_crypto_ns, c1 - c0, XFER_MO_RELAXED);
          }
        }
      }
    } else if ((st = s->has_source_provider
                       ? openProviderFd(s, fid, NULL, XFER_OPEN_READ, &pf)
                       : xferPalFileOpen(&pf, s->src_map.paths[fid - 1],
                                         XFER_OPEN_READ | XFER_OPEN_SHARE_READ_ONLY)) == XFER_OK) {
      uint64_t d0 = xferPalMonoNs(), d1;
      st = xferPalFilePread(pf, &got, dst, (size_t)f->file_size, 0, NULL);
      d1 = xferPalMonoNs();
      if (d1 > d0) {
        (void)xferAtomicFetchAddU64(&s->prof_disk_ns, d1 - d0, XFER_MO_RELAXED);
      }
      if (st == XFER_OK && got != f->file_size) {
        st = XFER_ERR_SOURCE_CHANGED;
      }
      xferPalFileClose(pf);
    }
    if (st != XFER_OK) {
      xferBundlePackAbort(&pk);
      if (s->error_policy == XFER_ON_ERR_SKIP_AND_REPORT) {
        XferFileSkipped fs = {fid, (int32_t)st};
        uint8_t fb[12];
        (void)xferCodecEncodeFileSkipped(fb, 12, &fs);
        (void)xferSessSendCtrl(s, XFER_MSG_FILE_SKIPPED, fb, 12, 30000);
        (void)xferAtomicFetchAddU32(&s->files_skipped, 1, XFER_MO_RELAXED);
        st = XFER_OK;
        continue;
      }
      break;
    }
    xferBundlePackCommit(&pk);
    (void)xferAtomicFetchAddU32(&s->files_done, 1, XFER_MO_RELAXED);
    (void)xferAtomicFetchAddU64(&s->disk_bytes_done, f->file_size, XFER_MO_RELAXED);
  }
  if (st == XFER_OK && have && pk.entry_count) {
    XferSlabDesc d = {2, ch->channel_id, 0, pk.entry_count, pk.cursor, ch->slab_seq++, 0, false};
    st = sendSlab(ch, &d, blk.data);
  }
  if (have) {
    (void)xferPoolWaiterRelease(s->pool_waiter, &blk);
  }
  if (st != XFER_OK && st != XFER_ERR_CANCELLED) {
    ch->worker_err = st;
    xferSessFail(s, st, "Sender small worker failed");
  }
  return 0;
}
static XferStatus authS(XferSession *s) {
  uint8_t ib[36], rb[52], rv[48], ct[36], cr[36];
  char sas[8] = {0};
  XferControlHeader ch;
  XferStatus st;
  if ((st = xferCryptoSenderBuildInit(s->crypto, ib)) != XFER_OK ||
      (st = xferSessSendCtrl(s, XFER_MSG_AUTH_INIT, ib, 36, s->auth_timeout_ms)) != XFER_OK ||
      (st = xferSessRecvCtrl(s, &ch, rb, 52, s->auth_timeout_ms, s->cancel)) != XFER_OK) {
    return st;
  }
  if (ch.msg_type != XFER_MSG_AUTH_RESP || ch.payload_len != 52 ||
      (st = xferCryptoSenderProcessResp(s->crypto, rb, rv, sas)) != XFER_OK ||
      (st = xferSessSendCtrl(s, XFER_MSG_AUTH_REVEAL, rv, 48, s->auth_timeout_ms)) != XFER_OK) {
    return st != XFER_OK ? st : XFER_ERR_PROTO_MALFORMED;
  }
  if (s->pairing_mode == XFER_PAIR_SAS) {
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
  if ((st = xferCryptoBuildConfirm(s->crypto, ct)) != XFER_OK ||
      (st = xferSessSendCtrl(s, XFER_MSG_AUTH_CONFIRM, ct, 36, s->auth_timeout_ms)) != XFER_OK ||
      (st = xferSessRecvCtrl(s, &ch, cr, 36, s->auth_timeout_ms, s->cancel)) != XFER_OK) {
    return st;
  }
  return (ch.msg_type == XFER_MSG_AUTH_CONFIRM && ch.payload_len == 36)
           ? xferCryptoVerifyConfirm(s->crypto, cr)
           : XFER_ERR_CRYPTO_AUTH_FAILED;
}
static XferStatus decodePeerErr(XferSession *s, const uint8_t *buf, uint32_t len) {
  XferErrorPayload ep;
  if (xferCodecDecodeError(&ep, buf, len) == XFER_OK) {
    XferStatus code = (ep.status_code != 0) ? (XferStatus)ep.status_code : XFER_ERR_PROTO_MALFORMED;
    xferSessLog(s, XFER_LOG_ERROR, 2, code, ep.related_file_id,
                ep.msg[0] ? ep.msg : "Peer reported error");
    return code;
  }
  xferSessLog(s, XFER_LOG_ERROR, 2, XFER_ERR_PROTO_MALFORMED, len,
              "Malformed ERROR frame from peer");
  return XFER_ERR_PROTO_MALFORMED;
}
int xferSessRunSender(XferSession *s) {
  XferHelloPayload hi = {0}, ack;
  uint8_t hb[320], mb[40], *cb = NULL;
  size_t hl = 0, si;
  XferControlHeader chdr;
  XferManifestMeta meta;
  uint32_t ph = 2;
  uint16_t i;
  XferStatus st;
  if ((st = s->transport->ops->connect(s->transport, &s->ctrl_conn, s->host, s->port,
                                       XFER_HANDSHAKE_TIMEOUT_MS, s->cancel)) != XFER_OK) {
    xferSessLog(s, XFER_LOG_ERROR, 2, st, s->port, "TCP connect failed");
    goto fin;
  }
  (void)s->transport->ops->setOpt(s->ctrl_conn, XFER_OPT_NODELAY, 1);
  memcpy(hi.session_id, s->session_id, 16);
  if (s->enable_lz4) {
    hi.cap_flags |= 1;
  }
  if (s->enable_resume) {
    hi.cap_flags |= 2;
  }
  if (s->integrity_mode == 1) {
    hi.cap_flags |= 4;
  }
  if (s->crypto_mode == XFER_CRYPTO_AT_REST) {
    hi.cap_flags |= XFER_CAP_FLAG_AT_REST;
  }
  hi.slab_size = s->req_slab_size;
  hi.max_channels = s->req_max_channels ? s->req_max_channels : 8u;
  hi.crypto_mode = (uint8_t)s->crypto_mode;
  hi.device_name_len = (uint16_t)strlen(s->device_name);
  memcpy(hi.device_name, s->device_name, hi.device_name_len);
  if ((st = xferCodecEncodeHello(hb, sizeof(hb), &hl, &hi, false)) != XFER_OK) {
    goto fin;
  }
  xferCryptoFeedTranscript(s->crypto, hb, hl);
  if ((st = xferSessSendCtrl(s, XFER_MSG_HELLO, hb, (uint32_t)hl, XFER_HANDSHAKE_TIMEOUT_MS)) !=
      XFER_OK) {
    xferSessLog(s, XFER_LOG_ERROR, 2, st, 0, "Failed to send HELLO");
    goto fin;
  }
  if ((st = xferSessRecvCtrl(s, &chdr, hb, sizeof(hb), XFER_HANDSHAKE_TIMEOUT_MS, s->cancel)) !=
      XFER_OK) {
    xferSessLog(s, XFER_LOG_ERROR, 2, st, 0, "Failed to receive HELLO_ACK");
    goto fin;
  }
  if (chdr.msg_type == XFER_MSG_ERROR) {
    st = decodePeerErr(s, hb, chdr.payload_len);
    goto fin;
  }
  if (chdr.msg_type != XFER_MSG_HELLO_ACK) {
    st = XFER_ERR_PROTO_MALFORMED;
    xferSessLog(s, XFER_LOG_ERROR, 2, st, chdr.msg_type, "Expected HELLO_ACK");
    goto fin;
  }
  if ((st = xferCodecDecodeHello(&ack, hb, chdr.payload_len, true)) != XFER_OK) {
    xferSessLog(s, XFER_LOG_ERROR, 2, st, chdr.payload_len, "Invalid HELLO_ACK payload");
    goto fin;
  }
  if (ack.crypto_mode != (uint8_t)s->crypto_mode) {
    st = XFER_ERR_CRYPTO_DOWNGRADE;
    xferSessLog(s, XFER_LOG_ERROR, 2, st, ack.crypto_mode, "Encryption mode mismatch in HELLO_ACK");
    goto fin;
  }
  xferCryptoFeedTranscript(s->crypto, hb, chdr.payload_len);
  memcpy(s->session_id, ack.session_id, 16);
  memcpy(s->plain_bind_token, ack.bind_token, 16);
  s->slab_size = ack.slab_size;
  s->cap_flags = ack.cap_flags;
  s->max_channels = ack.max_channels;
  if (s->crypto_mode) {
    xferSessSetState(s, XFER_STATE_AUTHENTICATING, XFER_OK);
    if ((st = authS(s)) != XFER_OK) {
      xferSessLog(s, XFER_LOG_ERROR, 2, st, 0, "Authentication failed");
      goto fin;
    }
  }
  xferSessSetState(s, XFER_STATE_MANIFEST_SYNC, XFER_OK);
  if ((st = xferManifestCreate(&s->manifest, s->slab_size, s->crypto_mode == 2,
                               s->max_manifest_bytes)) != XFER_OK) {
    goto fin;
  }
  if (s->has_source_provider) {
    for (si = 0; si < s->src_entry_count; ++si) {
      if ((st = addProviderEntry(s, si)) != XFER_OK) {
        goto fin;
      }
    }
  } else {
    for (si = 0; si < s->source_count; ++si) {
      XferPalFileStat fs;
      const char *bn = bName(s->source_paths[si]);
      if ((st = xferPalPathStat(s->source_paths[si], false, &fs)) != XFER_OK) {
        goto fin;
      }
      if (fs.is_symlink) {
        continue;
      }
      if (fs.is_dir) {
        uint32_t did = 0;
        if ((st = xferManifestAddDir(s->manifest, &did, 0, bn, (uint16_t)strlen(bn))) != XFER_OK ||
            (st = scanDir(s, s->source_paths[si], did, 1)) != XFER_OK) {
          goto fin;
        }
      } else if (fs.is_regular) {
        if ((st = xferManifestAddFile(s->manifest, NULL, 0, bn, (uint16_t)strlen(bn), fs.file_size,
                                      fs.mtime_ns, fs.mode_flags)) != XFER_OK ||
            (st = smPush(&s->src_map, s->source_paths[si])) != XFER_OK) {
          goto fin;
        }
      }
    }
  }
  if ((st = xferManifestFinalize(s->manifest, &meta)) != XFER_OK) {
    goto fin;
  }
  xferSessComputeTKey(s);
  xferAtomicStoreU64(&s->total_bytes, meta.total_data_bytes, XFER_MO_RELEASE);
  xferAtomicStoreU32(&s->total_files, meta.file_count, XFER_MO_RELEASE);
  xferAtomicStoreU32(&s->total_large_blocks, meta.total_large_blocks, XFER_MO_RELEASE);
  (void)xferCodecEncodeManifestMeta(mb, 40, &meta);
  if ((st = xferSessSendCtrl(s, XFER_MSG_MANIFEST_META, mb, 40, 30000)) != XFER_OK) {
    goto fin;
  }
  {
    size_t cc = s->slab_size < XFER_SLAB_DEFAULT_BYTES ? s->slab_size : XFER_SLAB_DEFAULT_BYTES;
    uint32_t ci = 0;
    bool done = !meta.chunk_count;
    if (!(cb = malloc(20 + cc))) {
      st = XFER_ERR_NOMEM;
      goto fin;
    }
    while (!done) {
      size_t rl = 0;
      XferManifestChunkHdr mch;
      if ((st = xferManifestWriteNextChunk(s->manifest, cb + 20, cc, &rl, &ci, &done)) != XFER_OK) {
        goto fin;
      }
      if (!rl) {
        break;
      }
      mch = (XferManifestChunkHdr){ci, (uint32_t)rl, (uint32_t)rl, xferHash64(cb + 20, rl)};
      (void)xferCodecEncodeManifestChunkHdr(cb, 20, &mch);
      if ((st = xferSessSendCtrl(s, XFER_MSG_MANIFEST_CHUNK, cb, (uint32_t)(20 + rl), 30000)) !=
          XFER_OK) {
        goto fin;
      }
    }
    free(cb);
    cb = NULL;
  }
  if ((st = xferBitmapCreate(&s->written_large, meta.total_large_blocks)) != XFER_OK ||
      (st = xferBitmapCreate(&s->small_done, meta.file_count)) != XFER_OK) {
    goto fin;
  }
  {
    size_t rc = 16 + s->slab_size;
    if (!(cb = malloc(rc))) {
      st = XFER_ERR_NOMEM;
      goto fin;
    }
    for (i = 0; i < 2; ++i) {
      XferResumeBitmapHdr rh;
      if ((st = xferSessRecvCtrl(s, &chdr, cb, rc, 30000, s->cancel)) != XFER_OK) {
        goto fin;
      }
      if (chdr.msg_type == XFER_MSG_ERROR) {
        st = decodePeerErr(s, cb, chdr.payload_len);
        goto fin;
      }
      if (chdr.msg_type != XFER_MSG_RESUME_BITMAP) {
        st = XFER_ERR_PROTO_MALFORMED;
        xferSessLog(s, XFER_LOG_ERROR, 2, st, chdr.msg_type, "Expected RESUME_BITMAP");
        goto fin;
      }
      if ((st = xferCodecDecodeResumeHdr(&rh, cb, chdr.payload_len)) != XFER_OK) {
        goto fin;
      }
      if (rh.data_len && (st = xferBitmapDeserializeSlice(
                            rh.bitmap_kind == 1 ? s->written_large : s->small_done, rh.bit_offset,
                            rh.total_bits, cb + 16, rh.data_len)) != XFER_OK) {
        goto fin;
      }
    }
    free(cb);
    cb = NULL;
  }
  if (s->crypto_mode == XFER_CRYPTO_AT_REST && meta.file_count > 0u) {
    uint8_t salt[16], kek[32];
    uint32_t fid, bcnt = 0u;
    size_t nb1 = 0u, nb2 = 0u, nb3 = 0u;
    if (xferSafeMulSize(&nb1, meta.file_count, 128u) != XFER_OK ||
        xferSafeMulSize(&nb2, meta.file_count, 32u) != XFER_OK ||
        xferSafeMulSize(&nb3, meta.file_count, 12u) != XFER_OK) {
      st = XFER_ERR_OVERFLOW;
      goto fin;
    }
    if ((st = xferPalRandomBytes(salt, 16u)) != XFER_OK ||
        (st = xferXencDeriveKek(kek, s->passphrase, s->passphrase_len, salt,
                                XFER_XENC_DEFAULT_MEM_KIB, XFER_XENC_DEFAULT_ITERS, NULL)) !=
          XFER_OK) {
      goto fin;
    }
    s->ar_hdrs = calloc(1u, nb1);
    s->ar_fks = calloc(1u, nb2);
    s->ar_prefs = calloc(1u, nb3);
    s->ar_count = meta.file_count;
    if (!s->ar_hdrs || !s->ar_fks || !s->ar_prefs) {
      xferMemZeroSecure(kek, 32u);
      st = XFER_ERR_NOMEM;
      goto fin;
    }
    if (!(cb = malloc(4u + 1024u * 132u))) {
      xferMemZeroSecure(kek, 32u);
      st = XFER_ERR_NOMEM;
      goto fin;
    }
    for (fid = 1u; fid <= meta.file_count; ++fid) {
      const XferFileEntry *fe = xferManifestGetFile(s->manifest, fid);
      size_t fi = (size_t)(fid - 1u);
      XferXencHeader xh = {0};
      xh.version = 1u;
      xh.argon2_lanes = 1u;
      xh.chunk_size = s->slab_size;
      xh.argon2_mem_kib = XFER_XENC_DEFAULT_MEM_KIB;
      xh.argon2_iters = XFER_XENC_DEFAULT_ITERS;
      xh.orig_file_size = fe->file_size;
      memcpy(xh.argon2_salt, salt, 16u);
      if ((st = xferPalRandomBytes(xh.wrap_nonce, 24u)) != XFER_OK ||
          (st = xferPalRandomBytes(xh.file_nonce_prefix, 12u)) != XFER_OK ||
          (st = xferPalRandomBytes(s->ar_fks + fi * 32u, 32u)) != XFER_OK ||
          (st = xferXencWrapKey(&xh, kek, s->ar_fks + fi * 32u)) != XFER_OK) {
        xferMemZeroSecure(kek, 32u);
        goto fin;
      }
      (void)xferXencEncodeHeader(s->ar_hdrs + fi * 128u, &xh);
      memcpy(s->ar_prefs + fi * 12u, xh.file_nonce_prefix, 12u);
      if (fe->block_count > 0u) {
        xferPutLe32(cb + 4u + bcnt * 132u, fid);
        memcpy(cb + 8u + bcnt * 132u, s->ar_hdrs + fi * 128u, 128u);
        bcnt++;
        if (bcnt == 1024u) {
          xferPutLe32(cb, bcnt);
          st = xferSessSendCtrl(s, XFER_MSG_AT_REST_META, cb, (uint32_t)(4u + bcnt * 132u), 30000);
          bcnt = 0u;
          if (st != XFER_OK) {
            xferMemZeroSecure(kek, 32u);
            goto fin;
          }
        }
      }
    }
    xferMemZeroSecure(kek, 32u);
    if (bcnt > 0u) {
      xferPutLe32(cb, bcnt);
      st = xferSessSendCtrl(s, XFER_MSG_AT_REST_META, cb, (uint32_t)(4u + bcnt * 132u), 30000);
      if (st != XFER_OK) {
        goto fin;
      }
    }
    xferPutLe32(cb, 0u);
    st = xferSessSendCtrl(s, XFER_MSG_AT_REST_META, cb, 4u, 30000);
    free(cb);
    cb = NULL;
    if (st != XFER_OK) {
      goto fin;
    }
  }
  {
    XferOpenFileTable *ft = NULL;
    if ((st = xferWorkQueueCreate(&s->work_queue, s->manifest, s->slab_size, s->crypto_mode == 2,
                                  s->written_large, s->small_done)) != XFER_OK ||
        (st = xferFileTableCreate(&ft, 64, NULL, NULL)) != XFER_OK) {
      goto fin;
    }
    xferPalMutexLock(s->state_mtx);
    s->file_table = ft;
    xferPalMutexUnlock(s->state_mtx);
  }
  if (s->has_source_provider) {
    xferFileTableSetOpener(s->file_table, openProviderFd, s);
  }
  {
    bool hl2 = xferWorkQueueLargeCount(s->work_queue) > 0,
         hs2 = xferWorkQueueSmallCount(s->work_queue) > 0;
    if ((st = xferSessAllocPool(s, hl2, hs2)) != XFER_OK) {
      goto fin;
    }
    xferPalCpuCoreCount(&ph, NULL);
    s->large_ch_count = hl2 ? (uint16_t)xferClampU32(ph / 2u, 1, 6) : 0;
    s->small_ch_count = hs2 ? (xferWorkQueueSmallCount(s->work_queue) > 1000 ? 2 : 1) : 0;
    if (s->large_ch_count + s->small_ch_count > s->max_channels) {
      if (s->small_ch_count > 1) {
        s->small_ch_count = 1;
      }
      if (s->large_ch_count + s->small_ch_count > s->max_channels && s->large_ch_count) {
        s->large_ch_count = (uint16_t)(s->max_channels - s->small_ch_count);
      }
    }
    s->total_ch_count = (uint16_t)(s->large_ch_count + s->small_ch_count);
    xferAtomicStoreU32(&s->active_ch_count, s->total_ch_count, XFER_MO_RELEASE);
  }
  xferSessSetState(s, XFER_STATE_TRANSFERRING, XFER_OK);
  for (i = 0; i < s->total_ch_count; ++i) {
    XferDataChannel *ch = &s->channels[i];
    ch->sess = s;
    ch->channel_id = (uint16_t)(i + 1);
    ch->lane = i < s->large_ch_count ? XFER_LANE_LARGE : XFER_LANE_SMALL;
    if (s->enable_lz4) {
      ch->scratch = malloc(s->slab_size);
      ch->scratch_cap = ch->scratch ? s->slab_size : 0;
    }
    if ((st = bindCh(ch)) != XFER_OK ||
        (st = xferPalThreadCreate(&ch->thr, ch->lane == 1 ? sendLW : sendSW, ch,
                                  ch->lane == 1 ? "xfer-sl" : "xfer-ss")) != XFER_OK) {
      goto joinw;
    }
  }
  for (i = 0; i < s->total_ch_count; ++i) {
    if (s->channels[i].thr) {
      (void)xferPalThreadJoin(s->channels[i].thr, NULL);
      s->channels[i].thr = NULL;
    }
    if (s->channels[i].conn) {
      s->transport->ops->shutdownConn(s->channels[i].conn);
    }
  }
  if (xferAtomicLoadU32(&s->cancel_flag, XFER_MO_ACQUIRE)) {
    st = (XferStatus)(int32_t)xferAtomicLoadU32(&s->last_error, XFER_MO_ACQUIRE);
    if (st == XFER_OK) {
      st = XFER_ERR_CANCELLED;
    }
    goto fin;
  }
  {
    XferSenderDrained sd = {xferAtomicLoadU64(&s->total_slabs_sent, XFER_MO_ACQUIRE),
                            xferAtomicLoadU32(&s->large_blocks_done, XFER_MO_ACQUIRE),
                            xferAtomicLoadU32(&s->files_skipped, XFER_MO_ACQUIRE)};
    uint8_t sdb[16];
    (void)xferCodecEncodeSenderDrained(sdb, 16, &sd);
    if ((st = xferSessSendCtrl(s, XFER_MSG_SENDER_DRAINED, sdb, 16, 30000)) != XFER_OK ||
        (st = xferSessRecvCtrl(s, &chdr, hb, sizeof(hb), 30000, s->cancel)) != XFER_OK) {
      goto fin;
    }
    if (chdr.msg_type == XFER_MSG_ERROR) {
      st = decodePeerErr(s, hb, chdr.payload_len);
      goto fin;
    }
    if (chdr.msg_type != XFER_MSG_SESSION_DONE) {
      st = XFER_ERR_PROTO_MALFORMED;
      goto fin;
    }
  }
  xferSessSetState(s, XFER_STATE_COMPLETED, XFER_OK);
  return 0;
joinw:
  xferSessFail(s, st, "Sender channel setup failed");
  for (i = 0; i < s->total_ch_count; ++i) {
    if (s->channels[i].conn) {
      s->transport->ops->shutdownConn(s->channels[i].conn);
    }
  }
  for (i = 0; i < s->total_ch_count; ++i) {
    if (s->channels[i].thr) {
      (void)xferPalThreadJoin(s->channels[i].thr, NULL);
      s->channels[i].thr = NULL;
    }
  }
fin:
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
