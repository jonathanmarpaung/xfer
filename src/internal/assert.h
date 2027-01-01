#ifndef XFER_INTERNAL_ASSERT_H
#define XFER_INTERNAL_ASSERT_H
#include "compiler.h"
void xferAssertFail(const char *expr, const char *file, int line);
#if !defined(NDEBUG)
#define XFER_ASSERT(cond)                                                                          \
  do {                                                                                             \
    if (XFER_UNLIKELY(!(cond))) {                                                                  \
      xferAssertFail(#cond, __FILE__, __LINE__);                                                   \
    }                                                                                              \
  } while (0)
#else
#define XFER_ASSERT(cond) ((void)0)
#endif
#define XFER_UNREACHABLE()                                                                         \
  do {                                                                                             \
    XFER_ASSERT(0);                                                                                \
    XFER_UNREACHABLE_HINT();                                                                       \
  } while (0)
#endif
