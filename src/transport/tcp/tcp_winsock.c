#include "../../platform/windows/pal_win_internal.h"
#include "tcp_common.h"

#include <stdio.h>
struct XferListener {
  SOCKET s;
  WSAEVENT ev;
};
struct XferConn {
  SOCKET s;
  WSAEVENT ev;
};
static XferStatus wSk(XferConn *c, long m, uint32_t ms, XferPalCancel *ca) {
  WSAEVENT ev[2] = {c->ev, NULL};
  DWORD n = 1, wr;
  if (xferPalCancelIsTriggered(ca)) {
    return XFER_ERR_CANCELLED;
  }
  (void)WSAEventSelect(c->s, c->ev, m | FD_CLOSE);
  if (ca) {
    ev[1] = ca->ev;
    n = 2;
  }
  wr = WSAWaitForMultipleEvents(n, ev, FALSE, ms, FALSE);
  (void)WSAResetEvent(c->ev);
  return wr == WSA_WAIT_TIMEOUT
           ? XFER_ERR_TIMEOUT
           : ((n == 2 && wr == WSA_WAIT_EVENT_0 + 1) ? XFER_ERR_CANCELLED : XFER_OK);
}
static void wDst(XferTransport *t) {
  free(t);
}
static void wCap(const XferTransport *t, XferTransportCaps *o) {
  (void)t;
  if (o) {
    *o = (XferTransportCaps){XFER_TRANS_CAP_STREAM | XFER_TRANS_CAP_IPV6, 2u};
  }
}
static XferStatus wLst(XferTransport *t, XferListener **ol, const char *bh, uint16_t port) {
  SOCKET s = INVALID_SOCKET;
  struct sockaddr_storage ss;
  int sl = 0;
  BOOL y = TRUE;
  DWORD z = 0;
  XferListener *l;
  (void)t;
  memset(&ss, 0, sizeof(ss));
  if (!bh || !bh[0] || strcmp(bh, "::") == 0) {
    struct sockaddr_in6 *s6 = (void *)&ss;
    if ((s = WSASocketW(AF_INET6, SOCK_STREAM, IPPROTO_TCP, NULL, 0,
                        WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT)) != INVALID_SOCKET) {
      (void)setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY, (const char *)&z, 4);
      s6->sin6_family = AF_INET6;
      s6->sin6_addr = in6addr_any;
      s6->sin6_port = htons(port);
      sl = sizeof(*s6);
    }
  }
  if (s == INVALID_SOCKET) {
    struct sockaddr_in *s4 = (void *)&ss;
    if ((s = WSASocketW(AF_INET, SOCK_STREAM, IPPROTO_TCP, NULL, 0,
                        WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT)) == INVALID_SOCKET) {
      return xferPalMapWinErr((DWORD)WSAGetLastError());
    }
    s4->sin_family = AF_INET;
    s4->sin_port = htons(port);
    if (bh && bh[0]) {
      (void)inet_pton(AF_INET, bh, &s4->sin_addr);
    } else {
      s4->sin_addr.s_addr = htonl(INADDR_ANY);
    }
    sl = sizeof(*s4);
  }
  (void)setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char *)&y, sizeof(y));
  if (bind(s, (struct sockaddr *)&ss, sl) != 0 || listen(s, 64) != 0) {
    DWORD e = (DWORD)WSAGetLastError();
    (void)closesocket(s);
    return xferPalMapWinErr(e);
  }
  if (!(l = calloc(1, sizeof(*l)))) {
    (void)closesocket(s);
    return XFER_ERR_NOMEM;
  }
  l->s = s;
  l->ev = WSACreateEvent();
  (void)WSAEventSelect(s, l->ev, FD_ACCEPT);
  *ol = l;
  return XFER_OK;
}
static void wClL(XferListener *l) {
  if (l) {
    (void)WSACloseEvent(l->ev);
    (void)closesocket(l->s);
    free(l);
  }
}
static XferStatus wLP(const XferListener *l, uint16_t *p) {
  struct sockaddr_storage ss;
  int sl = sizeof(ss);
  if (getsockname(l->s, (struct sockaddr *)&ss, &sl) != 0) {
    return xferPalMapWinErr((DWORD)WSAGetLastError());
  }
  *p = ss.ss_family == AF_INET ? ntohs(((struct sockaddr_in *)&ss)->sin_port)
                               : ntohs(((struct sockaddr_in6 *)&ss)->sin6_port);
  return XFER_OK;
}
static XferStatus wAcc(XferListener *l, XferConn **oc, uint32_t ms, XferPalCancel *ca) {
  WSAEVENT ev[2] = {l->ev, NULL};
  DWORD n = 1, wr;
  SOCKET cs;
  XferConn *c;
  if (xferPalCancelIsTriggered(ca)) {
    return XFER_ERR_CANCELLED;
  }
  if (ca) {
    ev[1] = ca->ev;
    n = 2;
  }
  wr = WSAWaitForMultipleEvents(n, ev, FALSE, ms, FALSE);
  (void)WSAResetEvent(l->ev);
  if (wr == WSA_WAIT_TIMEOUT) {
    return XFER_ERR_TIMEOUT;
  }
  if (n == 2 && wr == WSA_WAIT_EVENT_0 + 1) {
    return XFER_ERR_CANCELLED;
  }
  if ((cs = accept(l->s, NULL, NULL)) == INVALID_SOCKET) {
    return xferPalMapWinErr((DWORD)WSAGetLastError());
  }
  if (!(c = calloc(1, sizeof(*c)))) {
    (void)closesocket(cs);
    return XFER_ERR_NOMEM;
  }
  c->s = cs;
  c->ev = WSACreateEvent();
  *oc = c;
  return XFER_OK;
}
static XferStatus wCon(XferTransport *t, XferConn **oc, const char *h, uint16_t port, uint32_t ms,
                       XferPalCancel *ca) {
  struct addrinfo hi, *res = NULL, *it;
  char ps[16];
  XferConn *c = NULL;
  XferStatus ls = XFER_ERR_NET_CONNECT;
  (void)t;
  (void)snprintf(ps, 16, "%u", (unsigned)port);
  memset(&hi, 0, sizeof(hi));
  hi.ai_family = AF_UNSPEC;
  hi.ai_socktype = SOCK_STREAM;
  if (getaddrinfo(h, ps, &hi, &res) != 0) {
    return XFER_ERR_NET_CONNECT;
  }
  for (it = res; it; it = it->ai_next) {
    SOCKET s = WSASocketW(it->ai_family, it->ai_socktype, it->ai_protocol, NULL, 0,
                          WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
    if (s == INVALID_SOCKET) {
      continue;
    }
    if (!(c = calloc(1, sizeof(*c)))) {
      (void)closesocket(s);
      freeaddrinfo(res);
      return XFER_ERR_NOMEM;
    }
    c->s = s;
    c->ev = WSACreateEvent();
    (void)WSAEventSelect(s, c->ev, FD_CONNECT);
    if (connect(s, it->ai_addr, (int)it->ai_addrlen) == 0) {
      ls = XFER_OK;
      break;
    }
    if (WSAGetLastError() == WSAEWOULDBLOCK && (ls = wSk(c, FD_CONNECT, ms, ca)) == XFER_OK) {
      break;
    }
    (void)WSACloseEvent(c->ev);
    (void)closesocket(s);
    free(c);
    c = NULL;
  }
  freeaddrinfo(res);
  if (!c) {
    return ls;
  }
  *oc = c;
  return XFER_OK;
}
static XferStatus wSnd(XferConn *c, const uint8_t *b, size_t l, uint32_t ms, XferPalCancel *ca) {
  size_t d = 0;
  while (d < l) {
    int ch = (l - d > 0x1000000u) ? 0x1000000 : (int)(l - d),
        r = send(c->s, (const char *)(b + d), ch, 0);
    if (r == SOCKET_ERROR) {
      DWORD e = (DWORD)WSAGetLastError();
      if (e == WSAEWOULDBLOCK) {
        XferStatus st = wSk(c, FD_WRITE, ms, ca);
        if (st != XFER_OK) {
          return st;
        }
        continue;
      }
      return xferPalMapWinErr(e);
    }
    if (!r) {
      return XFER_ERR_NET_CLOSED;
    }
    d += (size_t)r;
  }
  return XFER_OK;
}
static XferStatus wRcv(XferConn *c, uint8_t *b, size_t l, uint32_t ms, XferPalCancel *ca) {
  size_t d = 0;
  while (d < l) {
    int ch = (l - d > 0x1000000u) ? 0x1000000 : (int)(l - d),
        r = recv(c->s, (char *)(b + d), ch, 0);
    if (r == SOCKET_ERROR) {
      DWORD e = (DWORD)WSAGetLastError();
      if (e == WSAEWOULDBLOCK) {
        XferStatus st = wSk(c, FD_READ, ms, ca);
        if (st != XFER_OK) {
          return st;
        }
        continue;
      }
      return xferPalMapWinErr(e);
    }
    if (!r) {
      return XFER_ERR_NET_CLOSED;
    }
    d += (size_t)r;
  }
  return XFER_OK;
}
static XferStatus wSndV(XferConn *c, const XferConstIoVec *v, size_t cnt, uint32_t ms,
                        XferPalCancel *ca) {
  size_t i;
  if (!c || (!v && cnt) || cnt > 4u) {
    return XFER_ERR_INVALID_ARG;
  }
  {
    WSABUF wb[4];
    DWORD n = 0u, idx = 0u, sent = 0u;
    size_t off = 0u, tot = 0u;
    for (i = 0u; i < cnt; ++i) {
      tot += v[i].len;
      if (v[i].len) {
        wb[n].buf = (CHAR *)(uintptr_t)v[i].base;
        wb[n].len = v[i].len > 0x1000000u ? 0x1000000u : (ULONG)v[i].len;
        n++;
      }
    }
    if (n > 0u && tot <= 0x1000000u) {
      while (idx < n) {
        int rc;
        wb[idx].buf += off;
        wb[idx].len -= (ULONG)off;
        off = 0u;
        sent = 0u;
        rc = WSASend(c->s, &wb[idx], n - idx, &sent, 0, NULL, NULL);
        if (rc == SOCKET_ERROR) {
          DWORD e = (DWORD)WSAGetLastError();
          if (e == WSAEWOULDBLOCK) {
            XferStatus st = wSk(c, FD_WRITE, ms, ca);
            if (st != XFER_OK) {
              return st;
            }
            continue;
          }
          return xferPalMapWinErr(e);
        }
        if (!sent) {
          return XFER_ERR_NET_CLOSED;
        }
        {
          DWORD rem = sent;
          while (idx < n && rem >= wb[idx].len) {
            rem -= wb[idx].len;
            idx++;
          }
          off = (size_t)rem;
        }
      }
      return XFER_OK;
    }
  }
  for (i = 0u; i < cnt; ++i) {
    if (v[i].len) {
      XferStatus st = wSnd(c, (const uint8_t *)v[i].base, v[i].len, ms, ca);
      if (st != XFER_OK) {
        return st;
      }
    }
  }
  return XFER_OK;
}
static XferStatus wRcvV(XferConn *c, const XferIoVec *v, size_t cnt, uint32_t ms,
                        XferPalCancel *ca) {
  size_t i;
  if (!c || (!v && cnt) || cnt > 4u) {
    return XFER_ERR_INVALID_ARG;
  }
  for (i = 0u; i < cnt; ++i) {
    if (v[i].len) {
      XferStatus st = wRcv(c, (uint8_t *)v[i].base, v[i].len, ms, ca);
      if (st != XFER_OK) {
        return st;
      }
    }
  }
  return XFER_OK;
}
static XferStatus wZC(XferConn *c, XferPalFile *f, uint64_t o, size_t l, uint32_t ms,
                      XferPalCancel *ca) {
  (void)c;
  (void)f;
  (void)o;
  (void)l;
  (void)ms;
  (void)ca;
  return XFER_ERR_NOT_SUPPORTED;
}
static XferStatus wOpt(XferConn *c, XferTransportOpt opt, uint64_t val) {
  int v = val > 0x7FFFFFFFu ? 0x7FFFFFFF : (int)val;
  if (opt == XFER_OPT_NODELAY) {
    return setsockopt(c->s, IPPROTO_TCP, TCP_NODELAY, (const char *)&v, 4) == 0
             ? XFER_OK
             : xferPalMapWinErr((DWORD)WSAGetLastError());
  }
  if (opt == XFER_OPT_SNDBUF) {
    return (!val || setsockopt(c->s, SOL_SOCKET, SO_SNDBUF, (const char *)&v, 4) == 0)
             ? XFER_OK
             : xferPalMapWinErr((DWORD)WSAGetLastError());
  }
  if (opt == XFER_OPT_RCVBUF) {
    return (!val || setsockopt(c->s, SOL_SOCKET, SO_RCVBUF, (const char *)&v, 4) == 0)
             ? XFER_OK
             : xferPalMapWinErr((DWORD)WSAGetLastError());
  }
  if (opt == XFER_OPT_KEEPALIVE) {
    return setsockopt(c->s, SOL_SOCKET, SO_KEEPALIVE, (const char *)&v, 4) == 0
             ? XFER_OK
             : xferPalMapWinErr((DWORD)WSAGetLastError());
  }
  return XFER_ERR_NOT_SUPPORTED;
}
static XferStatus wPeer(const XferConn *c, char *ip, size_t cap, uint16_t *p) {
  struct sockaddr_storage ss;
  int sl = sizeof(ss);
  if (getpeername(c->s, (struct sockaddr *)&ss, &sl) != 0) {
    return xferPalMapWinErr((DWORD)WSAGetLastError());
  }
  if (ss.ss_family == AF_INET) {
    struct sockaddr_in *s4 = (void *)&ss;
    if (ip && cap) {
      (void)inet_ntop(AF_INET, &s4->sin_addr, ip, cap);
    }
    if (p) {
      *p = ntohs(s4->sin_port);
    }
  }
  return XFER_OK;
}
static void wSh(XferConn *c) {
  if (c) {
    (void)shutdown(c->s, SD_BOTH);
  }
}
static void wCl(XferConn *c) {
  if (c) {
    (void)WSACloseEvent(c->ev);
    (void)closesocket(c->s);
    free(c);
  }
}
static const XferTransportOps k_ops = {wDst, wCap, NULL,  NULL,  wLst, wClL, wLP,   wAcc, wCon,
                                       wSnd, wRcv, wSndV, wRcvV, wZC,  wOpt, wPeer, wSh,  wCl};
XferStatus xferTransportTcpCreate(XferTransport **ot) {
  XferTransport *t = calloc(1, sizeof(*t));
  if (!t) {
    return XFER_ERR_NOMEM;
  }
  t->name = "tcp-winsock";
  t->ops = &k_ops;
  *ot = t;
  return XFER_OK;
}
