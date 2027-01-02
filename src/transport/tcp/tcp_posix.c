#include "../../platform/linux/pal_lin_internal.h"
#include "tcp_common.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sendfile.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <unistd.h>
struct XferListener {
  int fd;
};
struct XferConn {
  int fd;
};
static XferStatus wFd(int fd, short ev, uint32_t ms, XferPalCancel *c) {
  struct pollfd p[2] = {{fd, ev, 0}, {-1, POLLIN, 0}};
  nfds_t nf = 1;
  int rc;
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
  return (nf == 2 && (p[1].revents & POLLIN)) ? XFER_ERR_CANCELLED : XFER_OK;
}
static void kAlive(int fd) {
  int one = 1, id = 10, iv = 3, cn = 3;
  (void)setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &one, 4);
  (void)setsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE, &id, 4);
  (void)setsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &iv, 4);
  (void)setsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT, &cn, 4);
}
static void tDst(XferTransport *t) {
  free(t);
}
static void tCap(const XferTransport *t, XferTransportCaps *o) {
  (void)t;
  if (o) {
    *o = (XferTransportCaps){XFER_TRANS_CAP_STREAM | XFER_TRANS_CAP_ZEROCOPY |
                               XFER_TRANS_CAP_PACING | XFER_TRANS_CAP_IPV6,
                             0u};
  }
}
static XferStatus tLst(XferTransport *t, XferListener **ol, const char *bh, uint16_t port) {
  int fd = -1, one = 1, z = 0;
  struct sockaddr_storage ss;
  socklen_t sl = 0;
  XferListener *l;
  (void)t;
  if (!ol) {
    return XFER_ERR_INVALID_ARG;
  }
  *ol = NULL;
  memset(&ss, 0, sizeof(ss));
  if (!bh || !bh[0] || strcmp(bh, "::") == 0) {
    if ((fd = socket(AF_INET6, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0)) >= 0) {
      struct sockaddr_in6 *s6 = (void *)&ss;
      (void)setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &z, 4);
      s6->sin6_family = AF_INET6;
      s6->sin6_addr = in6addr_any;
      s6->sin6_port = htons(port);
      sl = sizeof(*s6);
    } else {
      struct sockaddr_in *s4 = (void *)&ss;
      fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
      s4->sin_family = AF_INET;
      s4->sin_addr.s_addr = htonl(INADDR_ANY);
      s4->sin_port = htons(port);
      sl = sizeof(*s4);
    }
  } else if (strchr(bh, ':')) {
    struct sockaddr_in6 *s6 = (void *)&ss;
    fd = socket(AF_INET6, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    s6->sin6_family = AF_INET6;
    s6->sin6_port = htons(port);
    if (inet_pton(AF_INET6, bh, &s6->sin6_addr) != 1) {
      if (fd >= 0) {
        (void)close(fd);
      }
      return XFER_ERR_INVALID_ARG;
    }
    sl = sizeof(*s6);
  } else {
    struct sockaddr_in *s4 = (void *)&ss;
    fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    s4->sin_family = AF_INET;
    s4->sin_port = htons(port);
    if (inet_pton(AF_INET, bh, &s4->sin_addr) != 1) {
      if (fd >= 0) {
        (void)close(fd);
      }
      return XFER_ERR_INVALID_ARG;
    }
    sl = sizeof(*s4);
  }
  if (fd < 0) {
    return xferPalMapErrno(errno);
  }
  (void)setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, 4);
  if (bind(fd, (struct sockaddr *)&ss, sl) != 0 || listen(fd, 64) != 0) {
    int e = errno;
    (void)close(fd);
    return xferPalMapErrno(e);
  }
  if (!(l = malloc(sizeof(*l)))) {
    (void)close(fd);
    return XFER_ERR_NOMEM;
  }
  l->fd = fd;
  *ol = l;
  return XFER_OK;
}
static void tClL(XferListener *l) {
  if (l) {
    (void)close(l->fd);
    free(l);
  }
}
static XferStatus tLP(const XferListener *l, uint16_t *p) {
  struct sockaddr_storage ss;
  socklen_t sl = sizeof(ss);
  if (!l || !p || getsockname(l->fd, (struct sockaddr *)&ss, &sl) != 0) {
    return xferPalMapErrno(errno);
  }
  *p = ss.ss_family == AF_INET ? ntohs(((struct sockaddr_in *)&ss)->sin_port)
                               : ntohs(((struct sockaddr_in6 *)&ss)->sin6_port);
  return XFER_OK;
}
static XferStatus tAcc(XferListener *l, XferConn **oc, uint32_t ms, XferPalCancel *ca) {
  XferStatus st;
  int fd;
  XferConn *c;
  if (!l || !oc) {
    return XFER_ERR_INVALID_ARG;
  }
  *oc = NULL;
  for (;;) {
    if ((st = wFd(l->fd, POLLIN, ms, ca)) != XFER_OK) {
      return st;
    }
    if ((fd = accept4(l->fd, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC)) < 0) {
      if (errno == EINTR || errno == EAGAIN || errno == ECONNABORTED) {
        continue;
      }
      return xferPalMapErrno(errno);
    }
    break;
  }
  kAlive(fd);
  if (!(c = malloc(sizeof(*c)))) {
    (void)close(fd);
    return XFER_ERR_NOMEM;
  }
  c->fd = fd;
  *oc = c;
  return XFER_OK;
}
static XferStatus tCon(XferTransport *t, XferConn **oc, const char *h, uint16_t port, uint32_t ms,
                       XferPalCancel *ca) {
  struct addrinfo hi, *res = NULL, *it;
  char ps[16];
  int fd = -1;
  XferStatus ls = XFER_ERR_NET_CONNECT;
  XferConn *c;
  (void)t;
  if (!oc || !h || !port) {
    return XFER_ERR_INVALID_ARG;
  }
  *oc = NULL;
  (void)snprintf(ps, 16, "%u", (unsigned)port);
  memset(&hi, 0, sizeof(hi));
  hi.ai_socktype = SOCK_STREAM;
  hi.ai_family = AF_UNSPEC;
  if (getaddrinfo(h, ps, &hi, &res) != 0 || !res) {
    return XFER_ERR_NET_CONNECT;
  }
  for (it = res; it; it = it->ai_next) {
    if ((fd = socket(it->ai_family, it->ai_socktype | SOCK_NONBLOCK | SOCK_CLOEXEC,
                     it->ai_protocol)) < 0) {
      continue;
    }
    if (connect(fd, it->ai_addr, it->ai_addrlen) == 0) {
      ls = XFER_OK;
      break;
    }
    if (errno == EINPROGRESS) {
      if ((ls = wFd(fd, POLLOUT, ms, ca)) == XFER_OK) {
        int se = 0;
        socklen_t el = 4;
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &se, &el) == 0 && !se) {
          break;
        }
        ls = xferPalMapErrno(se);
      }
    } else {
      ls = xferPalMapErrno(errno);
    }
    (void)close(fd);
    fd = -1;
    if (ls == XFER_ERR_CANCELLED) {
      break;
    }
  }
  freeaddrinfo(res);
  if (fd < 0) {
    return ls;
  }
  kAlive(fd);
  if (!(c = malloc(sizeof(*c)))) {
    (void)close(fd);
    return XFER_ERR_NOMEM;
  }
  c->fd = fd;
  *oc = c;
  return XFER_OK;
}
static XferStatus tSnd(XferConn *c, const uint8_t *b, size_t l, uint32_t ms, XferPalCancel *ca) {
  size_t d = 0;
  if (!c || (!b && l)) {
    return XFER_ERR_INVALID_ARG;
  }
  while (d < l) {
    ssize_t r = send(c->fd, b + d, l - d, MSG_NOSIGNAL);
    if (r < 0) {
      if (errno == EINTR) {
        continue;
      }
      if (errno == EAGAIN) {
        XferStatus st = wFd(c->fd, POLLOUT, ms, ca);
        if (st != XFER_OK) {
          return st;
        }
        continue;
      }
      return xferPalMapErrno(errno);
    }
    if (!r) {
      return XFER_ERR_NET_CLOSED;
    }
    d += (size_t)r;
  }
  return XFER_OK;
}
static XferStatus tRcv(XferConn *c, uint8_t *b, size_t l, uint32_t ms, XferPalCancel *ca) {
  size_t d = 0;
  if (!c || (!b && l)) {
    return XFER_ERR_INVALID_ARG;
  }
  while (d < l) {
    ssize_t r = recv(c->fd, b + d, l - d, 0);
    if (r < 0) {
      if (errno == EINTR) {
        continue;
      }
      if (errno == EAGAIN) {
        XferStatus st = wFd(c->fd, POLLIN, ms, ca);
        if (st != XFER_OK) {
          return st;
        }
        continue;
      }
      return xferPalMapErrno(errno);
    }
    if (!r) {
      return XFER_ERR_NET_CLOSED;
    }
    d += (size_t)r;
  }
  return XFER_OK;
}
static XferStatus tSndV(XferConn *c, const XferConstIoVec *v, size_t cnt, uint32_t ms,
                        XferPalCancel *ca) {
  struct iovec iov[4];
  size_t i, n = 0u, idx = 0u, off = 0u;
  if (!c || (!v && cnt) || cnt > 4u) {
    return XFER_ERR_INVALID_ARG;
  }
  for (i = 0u; i < cnt; ++i) {
    if (v[i].len) {
      iov[n].iov_base = (void *)(uintptr_t)v[i].base;
      iov[n].iov_len = v[i].len;
      n++;
    }
  }
  while (idx < n) {
    struct msghdr mh;
    ssize_t r;
    memset(&mh, 0, sizeof(mh));
    iov[idx].iov_base = (uint8_t *)iov[idx].iov_base + off;
    iov[idx].iov_len -= off;
    off = 0u;
    mh.msg_iov = &iov[idx];
    mh.msg_iovlen = n - idx;
    r = sendmsg(c->fd, &mh, MSG_NOSIGNAL);
    if (r < 0) {
      if (errno == EINTR) {
        continue;
      }
      if (errno == EAGAIN) {
        XferStatus st = wFd(c->fd, POLLOUT, ms, ca);
        if (st != XFER_OK) {
          return st;
        }
        continue;
      }
      return xferPalMapErrno(errno);
    }
    if (!r) {
      return XFER_ERR_NET_CLOSED;
    }
    {
      size_t rem = (size_t)r;
      while (idx < n && rem >= iov[idx].iov_len) {
        rem -= iov[idx].iov_len;
        idx++;
      }
      off = rem;
    }
  }
  return XFER_OK;
}
static XferStatus tRcvV(XferConn *c, const XferIoVec *v, size_t cnt, uint32_t ms,
                        XferPalCancel *ca) {
  struct iovec iov[4];
  size_t i, n = 0u, idx = 0u, off = 0u;
  if (!c || (!v && cnt) || cnt > 4u) {
    return XFER_ERR_INVALID_ARG;
  }
  for (i = 0u; i < cnt; ++i) {
    if (v[i].len) {
      iov[n].iov_base = v[i].base;
      iov[n].iov_len = v[i].len;
      n++;
    }
  }
  while (idx < n) {
    ssize_t r;
    iov[idx].iov_base = (uint8_t *)iov[idx].iov_base + off;
    iov[idx].iov_len -= off;
    off = 0u;
    r = readv(c->fd, &iov[idx], (int)(n - idx));
    if (r < 0) {
      if (errno == EINTR) {
        continue;
      }
      if (errno == EAGAIN) {
        XferStatus st = wFd(c->fd, POLLIN, ms, ca);
        if (st != XFER_OK) {
          return st;
        }
        continue;
      }
      return xferPalMapErrno(errno);
    }
    if (!r) {
      return XFER_ERR_NET_CLOSED;
    }
    {
      size_t rem = (size_t)r;
      while (idx < n && rem >= iov[idx].iov_len) {
        rem -= iov[idx].iov_len;
        idx++;
      }
      off = rem;
    }
  }
  return XFER_OK;
}
static XferStatus tZC(XferConn *c, XferPalFile *f, uint64_t o, size_t l, uint32_t ms,
                      XferPalCancel *ca) {
  int ffd;
  off_t off = (off_t)o;
  size_t rem = l;
  if (!c || !f) {
    return XFER_ERR_INVALID_ARG;
  }
  ffd = (int)xferPalFileNativeHandle(f);
  while (rem) {
    ssize_t r = sendfile(c->fd, ffd, &off, rem);
    if (r < 0) {
      if (errno == EINTR) {
        continue;
      }
      if (errno == EAGAIN) {
        XferStatus st = wFd(c->fd, POLLOUT, ms, ca);
        if (st != XFER_OK) {
          return st;
        }
        continue;
      }
      return (errno == EINVAL || errno == ENOSYS) ? XFER_ERR_NOT_SUPPORTED : xferPalMapErrno(errno);
    }
    if (!r) {
      return XFER_ERR_IO_READ;
    }
    rem -= (size_t)r;
  }
  return XFER_OK;
}
static XferStatus tOpt(XferConn *c, XferTransportOpt opt, uint64_t val) {
  int v = val > 0x7FFFFFFFu ? 0x7FFFFFFF : (int)val;
  if (!c) {
    return XFER_ERR_INVALID_ARG;
  }
  if (opt == XFER_OPT_NODELAY) {
    return setsockopt(c->fd, IPPROTO_TCP, TCP_NODELAY, &v, 4) == 0 ? XFER_OK
                                                                   : xferPalMapErrno(errno);
  }
  if (opt == XFER_OPT_SNDBUF) {
    return (!val || setsockopt(c->fd, SOL_SOCKET, SO_SNDBUF, &v, 4) == 0) ? XFER_OK
                                                                          : xferPalMapErrno(errno);
  }
  if (opt == XFER_OPT_RCVBUF) {
    return (!val || setsockopt(c->fd, SOL_SOCKET, SO_RCVBUF, &v, 4) == 0) ? XFER_OK
                                                                          : xferPalMapErrno(errno);
  }
  if (opt == XFER_OPT_KEEPALIVE) {
    return setsockopt(c->fd, SOL_SOCKET, SO_KEEPALIVE, &v, 4) == 0 ? XFER_OK
                                                                   : xferPalMapErrno(errno);
  }
#ifdef SO_MAX_PACING_RATE
  if (opt == XFER_OPT_MAX_PACING_RATE) {
    uint32_t rt = val > UINT32_MAX ? UINT32_MAX : (uint32_t)val;
    return setsockopt(c->fd, SOL_SOCKET, SO_MAX_PACING_RATE, &rt, 4) == 0 ? XFER_OK
                                                                          : XFER_ERR_NOT_SUPPORTED;
  }
#else
  if (opt == XFER_OPT_MAX_PACING_RATE) {
    return XFER_ERR_NOT_SUPPORTED;
  }
#endif
#if defined(__linux__) && defined(TCP_CONGESTION)
  if (opt == XFER_OPT_CONGESTION_BBR && val) {
    return setsockopt(c->fd, IPPROTO_TCP, TCP_CONGESTION, "bbr", 3) == 0 ? XFER_OK
                                                                         : XFER_ERR_NOT_SUPPORTED;
  }
#endif
  return XFER_ERR_NOT_SUPPORTED;
}
static XferStatus tPeer(const XferConn *c, char *ip, size_t cap, uint16_t *p) {
  struct sockaddr_storage ss;
  socklen_t sl = sizeof(ss);
  if (!c || getpeername(c->fd, (struct sockaddr *)&ss, &sl) != 0) {
    return xferPalMapErrno(errno);
  }
  if (ss.ss_family == AF_INET) {
    struct sockaddr_in *s4 = (void *)&ss;
    if (ip && cap) {
      (void)inet_ntop(AF_INET, &s4->sin_addr, ip, (socklen_t)cap);
    }
    if (p) {
      *p = ntohs(s4->sin_port);
    }
  } else if (ss.ss_family == AF_INET6) {
    struct sockaddr_in6 *s6 = (void *)&ss;
    if (ip && cap) {
      (void)inet_ntop(AF_INET6, &s6->sin6_addr, ip, (socklen_t)cap);
    }
    if (p) {
      *p = ntohs(s6->sin6_port);
    }
  }

  return XFER_OK;
}
static void tSh(XferConn *c) {
  if (c) {
    (void)shutdown(c->fd, SHUT_RDWR);
  }
}
static void tCl(XferConn *c) {
  if (c) {
    (void)close(c->fd);
    free(c);
  }
}
static const XferTransportOps k_ops = {tDst, tCap, NULL,  NULL,  tLst, tClL, tLP,   tAcc, tCon,
                                       tSnd, tRcv, tSndV, tRcvV, tZC,  tOpt, tPeer, tSh,  tCl};
XferStatus xferTransportTcpCreate(XferTransport **ot) {
  XferTransport *t = calloc(1, sizeof(*t));
  if (!t) {
    return XFER_ERR_NOMEM;
  }
  t->name = "tcp-posix";
  t->ops = &k_ops;
  *ot = t;
  return XFER_OK;
}
