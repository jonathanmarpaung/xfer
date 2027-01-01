#ifndef XFER_GUI_OS_H
#define XFER_GUI_OS_H
#include <stdbool.h>
#include <stddef.h>
void guiOsPrepareEnv(void);
bool guiOsGetConfigPath(char *o, size_t c);
void guiOsAlertError(const char *t, const char *m);
void guiOsCopyClipboard(void *w, const char *t);
typedef void (*GuiDropCb)(const char *p, void *ud);
void guiOsInstallDropHook(void *w, GuiDropCb cb, void *ud);
#endif
