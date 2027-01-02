#ifndef XFER_INTERNAL_ATOMIC_H
#define XFER_INTERNAL_ATOMIC_H
#include <stdbool.h>
#include <stdint.h>
#if defined(_MSC_VER) && defined(__STDC_NO_ATOMICS__)
#include <intrin.h>
typedef struct {
  volatile long v;
} XferAtomicU32;
typedef struct {
  volatile long long v;
} XferAtomicU64;
typedef enum {
  XFER_MO_RELAXED = 0,
  XFER_MO_ACQUIRE = 1,
  XFER_MO_RELEASE = 2,
  XFER_MO_ACQ_REL = 3,
  XFER_MO_SEQ_CST = 4
} XferMemOrder;
static inline uint32_t xferAtomicLoadU32(const XferAtomicU32 *a, XferMemOrder mo) {
  (void)mo;
  return (uint32_t)_InterlockedCompareExchange((volatile long *)&a->v, 0, 0);
}
static inline void xferAtomicStoreU32(XferAtomicU32 *a, uint32_t v, XferMemOrder mo) {
  (void)mo;
  (void)_InterlockedExchange(&a->v, (long)v);
}
static inline uint32_t xferAtomicFetchAddU32(XferAtomicU32 *a, uint32_t v, XferMemOrder mo) {
  (void)mo;
  return (uint32_t)_InterlockedExchangeAdd(&a->v, (long)v);
}
static inline uint32_t xferAtomicFetchSubU32(XferAtomicU32 *a, uint32_t v, XferMemOrder mo) {
  (void)mo;
  return (uint32_t)_InterlockedExchangeAdd(&a->v, -(long)v);
}
static inline uint32_t xferAtomicExchangeU32(XferAtomicU32 *a, uint32_t v, XferMemOrder mo) {
  (void)mo;
  return (uint32_t)_InterlockedExchange(&a->v, (long)v);
}
static inline bool xferAtomicCasStrongU32(XferAtomicU32 *a, uint32_t *e, uint32_t d, XferMemOrder s,
                                          XferMemOrder f) {
  long ex = (long)(*e), pr = _InterlockedCompareExchange(&a->v, (long)d, ex);
  (void)s;
  (void)f;
  if (pr == ex) {
    return true;
  }
  *e = (uint32_t)pr;
  return false;
}
static inline bool xferAtomicCasWeakU32(XferAtomicU32 *a, uint32_t *e, uint32_t d, XferMemOrder s,
                                        XferMemOrder f) {
  return xferAtomicCasStrongU32(a, e, d, s, f);
}
static inline uint64_t xferAtomicLoadU64(const XferAtomicU64 *a, XferMemOrder mo) {
  (void)mo;
  return (uint64_t)_InterlockedCompareExchange64((volatile long long *)&a->v, 0, 0);
}
static inline void xferAtomicStoreU64(XferAtomicU64 *a, uint64_t v, XferMemOrder mo) {
  (void)mo;
  (void)_InterlockedExchange64(&a->v, (long long)v);
}
static inline uint64_t xferAtomicFetchAddU64(XferAtomicU64 *a, uint64_t v, XferMemOrder mo) {
  (void)mo;
  return (uint64_t)_InterlockedExchangeAdd64(&a->v, (long long)v);
}
static inline uint64_t xferAtomicFetchSubU64(XferAtomicU64 *a, uint64_t v, XferMemOrder mo) {
  (void)mo;
  return (uint64_t)_InterlockedExchangeAdd64(&a->v, -(long long)v);
}
static inline bool xferAtomicCasStrongU64(XferAtomicU64 *a, uint64_t *e, uint64_t d, XferMemOrder s,
                                          XferMemOrder f) {
  long long ex = (long long)(*e), pr = _InterlockedCompareExchange64(&a->v, (long long)d, ex);
  (void)s;
  (void)f;
  if (pr == ex) {
    return true;
  }
  *e = (uint64_t)pr;
  return false;
}
static inline bool xferAtomicCasWeakU64(XferAtomicU64 *a, uint64_t *e, uint64_t d, XferMemOrder s,
                                        XferMemOrder f) {
  return xferAtomicCasStrongU64(a, e, d, s, f);
}
static inline void xferAtomicThreadFence(XferMemOrder mo) {
  (void)mo;
  _ReadWriteBarrier();
}
#else
#include <stdatomic.h>
typedef struct {
  _Atomic uint32_t v;
} XferAtomicU32;
typedef struct {
  _Atomic uint64_t v;
} XferAtomicU64;
typedef memory_order XferMemOrder;
#define XFER_MO_RELAXED memory_order_relaxed
#define XFER_MO_ACQUIRE memory_order_acquire
#define XFER_MO_RELEASE memory_order_release
#define XFER_MO_ACQ_REL memory_order_acq_rel
#define XFER_MO_SEQ_CST memory_order_seq_cst
static inline uint32_t xferAtomicLoadU32(const XferAtomicU32 *a, XferMemOrder mo) {
  return atomic_load_explicit(&((XferAtomicU32 *)(uintptr_t)a)->v, mo);
}
static inline void xferAtomicStoreU32(XferAtomicU32 *a, uint32_t v, XferMemOrder mo) {
  atomic_store_explicit(&a->v, v, mo);
}
static inline uint32_t xferAtomicFetchAddU32(XferAtomicU32 *a, uint32_t v, XferMemOrder mo) {
  return atomic_fetch_add_explicit(&a->v, v, mo);
}
static inline uint32_t xferAtomicFetchSubU32(XferAtomicU32 *a, uint32_t v, XferMemOrder mo) {
  return atomic_fetch_sub_explicit(&a->v, v, mo);
}
static inline uint32_t xferAtomicExchangeU32(XferAtomicU32 *a, uint32_t v, XferMemOrder mo) {
  return atomic_exchange_explicit(&a->v, v, mo);
}
static inline bool xferAtomicCasStrongU32(XferAtomicU32 *a, uint32_t *e, uint32_t d, XferMemOrder s,
                                          XferMemOrder f) {
  (void)f;
  return atomic_compare_exchange_strong_explicit(&a->v, e, d, s, f);
}
static inline bool xferAtomicCasWeakU32(XferAtomicU32 *a, uint32_t *e, uint32_t d, XferMemOrder s,
                                        XferMemOrder f) {
  (void)f;
  return atomic_compare_exchange_weak_explicit(&a->v, e, d, s, f);
}
static inline uint64_t xferAtomicLoadU64(const XferAtomicU64 *a, XferMemOrder mo) {
  return atomic_load_explicit(&((XferAtomicU64 *)(uintptr_t)a)->v, mo);
}
static inline void xferAtomicStoreU64(XferAtomicU64 *a, uint64_t v, XferMemOrder mo) {
  atomic_store_explicit(&a->v, v, mo);
}
static inline uint64_t xferAtomicFetchAddU64(XferAtomicU64 *a, uint64_t v, XferMemOrder mo) {
  return atomic_fetch_add_explicit(&a->v, v, mo);
}
static inline uint64_t xferAtomicFetchSubU64(XferAtomicU64 *a, uint64_t v, XferMemOrder mo) {
  return atomic_fetch_sub_explicit(&a->v, v, mo);
}
static inline bool xferAtomicCasStrongU64(XferAtomicU64 *a, uint64_t *e, uint64_t d, XferMemOrder s,
                                          XferMemOrder f) {
  (void)f;
  return atomic_compare_exchange_strong_explicit(&a->v, e, d, s, f);
}
static inline bool xferAtomicCasWeakU64(XferAtomicU64 *a, uint64_t *e, uint64_t d, XferMemOrder s,
                                        XferMemOrder f) {
  (void)f;
  return atomic_compare_exchange_weak_explicit(&a->v, e, d, s, f);
}
#if defined(__SANITIZE_THREAD__)
static inline void xferAtomicThreadFence(XferMemOrder mo) {
  (void)mo;
  static _Atomic uint32_t f_ = 0u;
  atomic_store_explicit(&f_, 0u, memory_order_release);
}
#else
static inline void xferAtomicThreadFence(XferMemOrder mo) {
  atomic_thread_fence(mo);
}
#endif
#endif
#endif
