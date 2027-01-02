#include "xfer/xfer.h"

#include <stddef.h>
XFER_API void xferVersionGet(uint32_t *mj, uint32_t *mn, uint32_t *pt) {
  if (mj) {
    *mj = XFER_VERSION_MAJOR;
  }
  if (mn) {
    *mn = XFER_VERSION_MINOR;
  }
  if (pt) {
    *pt = XFER_VERSION_PATCH;
  }
}
XFER_API const char *xferStateString(XferState s) {
  switch (s) {
    case XFER_STATE_IDLE:
      return "IDLE";
    case XFER_STATE_HANDSHAKE:
      return "HANDSHAKE";
    case XFER_STATE_AUTHENTICATING:
      return "AUTHENTICATING";
    case XFER_STATE_MANIFEST_SYNC:
      return "MANIFEST_SYNC";
    case XFER_STATE_TRANSFERRING:
      return "TRANSFERRING";
    case XFER_STATE_PAUSED:
      return "PAUSED";
    case XFER_STATE_FINALIZING:
      return "FINALIZING";
    case XFER_STATE_COMPLETED:
      return "COMPLETED";
    case XFER_STATE_CANCELLED:
      return "CANCELLED";
    case XFER_STATE_FAILED:
      return "FAILED";
    default:
      return "UNKNOWN";
  }
}
