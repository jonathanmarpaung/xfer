#ifndef XFER_INTERNAL_DISCOVERY_CODEC_H
#define XFER_INTERNAL_DISCOVERY_CODEC_H
#include "xfer/status.h"

#include <stddef.h>
#include <stdint.h>
#define XFER_BEACON_HDR_SIZE 24u
#define XFER_BEACON_MAX_NAME 128u
#define XFER_BEACON_MAX_SIZE 152u
typedef enum {
  XFER_BEACON_ANNOUNCE = 1,
  XFER_BEACON_PROBE = 2,
  XFER_BEACON_GOODBYE = 3
} XferBeaconType;
typedef struct {
  uint8_t msg_type, proto_major, proto_minor, flags;
  uint64_t instance_id;
  uint16_t tcp_port;
  uint8_t os_kind, name_len;
  char device_name[129];
} XferBeacon;
XferStatus xferBeaconEncode(uint8_t *o, size_t c, size_t *ow, const XferBeacon *b);
XferStatus xferBeaconDecode(XferBeacon *b, const uint8_t *i, size_t l);
#endif
