#ifndef XFER_DISCOVERY_H
#define XFER_DISCOVERY_H
#include "xfer/export.h"
#include "xfer/status.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
XFER_C_BEGIN
#define XFER_DISCOVERY_MAX_PEERS 64u
#define XFER_PEER_FLAG_READY_TO_RECV (1u << 0)
#define XFER_PEER_FLAG_HAS_CRYPTO (1u << 1)
#define XFER_PEER_FLAG_HAS_LZ4 (1u << 2)
#define XFER_PEER_FLAG_IS_HOTSPOT (1u << 3)
typedef struct XferDiscovery XferDiscovery;
typedef enum {
  XFER_OS_UNKNOWN = 0,
  XFER_OS_LINUX = 1,
  XFER_OS_WINDOWS = 2,
  XFER_OS_MACOS = 3,
  XFER_OS_OTHER = 4,
  XFER_OS_ANDROID = 5
} XferOsKind;
typedef enum {
  XFER_NIC_OTHER = 0,
  XFER_NIC_VIRTUAL = 1,
  XFER_NIC_ETHERNET = 2,
  XFER_NIC_WIFI = 3,
  XFER_NIC_HOTSPOT = 4
} XferNicKind;
typedef struct {
  char iface_name[64];
  char ip_str[46];
  char broadcast_str[16];
  uint8_t family;
  XferNicKind kind;
  uint32_t priority_score;
  bool is_up;
} XferNetAddr;
typedef struct {
  uint64_t instance_id;
  char ip_str[46];
  uint16_t tcp_port;
  uint8_t os_kind;
  uint8_t flags;
  uint8_t proto_minor;
  char device_name[129];
  uint64_t last_seen_mono_ns;
} XferPeerInfo;
typedef struct {
  size_t struct_size;
  uint16_t udp_port;
  uint16_t announce_tcp_port;
  const char *device_name;
  const char *bind_iface;
  bool announce_enabled;
  bool is_hotspot;
  uint32_t peer_ttl_ms;
} XferDiscoveryConfig;
XFER_API void xferDiscoveryConfigInit(XferDiscoveryConfig *out_cfg);
XFER_API XferStatus xferDiscoveryCreate(XferDiscovery **out_disc, const XferDiscoveryConfig *cfg);
XFER_API XferStatus xferDiscoveryStart(XferDiscovery *disc);
XFER_API XferStatus xferDiscoveryStop(XferDiscovery *disc);
XFER_API void xferDiscoveryDestroy(XferDiscovery *disc);
XFER_API XferStatus xferDiscoveryProbeNow(XferDiscovery *disc);
XFER_API XferStatus xferDiscoverySetAnnounce(XferDiscovery *disc, bool enabled, uint16_t tcp_port,
                                             const char *device_name);
XFER_API XferStatus xferDiscoverySnapshot(XferDiscovery *disc, XferPeerInfo *out_peers,
                                          size_t max_peers, size_t *out_count,
                                          uint64_t *out_dropped);
XFER_API XferStatus xferNetGetLocalAddrs(XferNetAddr *out_list, size_t max_count,
                                         size_t *out_count);
XFER_API XferStatus xferNetGetHostname(char *out_name, size_t cap);
XFER_C_END
#endif
