#include "pal_win_internal.h"

#include "xfer/discovery.h"

#include <bcrypt.h>
struct XferPalSleepToken {
  EXECUTION_STATE prev;
};
static XferAtomicU32 g_ref = {0};
XferStatus xferPalInit(void) {
  if (xferAtomicFetchAddU32(&g_ref, 1u, XFER_MO_ACQ_REL) == 0u) {
    WSADATA w;
    if (WSAStartup(MAKEWORD(2, 2), &w) != 0) {
      (void)xferAtomicFetchSubU32(&g_ref, 1u, XFER_MO_RELEASE);
      return XFER_ERR_SYS_INTERNAL;
    }
  }
  return XFER_OK;
}
void xferPalShutdown(void) {
  if (xferAtomicFetchSubU32(&g_ref, 1u, XFER_MO_ACQ_REL) == 1u) {
    (void)WSACleanup();
  }
}
uint64_t xferPalMonoNs(void) {
  LARGE_INTEGER f, n;
  (void)QueryPerformanceFrequency(&f);
  (void)QueryPerformanceCounter(&n);
  return f.QuadPart > 0 ? (uint64_t)(((double)n.QuadPart * 1e9) / (double)f.QuadPart) : 0u;
}
void xferPalSleepMs(uint32_t ms) {
  Sleep(ms);
}
void xferPalCpuCoreCount(uint32_t *op, uint32_t *ol) {
  SYSTEM_INFO s;
  uint32_t l;
  GetSystemInfo(&s);
  l = s.dwNumberOfProcessors ? (uint32_t)s.dwNumberOfProcessors : 2u;
  if (op) {
    *op = l >= 2 ? l / 2 : 1;
  }
  if (ol) {
    *ol = l;
  }
}
XferStatus xferPalRandomBytes(uint8_t *ob, size_t len) {
  size_t o = 0;
  if (!ob && len) {
    return XFER_ERR_INVALID_ARG;
  }
  while (o < len) {
    ULONG ch = (len - o > 0x10000000u) ? 0x10000000u : (ULONG)(len - o);
    if (BCryptGenRandom(NULL, ob + o, ch, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
      return XFER_ERR_CRYPTO_RNG;
    }
    o += ch;
  }
  return XFER_OK;
}
XferStatus xferPalSleepInhibitAcquire(XferPalSleepToken **ot) {
  XferPalSleepToken *t = calloc(1, sizeof(*t));
  if (!t) {
    return XFER_ERR_NOMEM;
  }
  t->prev = SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED);
  *ot = t;
  return XFER_OK;
}
void xferPalSleepInhibitRelease(XferPalSleepToken *t) {
  if (t) {
    (void)SetThreadExecutionState(ES_CONTINUOUS);
    free(t);
  }
}
uint8_t xferPalOsKind(void) {
  return (uint8_t)XFER_OS_WINDOWS;
}
