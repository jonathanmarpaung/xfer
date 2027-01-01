#ifndef XFER_GUI_CONFIG_H
#define XFER_GUI_CONFIG_H
#include <stdbool.h>
#include <stdint.h>
typedef struct {
  char device_name[129], dest_dir[4096], theme[16], crypto_mode[16], conflict[16];
  uint32_t pool_mib, slab_kib;
  uint16_t tcp_port, udp_port;
  uint64_t rate_limit_bps;
  bool enable_lz4, enable_resume;
} GuiConfig;
void guiConfigDefaults(GuiConfig *c);
bool guiConfigLoad(GuiConfig *c, const char *p);
bool guiConfigSave(const GuiConfig *c, const char *p);
#endif
