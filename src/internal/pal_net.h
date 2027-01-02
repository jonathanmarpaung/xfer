#ifndef XFER_INTERNAL_PAL_NET_H
#define XFER_INTERNAL_PAL_NET_H
#include "pal.h"

#include "xfer/discovery.h"
#include "xfer/status.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct XferPalUdp XferPalUdp;
XferStatus xferPalUdpCreate(XferPalUdp **os, uint16_t bp, bool rp);
void xferPalUdpDestroy(XferPalUdp *s);
XferStatus xferPalUdpGetPort(const XferPalUdp *s, uint16_t *p);
XferStatus xferPalUdpJoinMulticast(XferPalUdp *s, const char *mc, const char *ifip);
XferStatus xferPalUdpSendTo(XferPalUdp *s, const uint8_t *d, size_t l, const char *ip, uint16_t p,
                            const char *ifip);
XferStatus xferPalUdpRecvFrom(XferPalUdp *s, uint8_t *ob, size_t cap, size_t *ol, char *oip,
                              size_t ic, uint16_t *op, uint32_t ms, XferPalCancel *cancel);
XferStatus xferPalNetEnumerate(XferNetAddr *ol, size_t mc, size_t *oc);
XferStatus xferPalNetGetHostname(char *on, size_t cap);
#endif
