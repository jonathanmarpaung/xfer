#include "pal_net.h"
#include "pal_win_internal.h"
struct XferPalUdp {
  SOCKET s;
  WSAEVENT ev;
};
XferStatus xferPalUdpCreate(XferPalUdp **os, uint16_t bp, bool rp) {
  SOCKET s;
  struct sockaddr_in a;
  BOOL y = TRUE;
  DWORD ttl = 1;
  XferPalUdp *u;
  (void)rp;
  if ((s = WSASocketW(AF_INET, SOCK_DGRAM, IPPROTO_UDP, NULL, 0,
                      WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT)) == INVALID_SOCKET) {
    return xferPalMapWinErr((DWORD)WSAGetLastError());
  }
  (void)setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char *)&y, sizeof(y));
  (void)setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char *)&y, sizeof(y));
  (void)setsockopt(s, IPPROTO_IP, IP_MULTICAST_TTL, (const char *)&ttl, sizeof(ttl));
  (void)setsockopt(s, IPPROTO_IP, IP_MULTICAST_LOOP, (const char *)&y, sizeof(y));
  memset(&a, 0, sizeof(a));
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(INADDR_ANY);
  a.sin_port = htons(bp);
  if (bind(s, (struct sockaddr *)&a, sizeof(a)) != 0) {
    DWORD e = (DWORD)WSAGetLastError();
    (void)closesocket(s);
    return xferPalMapWinErr(e);
  }
  if (!(u = calloc(1, sizeof(*u)))) {
    (void)closesocket(s);
    return XFER_ERR_NOMEM;
  }
  u->s = s;
  u->ev = WSACreateEvent();
  (void)WSAEventSelect(s, u->ev, FD_READ);
  *os = u;
  return XFER_OK;
}
void xferPalUdpDestroy(XferPalUdp *s) {
  if (s) {
    (void)WSACloseEvent(s->ev);
    (void)closesocket(s->s);
    free(s);
  }
}
XferStatus xferPalUdpGetPort(const XferPalUdp *s, uint16_t *p) {
  struct sockaddr_in a;
  int sl = sizeof(a);
  if (getsockname(s->s, (struct sockaddr *)&a, &sl) != 0) {
    return xferPalMapWinErr((DWORD)WSAGetLastError());
  }
  *p = ntohs(a.sin_port);
  return XFER_OK;
}
XferStatus xferPalUdpJoinMulticast(XferPalUdp *s, const char *mc, const char *ifip) {
  struct ip_mreq m;
  memset(&m, 0, sizeof(m));
  if (inet_pton(AF_INET, mc, &m.imr_multiaddr) != 1) {
    return XFER_ERR_INVALID_ARG;
  }
  if (ifip && ifip[0]) {
    (void)inet_pton(AF_INET, ifip, &m.imr_interface);
  } else {
    m.imr_interface.s_addr = htonl(INADDR_ANY);
  }

  return setsockopt(s->s, IPPROTO_IP, IP_ADD_MEMBERSHIP, (const char *)&m, sizeof(m)) == 0
           ? XFER_OK
           : xferPalMapWinErr((DWORD)WSAGetLastError());
}
XferStatus xferPalUdpSendTo(XferPalUdp *s, const uint8_t *d, size_t l, const char *ip, uint16_t p,
                            const char *ifip) {
  struct sockaddr_in dst;
  memset(&dst, 0, sizeof(dst));
  dst.sin_family = AF_INET;
  dst.sin_port = htons(p);
  if (inet_pton(AF_INET, ip, &dst.sin_addr) != 1) {
    return XFER_ERR_INVALID_ARG;
  }
  if (ifip && ifip[0]) {
    struct in_addr a;
    if (inet_pton(AF_INET, ifip, &a) == 1) {
      (void)setsockopt(s->s, IPPROTO_IP, IP_MULTICAST_IF, (const char *)&a, sizeof(a));
    }
  }
  return sendto(s->s, (const char *)d, (int)l, 0, (struct sockaddr *)&dst, sizeof(dst)) !=
             SOCKET_ERROR
           ? XFER_OK
           : xferPalMapWinErr((DWORD)WSAGetLastError());
}
XferStatus xferPalUdpRecvFrom(XferPalUdp *s, uint8_t *ob, size_t cap, size_t *ol, char *oip,
                              size_t ic, uint16_t *op, uint32_t ms, XferPalCancel *c) {
  WSAEVENT ev[2] = {s->ev, NULL};
  DWORD n = 1, wr;
  struct sockaddr_in src;
  int sl = sizeof(src), r;
  if (xferPalCancelIsTriggered(c)) {
    return XFER_ERR_CANCELLED;
  }
  if (c) {
    ev[1] = c->ev;
    n = 2;
  }
  if ((wr = WSAWaitForMultipleEvents(n, ev, FALSE, ms, FALSE)) == WSA_WAIT_TIMEOUT) {
    return XFER_ERR_TIMEOUT;
  }
  if (n == 2 && wr == WSA_WAIT_EVENT_0 + 1) {
    return XFER_ERR_CANCELLED;
  }
  (void)WSAResetEvent(s->ev);
  if ((r = recvfrom(s->s, (char *)ob, (int)cap, 0, (struct sockaddr *)&src, &sl)) == SOCKET_ERROR) {
    return xferPalMapWinErr((DWORD)WSAGetLastError());
  }
  *ol = (size_t)r;
  if (oip && ic) {
    (void)inet_ntop(AF_INET, &src.sin_addr, oip, ic);
  }
  if (op) {
    *op = ntohs(src.sin_port);
  }
  return XFER_OK;
}
