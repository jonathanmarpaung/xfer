#include "assert.h"

#include <stdio.h>
#include <stdlib.h>
void xferAssertFail(const char *expr, const char *file, int line) {
  (void)fprintf(stderr, "XFER assertion failed: (%s) at %s:%d\n", expr, file, line);
  (void)fflush(stderr);
  abort();
}
