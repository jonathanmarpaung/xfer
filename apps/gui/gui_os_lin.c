#include "gui_os.h"

#include <gtk/gtk.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
void guiOsPrepareEnv(void) {
}
bool guiOsGetConfigPath(char *o, size_t c) {
  const char *x = getenv("XDG_CONFIG_HOME"), *h = getenv("HOME");
  char d[4096];
  int n;
  n = (x && x[0]) ? snprintf(d, 4096, "%s/xfer", x)
                  : ((h && h[0]) ? snprintf(d, 4096, "%s/.config/xfer", h) : -1);
  if (n <= 0 || n >= 4096) {
    return false;
  }
  (void)mkdir(d, 0700);
  n = snprintf(o, c, "%s/config.ini", d);
  return n > 0 && (size_t)n < c;
}
void guiOsAlertError(const char *t, const char *m) {
  (void)fprintf(stderr, "%s: %s\n", t, m);
}
void guiOsCopyClipboard(void *w, const char *t) {
  GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
  (void)w;
  if (cb && t) {
    gtk_clipboard_set_text(cb, t, -1);
  }
}
