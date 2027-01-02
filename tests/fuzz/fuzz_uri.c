#include "xfer/xfer.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  XferUriInfo ui;
  char *buf = (char *)malloc(size + 1u);
  if (!buf) {
    return 0;
  }
  if (size) {
    memcpy(buf, data, size);
  }
  buf[size] = '\0';
  (void)xferUriDecode(&ui, buf);
  free(buf);
  return 0;
}
