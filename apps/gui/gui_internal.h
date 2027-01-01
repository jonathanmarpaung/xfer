#ifndef XFER_GUI_INTERNAL_H
#define XFER_GUI_INTERNAL_H
#include "gui_config.h"

#include <xfer/xfer.h>

#include <stdbool.h>
#include <webview/webview.h>
typedef struct {
  webview_t w;
  GuiConfig cfg;
  char cfg_path[4096];
  XferDiscovery *disc;
  XferSession *sess;
  volatile int shutting_down;
} GuiApp;
void guiBridgeRegister(GuiApp *a);
void guiBridgeEmit(GuiApp *a, const char *jo);
void guiBridgeOnDrop(const char *p, void *ud);
#endif
