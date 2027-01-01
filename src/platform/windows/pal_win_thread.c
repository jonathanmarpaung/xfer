#include "pal_win_internal.h"

#include <process.h>
struct XferPalThread {
  HANDLE h;
  XferPalThreadFn fn;
  void *arg;
  int rc;
};
struct XferPalMutex {
  SRWLOCK l;
};
struct XferPalCond {
  CONDITION_VARIABLE c;
};
static unsigned __stdcall tramp(void *p) {
  XferPalThread *t = p;
  t->rc = t->fn(t->arg);
  return 0u;
}
XferStatus xferPalThreadCreate(XferPalThread **ot, XferPalThreadFn fn, void *arg, const char *nm) {
  XferPalThread *t;
  uintptr_t h;
  (void)nm;
  if (!ot || !fn) {
    return XFER_ERR_INVALID_ARG;
  }
  *ot = NULL;
  if (!(t = calloc(1, sizeof(*t)))) {
    return XFER_ERR_NOMEM;
  }
  t->fn = fn;
  t->arg = arg;
  if (!(h = _beginthreadex(NULL, 0, tramp, t, 0, NULL))) {
    free(t);
    return XFER_ERR_SYS_THREAD;
  }
  t->h = (HANDLE)h;
  *ot = t;
  return XFER_OK;
}
XferStatus xferPalThreadJoin(XferPalThread *t, int *orc) {
  if (!t) {
    return XFER_ERR_INVALID_ARG;
  }
  (void)WaitForSingleObject(t->h, INFINITE);
  (void)CloseHandle(t->h);
  if (orc) {
    *orc = t->rc;
  }
  free(t);
  return XFER_OK;
}
uint64_t xferPalCurrentThreadId(void) {
  return (uint64_t)GetCurrentThreadId();
}
XferStatus xferPalMutexCreate(XferPalMutex **om) {
  XferPalMutex *m = calloc(1, sizeof(*m));
  if (!m) {
    return XFER_ERR_NOMEM;
  }
  InitializeSRWLock(&m->l);
  *om = m;
  return XFER_OK;
}
void xferPalMutexDestroy(XferPalMutex *m) {
  free(m);
}
void xferPalMutexLock(XferPalMutex *m) {
  if (m) {
    AcquireSRWLockExclusive(&m->l);
  }
}
void xferPalMutexUnlock(XferPalMutex *m) {
  if (m) {
    ReleaseSRWLockExclusive(&m->l);
  }
}
XferStatus xferPalCondCreate(XferPalCond **oc) {
  XferPalCond *c = calloc(1, sizeof(*c));
  if (!c) {
    return XFER_ERR_NOMEM;
  }
  InitializeConditionVariable(&c->c);
  *oc = c;
  return XFER_OK;
}
void xferPalCondDestroy(XferPalCond *c) {
  free(c);
}
XferStatus xferPalCondWaitTimeout(XferPalCond *c, XferPalMutex *m, uint32_t ms) {
  if (!c || !m) {
    return XFER_ERR_INVALID_ARG;
  }
  return SleepConditionVariableSRW(&c->c, &m->l, ms, 0)
           ? XFER_OK
           : (GetLastError() == ERROR_TIMEOUT ? XFER_ERR_TIMEOUT : XFER_ERR_SYS_THREAD);
}
void xferPalCondSignal(XferPalCond *c) {
  if (c) {
    WakeConditionVariable(&c->c);
  }
}
void xferPalCondBroadcast(XferPalCond *c) {
  if (c) {
    WakeAllConditionVariable(&c->c);
  }
}
XferStatus xferPalCancelCreate(XferPalCancel **oc) {
  XferPalCancel *c = calloc(1, sizeof(*c));
  if (!c) {
    return XFER_ERR_NOMEM;
  }
  if ((c->ev = WSACreateEvent()) == WSA_INVALID_EVENT) {
    free(c);
    return XFER_ERR_SYS_INTERNAL;
  }
  *oc = c;
  return XFER_OK;
}
void xferPalCancelDestroy(XferPalCancel *c) {
  if (c) {
    if (c->ev != WSA_INVALID_EVENT) {
      (void)WSACloseEvent(c->ev);
    }
    free(c);
  }
}
void xferPalCancelTrigger(XferPalCancel *c) {
  if (c) {
    xferAtomicStoreU32(&c->triggered, 1u, XFER_MO_RELEASE);
    (void)WSASetEvent(c->ev);
  }
}
void xferPalCancelReset(XferPalCancel *c) {
  if (c) {
    (void)WSAResetEvent(c->ev);
    xferAtomicStoreU32(&c->triggered, 0u, XFER_MO_RELEASE);
  }
}
bool xferPalCancelIsTriggered(const XferPalCancel *c) {
  return c && xferAtomicLoadU32(&c->triggered, XFER_MO_ACQUIRE) != 0u;
}
