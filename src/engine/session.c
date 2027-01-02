#include "assert.h"
#include "math_safe.h"
#include "mem_safe.h"
#include "pal_net.h"
#include "session_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

XferStatus xferInboxInit(XferCtrlInbox *ib) {
  memset(ib, 0, sizeof(*ib));
  if (xferPalMutexCreate(&ib->mtx) != XFER_OK || xferPalCondCreate(&ib->not_empty) != XFER_OK ||
      xferPalCondCreate(&ib->not_full) != XFER_OK) {
    xferInboxDestroy(ib);
    return XFER_ERR_SYS_THREAD;
  }
  return XFER_OK;
}
void xferInboxDestroy(XferCtrlInbox *ib) {
  xferPalCondDestroy(ib->not_empty);
  xferPalCondDestroy(ib->not_full);
  xferPalMutexDestroy(ib->mtx);
  memset(ib, 0, sizeof(*ib));
}
void xferInboxWakeAll(XferCtrlInbox *ib) {
  if (ib->mtx) {
    xferPalMutexLock(ib->mtx);
    xferPalCondBroadcast(ib->not_empty);
    xferPalCondBroadcast(ib->not_full);
    xferPalMutexUnlock(ib->mtx);
  }
}
XferStatus xferInboxPush(XferCtrlInbox *ib, const XferCtrlMsg *m, XferPalCancel *c) {
  xferPalMutexLock(ib->mtx);
  while (ib->count == 32u) {
    if (xferPalCancelIsTriggered(c)) {
      xferPalMutexUnlock(ib->mtx);
      return XFER_ERR_CANCELLED;
    }
    (void)xferPalCondWaitTimeout(ib->not_full, ib->mtx, 25u);
  }
  ib->items[ib->tail] = *m;
  ib->tail = (ib->tail + 1u) & 31u;
  ib->count++;
  xferPalCondSignal(ib->not_empty);
  xferPalMutexUnlock(ib->mtx);
  return XFER_OK;
}
XferStatus xferInboxPop(XferCtrlInbox *ib, XferCtrlMsg *om, uint32_t ms) {
  xferPalMutexLock(ib->mtx);
  if (!ib->count && ms) {
    (void)xferPalCondWaitTimeout(ib->not_empty, ib->mtx, ms);
  }
  if (!ib->count) {
    xferPalMutexUnlock(ib->mtx);
    return XFER_ERR_TIMEOUT;
  }
  *om = ib->items[ib->head];
  ib->head = (ib->head + 1u) & 31u;
  ib->count--;
  xferPalCondSignal(ib->not_full);
  xferPalMutexUnlock(ib->mtx);
  return XFER_OK;
}
static void hex16(char o[33], const uint8_t i[16]) {
  static const char k[] = "0123456789abcdef";
  size_t j;
  for (j = 0; j < 16; ++j) {
    o[j * 2] = k[i[j] >> 4];
    o[j * 2 + 1] = k[i[j] & 15];
  }
  o[32] = '\0';
}
void xferSessComputeTKey(XferSession *s) {
  uint8_t b[32] = {0};
  xferPutLe64(b, xferManifestHash64(s->manifest));
  xferPutLe32(b + 8, xferManifestDirCount(s->manifest));
  xferPutLe32(b + 12, xferManifestFileCount(s->manifest));
  xferPutLe64(b + 16, xferManifestTotalDataBytes(s->manifest));
  xferPutLe32(b + 24, s->slab_size);
  b[28] = s->crypto_mode == XFER_CRYPTO_AT_REST ? 1 : 0;
  xferComputeTransferKey(s->transfer_key, b, 32);
  hex16(s->transfer_key_hex, s->transfer_key);
  if (s->role == XFER_ROLE_RECEIVER) {
    int n1 = snprintf(s->session_dir, sizeof(s->session_dir), "%s/.xfer_sessions/%s", s->dest_dir,
                      s->transfer_key_hex);
    if (n1 > 0 && (size_t)n1 < sizeof(s->session_dir)) {
      int n2 = snprintf(s->state_path, sizeof(s->state_path), "%s/state.xferstate", s->session_dir);
      (void)n2;
    }
  }
}
void xferSessEmit(XferSession *s, const XferEvent *ev) {
  if (s && s->event_cb && ev) {
    s->event_cb(ev, s->event_user_data);
  }
}
void xferSessLog(XferSession *s, XferLogLevel lv, uint8_t mod, XferStatus st, uint64_t a,
                 const char *m) {
  if (s && s->log_ring) {
    xferLogPush(s->log_ring, xferPalMonoNs(), lv, mod, (int32_t)st, a, m);
  }
}
void xferSessSetState(XferSession *s, XferState st, XferStatus err) {
  XferEvent ev = {0};
  xferAtomicStoreU32(&s->state, (uint32_t)st, XFER_MO_RELEASE);
  if (err != XFER_OK) {
    uint32_t e = 0;
    (void)xferAtomicCasStrongU32(&s->last_error, &e, (uint32_t)(int32_t)err, XFER_MO_ACQ_REL,
                                 XFER_MO_RELAXED);
  }
  ev.type = (st == 7 || st == 8 || st == 9) ? XFER_EVT_SESSION_ENDED : XFER_EVT_STATE_CHANGED;
  ev.state = st;
  ev.status = err;
  xferSessEmit(s, &ev);
}
void xferSessStoreSas(XferSession *s, const char sas[8], bool v) {
  uint8_t b[8] = {0};
  if (v && sas) {
    memcpy(b, sas, 6);
    b[7] = 1;
  }
  xferAtomicStoreU64(&s->sas_packed, xferGetLe64(b), XFER_MO_RELEASE);
}
bool xferSessWaitIfPaused(XferSession *s) {
  if (xferAtomicLoadU32(&s->cancel_flag, XFER_MO_ACQUIRE)) {
    return false;
  }
  if (!xferAtomicLoadU32(&s->pause_flag, XFER_MO_ACQUIRE)) {
    return true;
  }
  xferPalMutexLock(s->state_mtx);
  while (xferAtomicLoadU32(&s->pause_flag, XFER_MO_ACQUIRE) &&
         !xferAtomicLoadU32(&s->cancel_flag, XFER_MO_ACQUIRE)) {
    (void)xferPalCondWaitTimeout(s->state_cond, s->state_mtx, 50u);
  }
  xferPalMutexUnlock(s->state_mtx);
  return !xferAtomicLoadU32(&s->cancel_flag, XFER_MO_ACQUIRE);
}
void xferSessFail(XferSession *s, XferStatus err, const char *m) {
  uint32_t e = 0;
  if (xferAtomicCasStrongU32(&s->worker_failed, &e, 1u, XFER_MO_ACQ_REL, XFER_MO_RELAXED)) {
    uint32_t e0 = 0;
    (void)xferAtomicCasStrongU32(&s->last_error, &e0, (uint32_t)(int32_t)err, XFER_MO_ACQ_REL,
                                 XFER_MO_RELAXED);
    xferSessLog(s, XFER_LOG_ERROR, 1, err, 0, m ? m : xferStatusString(err));
    xferAtomicStoreU32(&s->cancel_flag, 1, XFER_MO_RELEASE);
    xferPalCancelTrigger(s->cancel);
    xferPalCancelTrigger(s->ctrl_rx_cancel);
    xferInboxWakeAll(&s->ctrl_inbox);
  }
}
void xferSessDeriveChannelToken(XferSession *s, uint16_t ch, XferLane l, uint8_t ot[16]) {
  if (s->crypto_mode && xferCryptoIsActive(s->crypto)) {
    (void)xferCryptoDeriveBindToken(s->crypto, ot, s->session_id, ch, (uint8_t)l);
  } else {
    memcpy(ot, s->plain_bind_token, 16);
  }
}
XferStatus xferSessAllocPool(XferSession *s, bool hl, bool hs) {
  size_t sl = s->pool_bytes / s->slab_size;
  uint32_t lq = 0, sq = 0;
  bool dual = hl && hs;
  XferStatus st;
  if (sl > 65536u) {
    sl = 65536u;
  }
  if (dual && sl < 4u) {
    sl = 4u;
  }
  if (!dual && sl < 2u) {
    sl = 2u;
  }
  {
    XferPool *pl = NULL;
    XferPoolWaiter *pw = NULL;
    if ((st = xferPoolComputeQuotas((uint32_t)sl, dual, &lq, &sq)) != XFER_OK ||
        (st = xferPoolCreate(&pl, s->slab_size, sl, lq, sq)) != XFER_OK ||
        (st = xferPoolWaiterCreate(&pw, pl)) != XFER_OK) {
      xferPoolWaiterDestroy(pw);
      xferPoolDestroy(pl);
      return st;
    }
    if (s->transport->ops->registerPool) {
      void *b = NULL;
      size_t sz = 0;
      xferPoolGetRegion(pl, &b, &sz);
      (void)s->transport->ops->registerPool(s->transport, b, sz);
    }
    xferPalMutexLock(s->state_mtx);
    s->pool = pl;
    s->pool_waiter = pw;
    xferPalMutexUnlock(s->state_mtx);
  }
  return XFER_OK;
}
XferStatus xferSessSendCtrl(XferSession *s, XferMsgType t, const uint8_t *p, uint32_t l,
                            uint32_t ms) {
  XferControlHeader h = {0};
  uint8_t hb[16], tag[16], *enc = NULL;
  XferStatus st;
  xferPalMutexLock(s->ctrl_tx_mtx);
  if (s->ctrl_tx_seq == UINT32_MAX) {
    xferPalMutexUnlock(s->ctrl_tx_mtx);
    return XFER_ERR_OVERFLOW;
  }
  h = (XferControlHeader){
    (uint8_t)t, s->session_encrypted ? XFER_CTRL_FLAG_ENCRYPTED : 0, 1, 0, l, s->ctrl_tx_seq++};
  if ((st = xferCodecEncodeControl(hb, 16, &h)) != XFER_OK) {
    goto d;
  }
  if (s->session_encrypted) {
    if (l) {
      if (!(enc = malloc(l))) {
        st = XFER_ERR_NOMEM;
        goto d;
      }
      memcpy(enc, p, l);
    }
    xferCryptoLock(s->crypto, true, XFER_NONCE_DOMAIN_CONTROL, 0, h.seq_no, hb, 16, enc, l, tag);
    if (s->transport->ops->sendVec) {
      XferConstIoVec v[3] = {{hb, 16}, {enc, l}, {tag, 16}};
      st = s->transport->ops->sendVec(s->ctrl_conn, v, 3u, ms, s->cancel);
    } else {
      st = s->transport->ops->sendBuf(s->ctrl_conn, hb, 16, ms, s->cancel);
      if (st == XFER_OK && l) {
        st = s->transport->ops->sendBuf(s->ctrl_conn, enc, l, ms, s->cancel);
      }
      if (st == XFER_OK) {
        st = s->transport->ops->sendBuf(s->ctrl_conn, tag, 16, ms, s->cancel);
      }
    }
  } else {
    if (s->transport->ops->sendVec) {
      XferConstIoVec v[2] = {{hb, 16}, {p, l}};
      st = s->transport->ops->sendVec(s->ctrl_conn, v, 2u, ms, s->cancel);
    } else {
      st = s->transport->ops->sendBuf(s->ctrl_conn, hb, 16, ms, s->cancel);
      if (st == XFER_OK && l) {
        st = s->transport->ops->sendBuf(s->ctrl_conn, p, l, ms, s->cancel);
      }
    }
  }
d:
  free(enc);
  xferPalMutexUnlock(s->ctrl_tx_mtx);
  return st;
}
XferStatus xferSessRecvCtrl(XferSession *s, XferControlHeader *oh, uint8_t *pb, size_t pc,
                            uint32_t ms, XferPalCancel *c) {
  uint8_t hb[16], tag[16];
  XferStatus st;
  if ((st = s->transport->ops->recvBuf(s->ctrl_conn, hb, 16, ms, c)) != XFER_OK ||
      (st = xferCodecDecodeControl(oh, hb, 16)) != XFER_OK) {
    return st;
  }
  if (oh->seq_no != s->ctrl_rx_seq) {
    return XFER_ERR_CRYPTO_AUTH_FAILED;
  }
  s->ctrl_rx_seq++;
  if (oh->payload_len > pc) {
    return XFER_ERR_PROTO_TOO_LARGE;
  }
  if (s->session_encrypted && !(oh->flags & XFER_CTRL_FLAG_ENCRYPTED)) {
    return XFER_ERR_CRYPTO_AUTH_FAILED;
  }
  if (!s->session_encrypted && (oh->flags & XFER_CTRL_FLAG_ENCRYPTED)) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  if (oh->payload_len &&
      (st = s->transport->ops->recvBuf(s->ctrl_conn, pb, oh->payload_len, ms, c)) != XFER_OK) {
    return st;
  }
  if (oh->flags & XFER_CTRL_FLAG_ENCRYPTED) {
    if ((st = s->transport->ops->recvBuf(s->ctrl_conn, tag, 16, ms, c)) != XFER_OK ||
        (st = xferCryptoUnlock(s->crypto, false, XFER_NONCE_DOMAIN_CONTROL, 0, oh->seq_no, hb, 16,
                               pb, oh->payload_len, tag)) != XFER_OK) {
      return st;
    }
  }
  return XFER_OK;
}
XferStatus xferSessSendRateLimited(XferSession *s, XferConn *c, const uint8_t *b, size_t l,
                                   uint32_t ms) {
  size_t off = 0;
  if (!l) {
    return XFER_OK;
  }
  if (!xferRateGet(s->rate_limit)) {
    XferStatus st = s->transport->ops->sendBuf(c, b, l, ms, s->cancel);
    if (st == XFER_OK) {
      (void)xferAtomicFetchAddU64(&s->wire_bytes_done, l, XFER_MO_RELAXED);
    }
    return st;
  }
  while (off < l) {
    size_t ch = l - off > 131072u ? 131072u : l - off;
    XferStatus st;
    if ((st = xferRateConsume(s->rate_limit, ch, s->cancel)) != XFER_OK ||
        (st = s->transport->ops->sendBuf(c, b + off, ch, ms, s->cancel)) != XFER_OK) {
      return st;
    }
    (void)xferAtomicFetchAddU64(&s->wire_bytes_done, ch, XFER_MO_RELAXED);
    off += ch;
  }
  return XFER_OK;
}
XferStatus xferSessPartPath(const XferSession *s, uint32_t fid, char *o, size_t cap) {
  int n = snprintf(o, cap, "%s/p_%u.part", s->session_dir, (unsigned)fid);
  return (n > 0 && (size_t)n < cap) ? XFER_OK : XFER_ERR_BUFFER_TOO_SMALL;
}
XferStatus xferSessFinalPath(const XferSession *s, uint32_t fid, char *o, size_t cap) {
  const XferFileEntry *f = xferManifestGetFile(s->manifest, fid);
  char rel[4096];
  const char *lf;
  int n;
  if (!f) {
    return XFER_ERR_INVALID_ARG;
  }
  lf = (s->resolved_dest_names && s->resolved_dest_names[fid - 1]) ? s->resolved_dest_names[fid - 1]
                                                                   : f->name;
  if (xferManifestBuildRelPath(s->manifest, f->parent_dir_id, lf, rel, 4096, NULL) != XFER_OK) {
    return XFER_ERR_BUFFER_TOO_SMALL;
  }
  n = snprintf(o, cap, s->crypto_mode == XFER_CRYPTO_AT_REST ? "%s/%s.xferenc" : "%s/%s",
               s->dest_dir, rel);
  return (n > 0 && (size_t)n < cap) ? XFER_OK : XFER_ERR_BUFFER_TOO_SMALL;
}
static int coordEntry(void *arg) {
  XferSession *s = arg;
  XferPalSleepToken *st = NULL;
  int rc;
  s->coord_tid = xferPalCurrentThreadId();
  s->start_mono_ns = xferPalMonoNs();
  (void)xferPalSleepInhibitAcquire(&st);
  rc = s->role == XFER_ROLE_SENDER ? xferSessRunSender(s) : xferSessRunReceiver(s);
  xferPalSleepInhibitRelease(st);
  return rc;
}
XFER_API void xferConfigInitDefault(XferConfig *o) {
  if (!o) {
    return;
  }
  memset(o, 0, sizeof(*o));
  o->struct_size = sizeof(*o);
  o->port = 47911u;
  o->slab_size = XFER_SLAB_DEFAULT_BYTES;
  o->pool_bytes = XFER_POOL_DEFAULT_BYTES;
  o->max_manifest_bytes = XFER_MANIFEST_DEFAULT_MAX_BYTES;
  o->crypto_mode = XFER_CRYPTO_TRANSIT;
  o->pairing_mode = XFER_PAIR_SAS;
  o->enable_lz4 = true;
  o->enable_resume = true;
  o->enable_async_finalize = true;
  o->auth_timeout_ms = 60000u;
}
XFER_API XferStatus xferSessionCreate(XferSession **out, const XferConfig *cfg) {
  XferSession *s = NULL;
  XferCryptoInitParams cp = {0};
  XferStatus st;
  size_t i;
  if (!out || !cfg || cfg->struct_size != sizeof(*cfg)) {
    return XFER_ERR_INVALID_ARG;
  }
  *out = NULL;
  if (cfg->crypto_mode == XFER_CRYPTO_AT_REST && cfg->role == 1 &&
      (!cfg->at_rest_passphrase || !cfg->at_rest_passphrase_len)) {
    return XFER_ERR_INVALID_ARG;
  }
  if (cfg->conflict_policy == XFER_CONFLICT_ASK && !cfg->event_cb) {
    return XFER_ERR_INVALID_ARG;
  }
  if (cfg->integrity_mode == XFER_INTEGRITY_AEAD_ONLY && cfg->crypto_mode == XFER_CRYPTO_NONE) {
    return XFER_ERR_INVALID_ARG;
  }
  if ((cfg->role != 1 && cfg->role != 2) ||
      (cfg->integrity_mode == 1 && (cfg->crypto_mode || cfg->enable_lz4)) ||
      (cfg->role == 1 &&
       (!cfg->host || ((cfg->source_count > 0) == (cfg->source_provider != NULL)))) ||
      (cfg->role == 2 && (!cfg->dest_dir || !cfg->dest_dir[0]))) {
    return XFER_ERR_INVALID_ARG;
  }
  if (cfg->role == 1 && cfg->source_provider &&
      (cfg->source_provider->struct_size != sizeof(XferSourceProvider) ||
       !cfg->source_provider->entries || !cfg->source_provider->entry_count ||
       !cfg->source_provider->open_fd)) {
    return XFER_ERR_INVALID_ARG;
  }
  if (cfg->role == 1 && cfg->source_count && !cfg->source_paths) {
    return XFER_ERR_INVALID_ARG;
  }
  if ((st = xferPalInit()) != XFER_OK) {
    return st;
  }
  if (!(s = calloc(1, sizeof(*s)))) {
    xferPalShutdown();
    return XFER_ERR_NOMEM;
  }
  s->role = cfg->role;
  s->port = cfg->port;
  s->req_slab_size = cfg->slab_size ? cfg->slab_size : XFER_SLAB_DEFAULT_BYTES;
  s->pool_bytes = cfg->pool_bytes ? cfg->pool_bytes : XFER_POOL_DEFAULT_BYTES;
  s->max_manifest_bytes =
    cfg->max_manifest_bytes ? cfg->max_manifest_bytes : XFER_MANIFEST_DEFAULT_MAX_BYTES;
  s->req_max_channels = cfg->max_channels;
  s->crypto_mode = cfg->crypto_mode;
  s->pairing_mode = cfg->pairing_mode ? cfg->pairing_mode : XFER_PAIR_SAS;
  s->conflict_policy = cfg->conflict_policy;
  s->integrity_mode = cfg->integrity_mode;
  s->error_policy = cfg->error_policy;
  s->enable_lz4 = cfg->enable_lz4 && (cfg->crypto_mode != XFER_CRYPTO_AT_REST);
  s->enable_resume = cfg->enable_resume && (cfg->crypto_mode != XFER_CRYPTO_AT_REST);
  s->enable_bbr = cfg->enable_bbr;
  s->enable_async_finalize = cfg->enable_async_finalize;
  s->auth_timeout_ms = cfg->auth_timeout_ms ? cfg->auth_timeout_ms : 60000u;
  s->event_cb = cfg->event_cb;
  s->event_user_data = cfg->event_user_data;
  if (!xferIsPow2U32(s->req_slab_size) || s->req_slab_size < XFER_SLAB_MIN_BYTES ||
      s->req_slab_size > XFER_SLAB_MAX_BYTES || s->pool_bytes < (size_t)s->req_slab_size * 2u) {
    st = XFER_ERR_INVALID_ARG;
    goto fail;
  }
  if (cfg->host) {
    (void)xferStrCopy(s->host, 128, cfg->host, NULL);
  }
  if (cfg->dest_dir) {
    (void)xferStrCopy(s->dest_dir, 4096, cfg->dest_dir, NULL);
  }
  if (cfg->device_name && cfg->device_name[0]) {
    (void)xferStrCopy(s->device_name, 129, cfg->device_name, NULL);
  } else if (xferPalNetGetHostname(s->device_name, 129) != XFER_OK) {
    (void)xferStrCopy(s->device_name, 129, "XFER-Device", NULL);
  }
  if (cfg->source_count) {
    if (!(s->source_paths = calloc(cfg->source_count, sizeof(char *)))) {
      st = XFER_ERR_NOMEM;
      goto fail;
    }
    for (i = 0; i < cfg->source_count; ++i) {
      size_t l = strlen(cfg->source_paths[i]);
      if (!(s->source_paths[i] = malloc(l + 1))) {
        st = XFER_ERR_NOMEM;
        goto fail;
      }
      memcpy(s->source_paths[i], cfg->source_paths[i], l + 1);
      s->source_count++;
    }
  }
  if (cfg->source_provider) {
    size_t ec = cfg->source_provider->entry_count;
    s->has_source_provider = true;
    s->src_provider_flags = cfg->source_provider->flags;
    s->src_open_fd = cfg->source_provider->open_fd;
    s->src_open_ud = cfg->source_provider->user_data;
    if (!(s->src_entries = calloc(ec, sizeof(XferOwnedSourceEntry)))) {
      st = XFER_ERR_NOMEM;
      goto fail;
    }
    for (i = 0; i < ec; ++i) {
      const XferSourceEntry *e = &cfg->source_provider->entries[i];
      size_t rl;
      if (!e->rel_path || !e->rel_path[0] || (e->is_dir && e->file_size != 0u)) {
        st = XFER_ERR_INVALID_ARG;
        goto fail;
      }
      rl = strlen(e->rel_path);
      if (!(s->src_entries[i].rel_path = malloc(rl + 1))) {
        st = XFER_ERR_NOMEM;
        goto fail;
      }
      memcpy(s->src_entries[i].rel_path, e->rel_path, rl + 1);
      s->src_entries[i].file_size = e->file_size;
      s->src_entries[i].mtime_ns = e->mtime_ns;
      s->src_entries[i].mode_flags = e->mode_flags;
      s->src_entries[i].is_dir = e->is_dir;
      s->src_entry_count++;
    }
  }
  if (cfg->at_rest_passphrase && cfg->at_rest_passphrase_len) {
    if (!(s->passphrase = malloc(cfg->at_rest_passphrase_len))) {
      st = XFER_ERR_NOMEM;
      goto fail;
    }
    memcpy(s->passphrase, cfg->at_rest_passphrase, cfg->at_rest_passphrase_len);
    s->passphrase_len = cfg->at_rest_passphrase_len;
  }
  if ((st = xferPalRandomBytes(s->session_id, 16)) != XFER_OK ||
      (st = xferPalRandomBytes(s->qr_psk, 16)) != XFER_OK) {
    goto fail;
  }
  s->has_qr_psk = true;
  if (cfg->qr_psk) {
    memcpy(s->qr_psk, cfg->qr_psk, 16);
  }
  if (cfg->expected_peer_pubkey) {
    memcpy(s->expected_peer_pk, cfg->expected_peer_pubkey, 32);
    s->has_expected_peer_pk = true;
  }
  cp.role = s->role;
  cp.mode = s->crypto_mode;
  cp.pairing_mode = s->pairing_mode;
  if ((st = xferPalRandomBytes(cp.local_sk, 32)) != XFER_OK ||
      (st = xferPalRandomBytes(cp.local_nonce, 16)) != XFER_OK) {
    goto fail;
  }
  memcpy(cp.qr_psk, s->qr_psk, 16);
  cp.has_qr_psk = true;
  memcpy(cp.expected_peer_pk, s->expected_peer_pk, 32);
  cp.has_expected_peer_pk = s->has_expected_peer_pk;
  st = xferCryptoCreate(&s->crypto, &cp);
  xferMemZeroSecure(&cp, sizeof(cp));
  if (st != XFER_OK) {
    goto fail;
  }
  if (cfg->custom_transport) {
    s->transport = cfg->custom_transport;
  } else {
    if ((st = xferTransportTcpCreate(&s->transport)) != XFER_OK) {
      goto fail;
    }
    s->owns_transport = true;
  }
  if (xferPalCancelCreate(&s->cancel) != XFER_OK ||
      xferPalCancelCreate(&s->ctrl_rx_cancel) != XFER_OK ||
      xferPalMutexCreate(&s->ctrl_tx_mtx) != XFER_OK ||
      xferPalMutexCreate(&s->state_mtx) != XFER_OK ||
      xferPalCondCreate(&s->state_cond) != XFER_OK || xferInboxInit(&s->ctrl_inbox) != XFER_OK ||
      xferRateCreate(&s->rate_limit, cfg->rate_limit_bps) != XFER_OK ||
      xferLogCreate(&s->log_ring, 256) != XFER_OK) {
    st = XFER_ERR_SYS_THREAD;
    goto fail;
  }
  *out = s;
  return XFER_OK;
fail:
  xferSessionDestroy(s);
  return st;
}
XFER_API void xferSessionDestroy(XferSession *s) {
  size_t i;
  if (!s) {
    return;
  }
  if (s->coord_thr) {
    XFER_ASSERT(xferPalCurrentThreadId() != s->coord_tid);
    (void)xferSessionCancel(s, true);
    (void)xferPalThreadJoin(s->coord_thr, NULL);
    s->coord_thr = NULL;
  }
  for (i = 0; i < 8; ++i) {
    free(s->channels[i].scratch);
    if (s->channels[i].conn) {
      s->transport->ops->closeConn(s->channels[i].conn);
    }
  }
  if (s->ctrl_conn) {
    s->transport->ops->closeConn(s->ctrl_conn);
  }
  if (s->listener) {
    s->transport->ops->closeListener(s->listener);
  }
  xferFileTableDestroy(s->file_table);
  xferWorkQueueDestroy(s->work_queue);
  xferBitmapDestroy(s->written_large);
  xferBitmapDestroy(s->durable_large);
  xferBitmapDestroy(s->small_done);
  for (i = 0; i < s->src_map.count; ++i) {
    if (s->src_map.paths) {
      free(s->src_map.paths[i]);
    }
  }
  free(s->src_map.paths);
  free(s->src_map.entry_indices);
  for (i = 0; i < s->src_entry_count; ++i) {
    free(s->src_entries[i].rel_path);
  }
  free(s->src_entries);
  free(s->dir_ht.buckets);
  if (s->ar_fks) {
    xferMemZeroSecure(s->ar_fks, (size_t)s->ar_count * 32u);
    free(s->ar_fks);
  }
  free(s->ar_hdrs);
  free(s->ar_prefs);
  if (s->resolved_dest_names && s->manifest) {
    uint32_t fc = xferManifestFileCount(s->manifest);
    for (i = 0; i < fc; ++i) {
      free(s->resolved_dest_names[i]);
    }
    free(s->resolved_dest_names);
  }
  free(s->remaining_blocks);
  xferManifestDestroy(s->manifest);
  if (s->pool && s->transport && s->transport->ops->unregisterPool) {
    void *b = NULL;
    xferPoolGetRegion(s->pool, &b, NULL);
    s->transport->ops->unregisterPool(s->transport, b);
  }
  xferPoolWaiterDestroy(s->pool_waiter);
  xferPoolDestroy(s->pool);
  xferCryptoDestroy(s->crypto);
  if (s->owns_transport && s->transport) {
    s->transport->ops->destroy(s->transport);
  }
  xferLogDestroy(s->log_ring);
  xferRateDestroy(s->rate_limit);
  xferInboxDestroy(&s->ctrl_inbox);
  xferPalCondDestroy(s->state_cond);
  xferPalMutexDestroy(s->state_mtx);
  xferPalMutexDestroy(s->ctrl_tx_mtx);
  xferPalCancelDestroy(s->ctrl_rx_cancel);
  xferPalCancelDestroy(s->cancel);
  if (s->passphrase) {
    xferMemZeroSecure(s->passphrase, s->passphrase_len);
    free(s->passphrase);
  }
  for (i = 0; i < s->source_count; ++i) {
    free(s->source_paths[i]);
  }
  free(s->source_paths);
  xferMemZeroSecure(s->qr_psk, 16);
  free(s);
  xferPalShutdown();
}
XFER_API XferStatus xferSessionStart(XferSession *s) {
  uint32_t e = 0;
  XferStatus st;
  if (!s) {
    return XFER_ERR_INVALID_ARG;
  }
  if (!xferAtomicCasStrongU32(&s->state, &e, 1u, XFER_MO_ACQ_REL, XFER_MO_RELAXED)) {
    return XFER_ERR_INVALID_STATE;
  }
  if (s->role == 2) {
    uint16_t bp = 0;
    if ((st = s->transport->ops->listen(s->transport, &s->listener, s->host[0] ? s->host : NULL,
                                        s->port)) != XFER_OK) {
      xferSessSetState(s, XFER_STATE_FAILED, st);
      return st;
    }
    if (s->transport->ops->listenerGetPort(s->listener, &bp) == XFER_OK) {
      xferAtomicStoreU32(&s->bound_port, bp, XFER_MO_RELEASE);
    }
  }
  if ((st = xferPalThreadCreate(&s->coord_thr, coordEntry, s, "xfer-coord")) != XFER_OK) {
    xferSessSetState(s, XFER_STATE_FAILED, st);
    return st;
  }
  return XFER_OK;
}
XFER_API XferStatus xferSessionPause(XferSession *s) {
  uint32_t e = (uint32_t)XFER_STATE_TRANSFERRING;
  if (!s) {
    return XFER_ERR_INVALID_ARG;
  }
  xferAtomicStoreU32(&s->pause_flag, 1u, XFER_MO_RELEASE);
  if (xferAtomicCasStrongU32(&s->state, &e, (uint32_t)XFER_STATE_PAUSED, XFER_MO_ACQ_REL,
                             XFER_MO_RELAXED)) {
    XferEvent ev = {0};
    ev.type = XFER_EVT_STATE_CHANGED;
    ev.state = XFER_STATE_PAUSED;
    xferSessEmit(s, &ev);
    if (s->role == XFER_ROLE_SENDER && s->ctrl_conn) {
      (void)xferSessSendCtrl(s, XFER_MSG_PAUSE, NULL, 0, 1000);
    }
  }
  return XFER_OK;
}
XFER_API XferStatus xferSessionResume(XferSession *s) {
  uint32_t e = (uint32_t)XFER_STATE_PAUSED;
  if (!s) {
    return XFER_ERR_INVALID_ARG;
  }
  xferPalMutexLock(s->state_mtx);
  xferAtomicStoreU32(&s->pause_flag, 0u, XFER_MO_RELEASE);
  xferPalCondBroadcast(s->state_cond);
  xferPalMutexUnlock(s->state_mtx);
  if (xferAtomicCasStrongU32(&s->state, &e, (uint32_t)XFER_STATE_TRANSFERRING, XFER_MO_ACQ_REL,
                             XFER_MO_RELAXED)) {
    XferEvent ev = {0};
    ev.type = XFER_EVT_STATE_CHANGED;
    ev.state = XFER_STATE_TRANSFERRING;
    xferSessEmit(s, &ev);
    if (s->role == XFER_ROLE_SENDER && s->ctrl_conn) {
      (void)xferSessSendCtrl(s, XFER_MSG_RESUME, NULL, 0, 1000);
    }
  }
  return XFER_OK;
}
XFER_API XferStatus xferSessionCancel(XferSession *s, bool kp) {
  if (!s) {
    return XFER_ERR_INVALID_ARG;
  }
  xferAtomicStoreU32(&s->keep_partial, kp ? 1 : 0, XFER_MO_RELEASE);
  xferAtomicStoreU32(&s->cancel_flag, 1, XFER_MO_RELEASE);
  xferPalCancelTrigger(s->cancel);
  xferPalCancelTrigger(s->ctrl_rx_cancel);
  xferInboxWakeAll(&s->ctrl_inbox);
  {
    XferPoolWaiter *pw = NULL;
    XferOpenFileTable *ft = NULL;
    xferPalMutexLock(s->state_mtx);
    pw = s->pool_waiter;
    ft = s->file_table;
    xferPalCondBroadcast(s->state_cond);
    xferPalMutexUnlock(s->state_mtx);
    xferPoolWaiterWakeAll(pw);
    xferFileTableWakeAll(ft);
    xferRateWakeAll(s->rate_limit);
  }
  return XFER_OK;
}
XFER_API XferStatus xferSessionConfirmAuth(XferSession *s, bool acc) {
  if (!s) {
    return XFER_ERR_INVALID_ARG;
  }
  xferPalMutexLock(s->state_mtx);
  xferAtomicStoreU32(&s->auth_decision, acc ? 1 : 2, XFER_MO_RELEASE);
  xferPalCondBroadcast(s->state_cond);
  xferPalMutexUnlock(s->state_mtx);
  return XFER_OK;
}
XFER_API XferStatus xferSessionResolveConflict(XferSession *s, uint32_t fid, XferConflictPolicy d) {
  if (!s ||
      (d != XFER_CONFLICT_AUTO_RENAME && d != XFER_CONFLICT_OVERWRITE && d != XFER_CONFLICT_SKIP)) {
    return XFER_ERR_INVALID_ARG;
  }
  xferPalMutexLock(s->state_mtx);
  if (xferAtomicLoadU32(&s->conflict_file_id, XFER_MO_ACQUIRE) == fid || !fid) {
    xferAtomicStoreU32(&s->conflict_decision, (uint32_t)d, XFER_MO_RELEASE);
    xferAtomicStoreU32(&s->conflict_pending, 0, XFER_MO_RELEASE);
    xferPalCondBroadcast(s->state_cond);
  }
  xferPalMutexUnlock(s->state_mtx);
  return XFER_OK;
}
XFER_API XferStatus xferSessionSetRateLimit(XferSession *s, uint64_t b) {
  if (!s) {
    return XFER_ERR_INVALID_ARG;
  }
  xferRateSet(s->rate_limit, b);
  return XFER_OK;
}
XFER_API XferState xferSessionGetState(const XferSession *s) {
  return s ? (XferState)xferAtomicLoadU32(&s->state, XFER_MO_ACQUIRE) : XFER_STATE_IDLE;
}
XFER_API XferStatus xferSessionGetBoundPort(const XferSession *s, uint16_t *p) {
  if (!s || !p) {
    return XFER_ERR_INVALID_ARG;
  }
  *p = (uint16_t)xferAtomicLoadU32(&s->bound_port, XFER_MO_ACQUIRE);
  return XFER_OK;
}
XFER_API XferStatus xferSessionGetLocalPairingInfo(const XferSession *s, uint8_t pk[32],
                                                   uint8_t psk[16]) {
  if (!s || !pk || !psk) {
    return XFER_ERR_INVALID_ARG;
  }
  xferCryptoGetLocalPubkey(s->crypto, pk);
  memcpy(psk, s->qr_psk, 16);
  return XFER_OK;
}
XFER_API XferStatus xferSessionGetPeerPubkey(const XferSession *s, uint8_t pk[32], bool *ov) {
  bool v;
  if (!s || !pk || !ov) {
    return XFER_ERR_INVALID_ARG;
  }
  v = xferCryptoGetPeerPubkey(s->crypto, pk);
  *ov = v;
  if (!v) {
    memset(pk, 0, 32);
  }
  return XFER_OK;
}
XFER_API XferStatus xferPubkeyFingerprint(char oh[65], const uint8_t pk[32]) {
  static const char k[] = "0123456789abcdef";
  uint8_t h[32];
  size_t i;
  if (!oh || !pk) {
    return XFER_ERR_INVALID_ARG;
  }
  xferCryptoHash256(h, pk, 32);
  for (i = 0u; i < 32u; ++i) {
    oh[i * 2u] = k[h[i] >> 4];
    oh[i * 2u + 1u] = k[h[i] & 15u];
  }
  oh[64] = '\0';
  return XFER_OK;
}
XFER_API XferStatus xferSessionGetStats(const XferSession *s, XferStats *o) {
  uint8_t sb[8];
  if (!s || !o) {
    return XFER_ERR_INVALID_ARG;
  }
  memset(o, 0, sizeof(*o));
  o->state = (XferState)xferAtomicLoadU32(&s->state, XFER_MO_ACQUIRE);
  o->last_error = (XferStatus)(int32_t)xferAtomicLoadU32(&s->last_error, XFER_MO_ACQUIRE);
  o->total_bytes = xferAtomicLoadU64(&s->total_bytes, XFER_MO_RELAXED);
  o->wire_bytes_done = xferAtomicLoadU64(&s->wire_bytes_done, XFER_MO_RELAXED);
  o->disk_bytes_done = xferAtomicLoadU64(&s->disk_bytes_done, XFER_MO_RELAXED);
  if (o->total_bytes) {
    if (o->wire_bytes_done > o->total_bytes) {
      o->wire_bytes_done = o->total_bytes;
    }
    if (o->disk_bytes_done > o->total_bytes) {
      o->disk_bytes_done = o->total_bytes;
    }
  }
  o->total_files = xferAtomicLoadU32(&s->total_files, XFER_MO_RELAXED);
  o->files_done = xferAtomicLoadU32(&s->files_done, XFER_MO_RELAXED);
  o->files_skipped = xferAtomicLoadU32(&s->files_skipped, XFER_MO_RELAXED);
  o->total_large_blocks = xferAtomicLoadU32(&s->total_large_blocks, XFER_MO_RELAXED);
  o->large_blocks_done = xferAtomicLoadU32(&s->large_blocks_done, XFER_MO_RELAXED);
  o->net_bps = xferAtomicLoadU64(&s->net_bps, XFER_MO_RELAXED);
  o->disk_bps = xferAtomicLoadU64(&s->disk_bps, XFER_MO_RELAXED);
  if (s->start_mono_ns) {
    uint64_t now = xferPalMonoNs();
    if (now > s->start_mono_ns) {
      o->elapsed_ms = (now - s->start_mono_ns) / UINT64_C(1000000);
    }
  }
  if (o->net_bps && o->total_bytes > o->disk_bytes_done) {
    o->eta_seconds = (o->total_bytes - o->disk_bytes_done) / o->net_bps;
  }
  {
    XferPool *pl = NULL;
    xferPalMutexLock(s->state_mtx);
    pl = s->pool;
    xferPalMutexUnlock(s->state_mtx);
    xferPoolGetUsage(pl, &o->pool_used_large, &o->pool_used_small, &o->pool_total);
  }
  o->active_channels = (uint16_t)xferAtomicLoadU32(&s->active_ch_count, XFER_MO_RELAXED);
  o->log_dropped = xferLogDropped(s->log_ring);
  xferPutLe64(sb, xferAtomicLoadU64(&s->sas_packed, XFER_MO_ACQUIRE));
  if (sb[7] == 1) {
    memcpy(o->sas_code, sb, 6);
    o->sas_valid = true;
  }
  o->is_encrypted = (s->crypto_mode != 0);
  o->is_at_rest = (s->crypto_mode == 2);
  o->prof_disk_ns = xferAtomicLoadU64(&s->prof_disk_ns, XFER_MO_RELAXED);
  o->prof_cpu_ns = xferAtomicLoadU64(&s->prof_cpu_ns, XFER_MO_RELAXED);
  o->prof_crypto_ns = xferAtomicLoadU64(&s->prof_crypto_ns, XFER_MO_RELAXED);
  o->prof_net_ns = xferAtomicLoadU64(&s->prof_net_ns, XFER_MO_RELAXED);
  return XFER_OK;
}
XFER_API XferStatus xferSessionPopLog(XferSession *s, XferLogEntry *e) {
  return (s && e) ? xferLogPop(s->log_ring, e) : XFER_ERR_INVALID_ARG;
}
