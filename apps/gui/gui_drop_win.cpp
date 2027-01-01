extern "C" {
#include "gui_os.h"
}
#include <windows.h>

extern "C" void guiOsInstallDropHook(void *w, GuiDropCb cb, void *ud) {
  (void)w;
  (void)cb;
  (void)ud;
}
