#include <stddef.h>
#include <stdint.h>
#include "discovery_codec.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  XferBeacon b; (void)xferBeaconDecode(&b, data, size); return 0;
}
