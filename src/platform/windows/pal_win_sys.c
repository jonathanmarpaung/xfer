#include "pal_win_internal.h"

#include "xfer/discovery.h"

#include <bcrypt.h>
struct XferPalSleepToken {
  EXECUTION_STATE prev;
};
static XferAtomicU32 g_ref = {0};
static INIT_ONCE g_qpf_once = INIT_ONCE_STATIC_INIT;
static uint64_t g_qpf = 0u;
static BOOL CALLBACK initQpf(PINIT_ONCE once, PVOID param, PVOID *ctx) {
  LARGE_INTEGER f;
  (void)once;
  (void)param;
  (void)ctx;
  if (QueryPerformanceFrequency(&f) && f.QuadPart > 0) {
    g_qpf = (uint64_t)f.QuadPart;
  }
  return TRUE;
}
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
  LARGE_INTEGER n;
  uint64_t ticks, sec, rem;
  (void)InitOnceExecuteOnce(&g_qpf_once, initQpf, NULL, NULL);
  if (g_qpf == 0u || !QueryPerformanceCounter(&n) || n.QuadPart < 0) {
    return 0u;
  }
  ticks = (uint64_t)n.QuadPart;
  sec = ticks / g_qpf;
  rem = ticks % g_qpf;
  return sec * UINT64_C(1000000000) + (rem * UINT64_C(1000000000)) / g_qpf;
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
    *op = l >= 2u ? l / 2u : 1u;
  }
  if (ol) {
    *ol = l;
  }
}
XferStatus xferPalRandomBytes(uint8_t *ob, size_t len) {
  size_t o = 0u;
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
  XferPalSleepToken *t = calloc(1u, sizeof(*t));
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
