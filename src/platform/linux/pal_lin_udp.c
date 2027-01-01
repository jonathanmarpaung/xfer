#include "pal_lin_internal.h"
#include "pal_net.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
struct XferPalUdp {
  int fd;
};
XferStatus xferPalUdpCreate(XferPalUdp **os, uint16_t bp, bool rp) {
  XferPalUdp *u;
  struct sockaddr_in a;
  int one = 1, fd;
  if (!os) {
    return XFER_ERR_INVALID_ARG;
  }
  *os = NULL;
  if ((fd = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0)) < 0) {
    return xferPalMapErrno(errno);
  }
  (void)setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, 4);
  if (rp) {
    (void)setsockopt(fd, SOL_SOCKET, SO_REUSEPORT, &one, 4);
  }
  (void)setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &one, 4);
  (void)setsockopt(fd, IPPROTO_IP, IP_MULTICAST_TTL, &one, 4);
  (void)setsockopt(fd, IPPROTO_IP, IP_MULTICAST_LOOP, &one, 4);
  memset(&a, 0, sizeof(a));
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(INADDR_ANY);
  a.sin_port = htons(bp);
  if (bind(fd, (struct sockaddr *)&a, sizeof(a)) != 0) {
    int e = errno;
    (void)close(fd);
    return xferPalMapErrno(e);
  }
  if (!(u = malloc(sizeof(*u)))) {
    (void)close(fd);
    return XFER_ERR_NOMEM;
  }
  u->fd = fd;
  *os = u;
  return XFER_OK;
}
void xferPalUdpDestroy(XferPalUdp *s) {
  if (s) {
    (void)close(s->fd);
    free(s);
  }
}
XferStatus xferPalUdpGetPort(const XferPalUdp *s, uint16_t *p) {
  struct sockaddr_in a;
  socklen_t sl = sizeof(a);
  if (!s || !p || getsockname(s->fd, (struct sockaddr *)&a, &sl) != 0) {
    return xferPalMapErrno(errno);
  }
  *p = ntohs(a.sin_port);
  return XFER_OK;
}
XferStatus xferPalUdpJoinMulticast(XferPalUdp *s, const char *mc, const char *ifip) {
  struct ip_mreq m;
  memset(&m, 0, sizeof(m));
  if (!s || !mc || inet_pton(AF_INET, mc, &m.imr_multiaddr) != 1) {
    return XFER_ERR_INVALID_ARG;
  }
  if (ifip && ifip[0]) {
    (void)inet_pton(AF_INET, ifip, &m.imr_interface);
  } else {
    m.imr_interface.s_addr = htonl(INADDR_ANY);
  }

  return setsockopt(s->fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof(m)) == 0
           ? XFER_OK
           : xferPalMapErrno(errno);
}
XferStatus xferPalUdpSendTo(XferPalUdp *s, const uint8_t *d, size_t l, const char *ip, uint16_t p,
                            const char *ifip) {
  struct sockaddr_in dst;
  if (!s || !d || !ip) {
    return XFER_ERR_INVALID_ARG;
  }
  memset(&dst, 0, sizeof(dst));
  dst.sin_family = AF_INET;
  dst.sin_port = htons(p);
  if (inet_pton(AF_INET, ip, &dst.sin_addr) != 1) {
    return XFER_ERR_INVALID_ARG;
  }
  if (ifip && ifip[0]) {
    struct in_addr a;
    if (inet_pton(AF_INET, ifip, &a) == 1) {
      (void)setsockopt(s->fd, IPPROTO_IP, IP_MULTICAST_IF, &a, sizeof(a));
    }
  }
  return sendto(s->fd, d, l, MSG_NOSIGNAL, (struct sockaddr *)&dst, sizeof(dst)) >= 0
           ? XFER_OK
           : xferPalMapErrno(errno);
}
XferStatus xferPalUdpRecvFrom(XferPalUdp *s, uint8_t *ob, size_t cap, size_t *ol, char *oip,
                              size_t ic, uint16_t *op, uint32_t ms, XferPalCancel *c) {
  struct pollfd p[2] = {{s->fd, POLLIN, 0}, {-1, POLLIN, 0}};
  nfds_t nf = 1;
  int rc;
  struct sockaddr_in src;
  socklen_t sl = sizeof(src);
  ssize_t r;
  if (!s || !ob || !ol) {
    return XFER_ERR_INVALID_ARG;
  }
  if (xferPalCancelIsTriggered(c)) {
    return XFER_ERR_CANCELLED;
  }
  if (c && c->evfd >= 0) {
    p[1].fd = c->evfd;
    nf = 2;
  }
  do {
    rc = poll(p, nf, (int)ms);
  } while (rc < 0 && errno == EINTR);
  if (rc < 0) {
    return xferPalMapErrno(errno);
  }
  if (!rc) {
    return XFER_ERR_TIMEOUT;
  }
  if (nf == 2 && (p[1].revents & POLLIN)) {
    return XFER_ERR_CANCELLED;
  }
  if ((r = recvfrom(s->fd, ob, cap, 0, (struct sockaddr *)&src, &sl)) < 0) {
    return xferPalMapErrno(errno);
  }
  *ol = (size_t)r;
  if (oip && ic) {
    (void)inet_ntop(AF_INET, &src.sin_addr, oip, (socklen_t)ic);
  }
  if (op) {
    *op = ntohs(src.sin_port);
  }
  return XFER_OK;
}
