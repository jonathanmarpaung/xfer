#include "pal_lin_internal.h"

#include <stdlib.h>
#if !defined(__ANDROID__)
#include <sys/random.h>
#endif
#include "xfer/discovery.h"

#include <time.h>
#include <unistd.h>
struct XferPalSleepToken {
  bool active;
};
static XferAtomicU32 g_ref = {0};
XferStatus xferPalInit(void) {
  (void)xferAtomicFetchAddU32(&g_ref, 1u, XFER_MO_RELAXED);
  return XFER_OK;
}
void xferPalShutdown(void) {
  if (xferAtomicLoadU32(&g_ref, XFER_MO_RELAXED)) {
    (void)xferAtomicFetchSubU32(&g_ref, 1u, XFER_MO_RELAXED);
  }
}
uint64_t xferPalMonoNs(void) {
  struct timespec t;
  return clock_gettime(CLOCK_MONOTONIC, &t) == 0
           ? (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec
           : 0u;
}
void xferPalSleepMs(uint32_t ms) {
  struct timespec r = {(time_t)(ms / 1000u), (long)((ms % 1000u) * 1000000u)}, rm;
  while (nanosleep(&r, &rm) == -1 && errno == EINTR) {
    r = rm;
  }
}
void xferPalCpuCoreCount(uint32_t *op, uint32_t *ol) {
  long n = sysconf(_SC_NPROCESSORS_ONLN);
  uint32_t l = n > 0 ? (uint32_t)n : 2u;
  if (op) {
    *op = l >= 2u ? l / 2u : 1u;
  }
  if (ol) {
    *ol = l;
  }
}
XferStatus xferPalRandomBytes(uint8_t *ob, size_t len) {
  if (!ob && len) {
    return XFER_ERR_INVALID_ARG;
  }
#if defined(__ANDROID__)
  if (len) {
    arc4random_buf(ob, len);
  }
  return XFER_OK;
#else
  {
    size_t off = 0;
    while (off < len) {
      ssize_t r = getrandom(ob + off, len - off, 0u);
      if (r < 0) {
        if (errno == EINTR) {
          continue;
        }
        return XFER_ERR_CRYPTO_RNG;
      }
      off += (size_t)r;
    }
    return XFER_OK;
  }
#endif
}
XferStatus xferPalSleepInhibitAcquire(XferPalSleepToken **ot) {
  if (!ot) {
    return XFER_ERR_INVALID_ARG;
  }
  *ot = calloc(1, sizeof(**ot));
  return *ot ? XFER_OK : XFER_ERR_NOMEM;
}
void xferPalSleepInhibitRelease(XferPalSleepToken *t) {
  free(t);
}
uint8_t xferPalOsKind(void) {
#if defined(__ANDROID__)
  return (uint8_t)XFER_OS_ANDROID;
#else
  return (uint8_t)XFER_OS_LINUX;
#endif
}
