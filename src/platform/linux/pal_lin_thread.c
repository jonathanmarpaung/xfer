#include "pal_lin_internal.h"

#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <time.h>
#include <unistd.h>
struct XferPalThread {
  pthread_t h;
  XferPalThreadFn fn;
  void *arg;
  int rc;
  char nm[16];
};
struct XferPalMutex {
  pthread_mutex_t m;
};
struct XferPalCond {
  pthread_cond_t c;
};
static void *tramp(void *p) {
  XferPalThread *t = p;
  sigset_t s;
  sigemptyset(&s);
  sigaddset(&s, SIGPIPE);
  (void)pthread_sigmask(SIG_BLOCK, &s, NULL);
  if (t->nm[0]) {
    (void)pthread_setname_np(pthread_self(), t->nm);
  }
  t->rc = t->fn(t->arg);
  return NULL;
}
XferStatus xferPalThreadCreate(XferPalThread **ot, XferPalThreadFn fn, void *arg, const char *nm) {
  XferPalThread *t;
  if (!ot || !fn) {
    return XFER_ERR_INVALID_ARG;
  }
  *ot = NULL;
  if (!(t = calloc(1, sizeof(*t)))) {
    return XFER_ERR_NOMEM;
  }
  t->fn = fn;
  t->arg = arg;
  if (nm) {
    size_t n = strlen(nm);
    if (n > 15) {
      n = 15;
    }
    memcpy(t->nm, nm, n);
  }
  if (pthread_create(&t->h, NULL, tramp, t) != 0) {
    free(t);
    return XFER_ERR_SYS_THREAD;
  }
  *ot = t;
  return XFER_OK;
}
XferStatus xferPalThreadJoin(XferPalThread *t, int *orc) {
  int rc;
  if (!t) {
    return XFER_ERR_INVALID_ARG;
  }
  rc = pthread_join(t->h, NULL);
  if (orc) {
    *orc = t->rc;
  }
  free(t);
  return rc == 0 ? XFER_OK : XFER_ERR_SYS_THREAD;
}
uint64_t xferPalCurrentThreadId(void) {
  return (uint64_t)pthread_self();
}
XferStatus xferPalMutexCreate(XferPalMutex **om) {
  XferPalMutex *m = calloc(1, sizeof(*m));
  if (!m) {
    return XFER_ERR_NOMEM;
  }
  if (pthread_mutex_init(&m->m, NULL) != 0) {
    free(m);
    return XFER_ERR_SYS_THREAD;
  }
  *om = m;
  return XFER_OK;
}
void xferPalMutexDestroy(XferPalMutex *m) {
  if (m) {
    (void)pthread_mutex_destroy(&m->m);
    free(m);
  }
}
void xferPalMutexLock(XferPalMutex *m) {
  if (m) {
    (void)pthread_mutex_lock(&m->m);
  }
}
void xferPalMutexUnlock(XferPalMutex *m) {
  if (m) {
    (void)pthread_mutex_unlock(&m->m);
  }
}
XferStatus xferPalCondCreate(XferPalCond **oc) {
  XferPalCond *c = calloc(1, sizeof(*c));
  pthread_condattr_t a;
  if (!c) {
    return XFER_ERR_NOMEM;
  }
  (void)pthread_condattr_init(&a);
  (void)pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
  if (pthread_cond_init(&c->c, &a) != 0) {
    (void)pthread_condattr_destroy(&a);
    free(c);
    return XFER_ERR_SYS_THREAD;
  }
  (void)pthread_condattr_destroy(&a);
  *oc = c;
  return XFER_OK;
}
void xferPalCondDestroy(XferPalCond *c) {
  if (c) {
    (void)pthread_cond_destroy(&c->c);
    free(c);
  }
}
XferStatus xferPalCondWaitTimeout(XferPalCond *c, XferPalMutex *m, uint32_t ms) {
  struct timespec t;
  uint64_t add;
  int rc;
  if (clock_gettime(CLOCK_MONOTONIC, &t) != 0) {
    return XFER_ERR_SYS_INTERNAL;
  }
  add = (uint64_t)ms * UINT64_C(1000000);
  t.tv_sec += (time_t)(add / UINT64_C(1000000000));
  t.tv_nsec += (long)(add % UINT64_C(1000000000));
  if (t.tv_nsec >= 1000000000L) {
    t.tv_sec++;
    t.tv_nsec -= 1000000000L;
  }
  rc = pthread_cond_timedwait(&c->c, &m->m, &t);
  return rc == 0 ? XFER_OK : (rc == ETIMEDOUT ? XFER_ERR_TIMEOUT : XFER_ERR_SYS_THREAD);
}
void xferPalCondSignal(XferPalCond *c) {
  if (c) {
    (void)pthread_cond_signal(&c->c);
  }
}
void xferPalCondBroadcast(XferPalCond *c) {
  if (c) {
    (void)pthread_cond_broadcast(&c->c);
  }
}
XferStatus xferPalCancelCreate(XferPalCancel **oc) {
  XferPalCancel *c = calloc(1, sizeof(*c));
  if (!c) {
    return XFER_ERR_NOMEM;
  }
  if ((c->evfd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC)) < 0) {
    free(c);
    return xferPalMapErrno(errno);
  }
  *oc = c;
  return XFER_OK;
}
void xferPalCancelDestroy(XferPalCancel *c) {
  if (c) {
    if (c->evfd >= 0) {
      (void)close(c->evfd);
    }
    free(c);
  }
}
void xferPalCancelTrigger(XferPalCancel *c) {
  uint64_t o = 1;
  if (!c) {
    return;
  }
  xferAtomicStoreU32(&c->triggered, 1u, XFER_MO_RELEASE);
  ssize_t r = write(c->evfd, &o, sizeof(o));
  (void)r;
}
void xferPalCancelReset(XferPalCancel *c) {
  uint64_t v = 0;
  if (!c) {
    return;
  }
  while (read(c->evfd, &v, 8) > 0) {
  }
  xferAtomicStoreU32(&c->triggered, 0u, XFER_MO_RELEASE);
}
bool xferPalCancelIsTriggered(const XferPalCancel *c) {
  return c && xferAtomicLoadU32(&c->triggered, XFER_MO_ACQUIRE) != 0u;
}
