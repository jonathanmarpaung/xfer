#include "gui_assets.h"
#include "gui_bridge.h"
#include "gui_os.h"

#include <nfd.h>
#include <stdlib.h>
#include <string.h>
int main(void) {
  GuiApp *a = calloc(1, sizeof(*a));
  XferDiscoveryConfig dc;
  int dbg = 0;
  if (!a) {
    return 1;
  }
#if !defined(NDEBUG)
  dbg = 1;
#endif
  guiOsPrepareEnv();
  if (!(a->w = webview_create(dbg, NULL))) {
    guiOsAlertError(
      "XFER",
      "Could not initialize WebView. On Windows 10, install Microsoft Edge WebView2 Runtime.");
    free(a);
    return 1;
  }
  (void)NFD_Init();
  if (guiOsGetConfigPath(a->cfg_path, 4096)) {
    (void)guiConfigLoad(&a->cfg, a->cfg_path);
  } else {
    guiConfigDefaults(&a->cfg);
  }
  if (!strcmp(a->cfg.device_name, "XFER-Device")) {
    (void)xferNetGetHostname(a->cfg.device_name, 129);
  }
  xferDiscoveryConfigInit(&dc);
  dc.device_name = a->cfg.device_name;
  dc.udp_port = a->cfg.udp_port;
  if (!xferDiscoveryCreate(&a->disc, &dc)) {
    (void)xferDiscoveryStart(a->disc);
  }
  webview_set_title(a->w, "XFER");
  webview_set_size(a->w, 880, 600, WEBVIEW_HINT_NONE);
  webview_set_size(a->w, 680, 480, WEBVIEW_HINT_MIN);
  guiBridgeRegister(a);
  guiOsInstallDropHook(webview_get_window(a->w), guiBridgeOnDrop, a);
  webview_set_html(a->w, (const char *)g_xfer_gui_html_bytes);
  webview_run(a->w);
  a->shutting_down = 1;
  xferDiscoveryDestroy(a->disc);
  xferSessionDestroy(a->sess);
  NFD_Quit();
  webview_destroy(a->w);
  free(a);
  return 0;
}
