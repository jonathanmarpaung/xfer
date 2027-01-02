#include "discovery_codec.h"

#include "codec.h"
#include "path_safe.h"

#include "xfer/version.h"

#include <string.h>
XferStatus xferBeaconEncode(uint8_t *o, size_t c, size_t *ow, const XferBeacon *b) {
  size_t tot;
  if (!o || !b || b->name_len > 128u || (b->msg_type < 1 || b->msg_type > 3)) {
    return XFER_ERR_INVALID_ARG;
  }
  tot = 24u + b->name_len;
  if (c < tot) {
    return XFER_ERR_BUFFER_TOO_SMALL;
  }
  xferPutLe32(o, XFER_MAGIC_DISCOVERY);
  o[4] = b->msg_type;
  o[5] = b->proto_major;
  o[6] = b->proto_minor;
  o[7] = b->flags;
  xferPutLe64(o + 8, b->instance_id);
  xferPutLe16(o + 16, b->tcp_port);
  xferPutLe16(o + 18, 0u);
  o[20] = b->os_kind;
  o[21] = b->name_len;
  xferPutLe16(o + 22, 0u);
  if (b->name_len) {
    memcpy(o + 24, b->device_name, b->name_len);
  }
  if (ow) {
    *ow = tot;
  }
  return XFER_OK;
}
XferStatus xferBeaconDecode(XferBeacon *b, const uint8_t *i, size_t l) {
  if (!b || !i || l < 24u || l > 152u) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  if (xferGetLe32(i) != XFER_MAGIC_DISCOVERY) {
    return XFER_ERR_PROTO_BAD_MAGIC;
  }
  if (xferGetLe16(i + 18) || xferGetLe16(i + 22)) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  memset(b, 0, sizeof(*b));
  b->msg_type = i[4];
  b->proto_major = i[5];
  b->proto_minor = i[6];
  b->flags = i[7];
  b->instance_id = xferGetLe64(i + 8);
  b->tcp_port = xferGetLe16(i + 16);
  b->os_kind = i[20];
  b->name_len = i[21];
  if (b->proto_major != XFER_PROTO_MAJOR) {
    return XFER_ERR_PROTO_VERSION_MISMATCH;
  }
  if (b->msg_type < 1 || b->msg_type > 3 || b->name_len > 128u || l != 24u + b->name_len ||
      (b->msg_type != 1 && (b->tcp_port || b->name_len))) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  if (b->name_len) {
    const char *nm = (const char *)(i + 24);
    if (!xferPathIsValidUtf8(nm, b->name_len) || !xferPathHasNoControl(nm, b->name_len)) {
      return XFER_ERR_PROTO_MALFORMED;
    }
    memcpy(b->device_name, nm, b->name_len);
  }
  return XFER_OK;
}
