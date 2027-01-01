#include "gui_os.h"

#include <gtk/gtk.h>
typedef struct {
  GuiDropCb cb;
  void *ud;
} DC;
static void onD(GtkWidget *w, GdkDragContext *c, gint x, gint y, GtkSelectionData *d, guint inf,
                guint t, gpointer ud) {
  DC *dc = ud;
  gchar **us = gtk_selection_data_get_uris(d);
  int i;
  (void)w;
  (void)x;
  (void)y;
  (void)inf;
  if (us) {
    for (i = 0; us[i] && i < 4096; ++i) {
      gchar *p = g_filename_from_uri(us[i], NULL, NULL);
      if (p) {
        dc->cb(p, dc->ud);
        g_free(p);
      }
    }
    g_strfreev(us);
  }
  gtk_drag_finish(c, TRUE, FALSE, t);
}
void guiOsInstallDropHook(void *wh, GuiDropCb cb, void *ud) {
  static DC g;
  GtkWidget *w = wh;
  if (!w || !cb) {
    return;
  }
  g = (DC){cb, ud};
  gtk_drag_dest_set(w, GTK_DEST_DEFAULT_ALL, NULL, 0, GDK_ACTION_COPY);
  gtk_drag_dest_add_uri_targets(w);
  g_signal_connect(w, "drag-data-received", G_CALLBACK(onD), &g);
}
