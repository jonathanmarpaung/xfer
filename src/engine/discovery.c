#include "xfer/discovery.h"

#include "atomic.h"
#include "codec.h"
#include "discovery_codec.h"
#include "mem_safe.h"
#include "pal.h"
#include "pal_net.h"

#include "xfer/types.h"
#include "xfer/version.h"

#include <stdlib.h>
#include <string.h>
struct XferDiscovery {
  uint16_t port, tcp;
  uint64_t iid, drop;
  uint32_t ttl;
  XferPalMutex *m;
  XferPalUdp *u;
  XferPalCancel *c;
  XferPalThread *t;
  XferAtomicU32 run, pr;
  bool ann, hs;
  char dn[129];
  XferPeerInfo ps[64];
  bool used[64];
};
XFER_API void xferDiscoveryConfigInit(XferDiscoveryConfig *o) {
  if (!o) {
    return;
  }
  memset(o, 0, sizeof(*o));
  o->struct_size = sizeof(*o);
  o->udp_port = 47910u;
  o->peer_ttl_ms = 3500u;
}
static void sendAll(XferDiscovery *d, XferBeaconType k) {
  XferBeacon b = {0};
  uint8_t buf[152];
  size_t len = 0, n = 0, i;
  XferNetAddr ad[16];
  b.msg_type = (uint8_t)k;
  b.proto_major = 1;
  b.proto_minor = 0;
  b.instance_id = d->iid;
  b.os_kind = xferPalOsKind();
  if (k == 1) {
    xferPalMutexLock(d->m);
    b.tcp_port = d->tcp;
    b.flags = XFER_PEER_FLAG_READY_TO_RECV;
#if XFER_HAS_CRYPTO
    b.flags |= XFER_PEER_FLAG_HAS_CRYPTO;
#endif
#if XFER_HAS_LZ4
    b.flags |= XFER_PEER_FLAG_HAS_LZ4;
#endif
    if (d->hs) {
      b.flags |= XFER_PEER_FLAG_IS_HOTSPOT;
    }
    b.name_len = (uint8_t)strlen(d->dn);
    if (b.name_len > 128) {
      b.name_len = 128;
    }
    memcpy(b.device_name, d->dn, b.name_len);
    xferPalMutexUnlock(d->m);
  }
  if (xferBeaconEncode(buf, 152, &len, &b) != XFER_OK) {
    return;
  }
  (void)xferPalUdpSendTo(d->u, buf, len, XFER_DISCOVERY_MCAST_IPV4, d->port, NULL);
  if (xferPalNetEnumerate(ad, 16, &n) == XFER_OK) {
    for (i = 0; i < n; ++i) {
      if (ad[i].broadcast_str[0]) {
        (void)xferPalUdpSendTo(d->u, buf, len, ad[i].broadcast_str, d->port, ad[i].ip_str);
      }
    }
  }
}
static int dLoop(void *arg) {
  XferDiscovery *d = arg;
  uint64_t la = 0, lp = 0;
  uint8_t buf[256];
  sendAll(d, 2);
  while (!xferPalCancelIsTriggered(d->c)) {
    uint64_t now = xferPalMonoNs();
    size_t got = 0;
    char sip[46];
    uint16_t sp = 0;
    XferStatus st;
    bool ann;
    if (xferAtomicExchangeU32(&d->pr, 0, XFER_MO_ACQ_REL)) {
      sendAll(d, 2);
    }
    xferPalMutexLock(d->m);
    ann = d->ann;
    xferPalMutexUnlock(d->m);
    if (ann && now - la >= UINT64_C(1000000000)) {
      sendAll(d, 1);
      la = now;
    }
    st = xferPalUdpRecvFrom(d->u, buf, 256, &got, sip, 46, &sp, 150, d->c);
    if (st == XFER_ERR_CANCELLED) {
      break;
    }
    if (st == XFER_OK) {
      XferBeacon b;
      (void)sp;
      if (xferBeaconDecode(&b, buf, got) == XFER_OK && b.instance_id != d->iid) {
        now = xferPalMonoNs();
        if (b.msg_type == 2) {
          if (ann && now - lp >= UINT64_C(500000000)) {
            sendAll(d, 1);
            lp = now;
          }
        } else {
          size_t i, fi = 64;
          bool u = false;
          xferPalMutexLock(d->m);
          for (i = 0; i < 64; ++i) {
            if (d->used[i] && d->ps[i].instance_id == b.instance_id) {
              if (b.msg_type == 3) {
                if (strcmp(d->ps[i].ip_str, sip) == 0) {
                  d->used[i] = false;
                }
              } else {
                d->ps[i].tcp_port = b.tcp_port;
                d->ps[i].os_kind = b.os_kind;
                d->ps[i].flags = b.flags;
                d->ps[i].proto_minor = b.proto_minor;
                d->ps[i].last_seen_mono_ns = now;
                (void)xferStrCopy(d->ps[i].ip_str, 46, sip, NULL);
                (void)xferStrCopy(d->ps[i].device_name, 129, b.device_name, NULL);
              }
              u = true;
              break;
            }
            if (!d->used[i] && fi == 64) {
              fi = i;
            }
          }
          if (!u && b.msg_type == 1) {
            if (fi < 64) {
              d->used[fi] = true;
              memset(&d->ps[fi], 0, sizeof(XferPeerInfo));
              d->ps[fi].instance_id = b.instance_id;
              d->ps[fi].tcp_port = b.tcp_port;
              d->ps[fi].os_kind = b.os_kind;
              d->ps[fi].flags = b.flags;
              d->ps[fi].proto_minor = b.proto_minor;
              d->ps[fi].last_seen_mono_ns = now;
              (void)xferStrCopy(d->ps[fi].ip_str, 46, sip, NULL);
              (void)xferStrCopy(d->ps[fi].device_name, 129, b.device_name, NULL);
            } else {
              d->drop++;
            }
          }
          xferPalMutexUnlock(d->m);
        }
      }
    }
  }
  xferPalMutexLock(d->m);
  if (d->ann) {
    xferPalMutexUnlock(d->m);
    sendAll(d, 3);
    xferPalSleepMs(20);
    sendAll(d, 3);
  } else {
    xferPalMutexUnlock(d->m);
  }

  return 0;
}
XFER_API XferStatus xferDiscoveryCreate(XferDiscovery **o, const XferDiscoveryConfig *cfg) {
  XferDiscovery *d;
  uint8_t rb[8];
  if (!o || !cfg || cfg->struct_size != sizeof(*cfg)) {
    return XFER_ERR_INVALID_ARG;
  }
  *o = NULL;
  if (xferPalInit() != XFER_OK) {
    return XFER_ERR_SYS_INTERNAL;
  }
  if (!(d = calloc(1, sizeof(*d)))) {
    xferPalShutdown();
    return XFER_ERR_NOMEM;
  }
  d->port = cfg->udp_port ? cfg->udp_port : 47910u;
  d->ttl = cfg->peer_ttl_ms ? cfg->peer_ttl_ms : 3500u;
  d->ann = cfg->announce_enabled;
  d->hs = cfg->is_hotspot;
  d->tcp = cfg->announce_tcp_port;
  if (cfg->device_name && cfg->device_name[0]) {
    (void)xferStrCopy(d->dn, 129, cfg->device_name, NULL);
  } else if (xferPalNetGetHostname(d->dn, 129) != XFER_OK) {
    (void)xferStrCopy(d->dn, 129, "XFER-Device", NULL);
  }
  if (xferPalRandomBytes(rb, 8) == XFER_OK) {
    d->iid = xferGetLe64(rb);
  }
  if (!d->iid) {
    d->iid = 1;
  }
  if (xferPalMutexCreate(&d->m) != XFER_OK || xferPalCancelCreate(&d->c) != XFER_OK) {
    xferDiscoveryDestroy(d);
    return XFER_ERR_SYS_THREAD;
  }
  *o = d;
  return XFER_OK;
}
XFER_API XferStatus xferDiscoveryStart(XferDiscovery *d) {
  XferStatus st;
  if (!d) {
    return XFER_ERR_INVALID_ARG;
  }
  if (xferAtomicExchangeU32(&d->run, 1, XFER_MO_ACQ_REL)) {
    return XFER_ERR_INVALID_STATE;
  }
  if ((st = xferPalUdpCreate(&d->u, d->port, true)) != XFER_OK) {
    xferAtomicStoreU32(&d->run, 0, XFER_MO_RELEASE);
    return st;
  }
  (void)xferPalUdpJoinMulticast(d->u, XFER_DISCOVERY_MCAST_IPV4, NULL);
  xferPalCancelReset(d->c);
  if ((st = xferPalThreadCreate(&d->t, dLoop, d, "xfer-disc")) != XFER_OK) {
    xferPalUdpDestroy(d->u);
    d->u = NULL;
    xferAtomicStoreU32(&d->run, 0, XFER_MO_RELEASE);
    return st;
  }
  return XFER_OK;
}
XFER_API XferStatus xferDiscoveryStop(XferDiscovery *d) {
  if (!d) {
    return XFER_ERR_INVALID_ARG;
  }
  if (!xferAtomicExchangeU32(&d->run, 0, XFER_MO_ACQ_REL)) {
    return XFER_OK;
  }
  xferPalCancelTrigger(d->c);
  if (d->t) {
    (void)xferPalThreadJoin(d->t, NULL);
    d->t = NULL;
  }
  xferPalUdpDestroy(d->u);
  d->u = NULL;
  return XFER_OK;
}
XFER_API void xferDiscoveryDestroy(XferDiscovery *d) {
  if (!d) {
    return;
  }
  (void)xferDiscoveryStop(d);
  xferPalCancelDestroy(d->c);
  xferPalMutexDestroy(d->m);
  free(d);
  xferPalShutdown();
}
XFER_API XferStatus xferDiscoveryProbeNow(XferDiscovery *d) {
  if (!d) {
    return XFER_ERR_INVALID_ARG;
  }
  xferAtomicStoreU32(&d->pr, 1, XFER_MO_RELEASE);
  return XFER_OK;
}
XFER_API XferStatus xferDiscoverySetAnnounce(XferDiscovery *d, bool en, uint16_t p,
                                             const char *nm) {
  if (!d) {
    return XFER_ERR_INVALID_ARG;
  }
  xferPalMutexLock(d->m);
  d->ann = en;
  d->tcp = p;
  if (nm && nm[0]) {
    (void)xferStrCopy(d->dn, 129, nm, NULL);
  }
  xferPalMutexUnlock(d->m);
  return XFER_OK;
}
XFER_API XferStatus xferDiscoverySnapshot(XferDiscovery *d, XferPeerInfo *op, size_t mp, size_t *oc,
                                          uint64_t *od) {
  uint64_t now = xferPalMonoNs(), ttl;
  size_t i, cnt = 0;
  if (!d || !oc) {
    return XFER_ERR_INVALID_ARG;
  }
  ttl = (uint64_t)d->ttl * UINT64_C(1000000);
  xferPalMutexLock(d->m);
  for (i = 0; i < 64; ++i) {
    if (!d->used[i]) {
      continue;
    }
    if (now > d->ps[i].last_seen_mono_ns && now - d->ps[i].last_seen_mono_ns > ttl) {
      d->used[i] = false;
      continue;
    }
    if (op && cnt < mp) {
      op[cnt] = d->ps[i];
    }
    cnt++;
  }
  if (od) {
    *od = d->drop;
  }
  xferPalMutexUnlock(d->m);
  *oc = cnt;
  return XFER_OK;
}
XFER_API XferStatus xferNetGetLocalAddrs(XferNetAddr *ol, size_t mc, size_t *oc) {
  return xferPalNetEnumerate(ol, mc, oc);
}
XFER_API XferStatus xferNetGetHostname(char *on, size_t cap) {
  return xferPalNetGetHostname(on, cap);
}
