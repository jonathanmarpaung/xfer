#ifndef XFER_INTERNAL_TRANSPORT_DAL_H
#define XFER_INTERNAL_TRANSPORT_DAL_H
#include "pal.h"

#include "xfer/status.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define XFER_TRANS_CAP_STREAM (1u << 0)
#define XFER_TRANS_CAP_ZEROCOPY (1u << 1)
#define XFER_TRANS_CAP_PACING (1u << 2)
#define XFER_TRANS_CAP_REGISTERED_POOL (1u << 3)
#define XFER_TRANS_CAP_IPV6 (1u << 4)
typedef enum {
  XFER_OPT_NODELAY = 1,
  XFER_OPT_SNDBUF = 2,
  XFER_OPT_RCVBUF = 3,
  XFER_OPT_KEEPALIVE = 4,
  XFER_OPT_MAX_PACING_RATE = 5,
  XFER_OPT_CONGESTION_BBR = 6
} XferTransportOpt;
typedef struct {
  void *base;
  size_t len;
} XferIoVec;
typedef struct {
  const void *base;
  size_t len;
} XferConstIoVec;
typedef struct XferTransport XferTransport;
typedef struct XferListener XferListener;
typedef struct XferConn XferConn;
typedef struct {
  uint32_t cap_flags, max_zerocopy_concurrent;
} XferTransportCaps;
typedef struct {
  void (*destroy)(XferTransport *t);
  void (*getCaps)(const XferTransport *t, XferTransportCaps *o);
  XferStatus (*registerPool)(XferTransport *t, void *base, size_t sz);
  void (*unregisterPool)(XferTransport *t, void *base);
  XferStatus (*listen)(XferTransport *t, XferListener **ol, const char *bh, uint16_t port);
  void (*closeListener)(XferListener *l);
  XferStatus (*listenerGetPort)(const XferListener *l, uint16_t *p);
  XferStatus (*accept)(XferListener *l, XferConn **oc, uint32_t ms, XferPalCancel *c);
  XferStatus (*connect)(XferTransport *t, XferConn **oc, const char *h, uint16_t p, uint32_t ms,
                        XferPalCancel *c);
  XferStatus (*sendBuf)(XferConn *c, const uint8_t *b, size_t l, uint32_t ms, XferPalCancel *ca);
  XferStatus (*recvBuf)(XferConn *c, uint8_t *b, size_t l, uint32_t ms, XferPalCancel *ca);
  XferStatus (*sendVec)(XferConn *c, const XferConstIoVec *v, size_t cnt, uint32_t ms,
                        XferPalCancel *ca);
  XferStatus (*recvVec)(XferConn *c, const XferIoVec *v, size_t cnt, uint32_t ms,
                        XferPalCancel *ca);
  XferStatus (*sendFileZeroCopy)(XferConn *c, XferPalFile *f, uint64_t o, size_t l, uint32_t ms,
                                 XferPalCancel *ca);
  XferStatus (*setOpt)(XferConn *c, XferTransportOpt opt, uint64_t val);
  XferStatus (*getPeerAddr)(const XferConn *c, char *ip, size_t cap, uint16_t *p);
  void (*shutdownConn)(XferConn *c);
  void (*closeConn)(XferConn *c);
} XferTransportOps;
struct XferTransport {
  const char *name;
  const XferTransportOps *ops;
  void *impl_ctx;
};
XferStatus xferTransportTcpCreate(XferTransport **ot);
#endif
