#ifndef XFER_INTERNAL_COMPILER_H
#define XFER_INTERNAL_COMPILER_H
#ifndef XFER_CACHELINE_SIZE
  #define XFER_CACHELINE_SIZE 64
#endif
#if defined(_MSC_VER)
  #define XFER_ALIGNAS(n) __declspec(align(n))
  #define XFER_STATIC_ASSERT(cond, msg) _Static_assert(cond, msg)
  #define XFER_LIKELY(x) (x)
  #define XFER_UNLIKELY(x) (x)
  #define XFER_UNREACHABLE_HINT() __assume(0)
#else
  #define XFER_ALIGNAS(n) _Alignas(n)
  #define XFER_STATIC_ASSERT(cond, msg) _Static_assert(cond, msg)
  #define XFER_LIKELY(x) __builtin_expect(!!(x), 1)
  #define XFER_UNLIKELY(x) __builtin_expect(!!(x), 0)
  #define XFER_UNREACHABLE_HINT() __builtin_unreachable()
#endif
#define XFER_UNUSED(x) ((void)(x))
#define XFER_ARRAY_LEN(arr) (sizeof(arr) / sizeof((arr)[0]))
#endif
