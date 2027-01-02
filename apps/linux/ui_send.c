#include "xfer_linux.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static void clear_listbox(GtkListBox *lb) {
  GtkWidget *child;
  while ((child = gtk_widget_get_first_child(GTK_WIDGET(lb))) != NULL) {
    gtk_list_box_remove(lb, child);
  }
}
static void on_remove_queue_item(GtkButton *btn, gpointer ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  guint idx = GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(btn), "qidx"));
  if (st->send_queue && idx < st->send_queue->len) {
    g_ptr_array_remove_index(st->send_queue, idx);
    ui_send_refresh_queue(st);
  }
}

void ui_send_refresh_queue(XferLinuxApp *st) {
  GtkListBox *lb = GTK_LIST_BOX(st->send_queue_list);
  uint64_t total = 0u;
  guint i;
  char desc[128], sz[32];
  clear_listbox(lb);
  if (!st->send_queue || st->send_queue->len == 0u) {
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), "No files queued");
    adw_action_row_set_subtitle(ADW_ACTION_ROW(row),
                                "Drag and drop files or folders here, or use the buttons above.");
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
    gtk_list_box_append(lb, row);
    adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(st->send_queue_group), NULL);
    gtk_widget_set_sensitive(st->send_clear_btn, FALSE);
    gtk_widget_set_sensitive(st->send_now_btn, FALSE);
    return;
  }
  for (i = 0u; i < st->send_queue->len; ++i) {
    const char *path = (const char *)g_ptr_array_index(st->send_queue, i);
    char *base = g_path_get_basename(path), sub[64];
    struct stat sb;
    bool have_stat = (stat(path, &sb) == 0), is_dir = (have_stat && S_ISDIR(sb.st_mode));
    GtkWidget *row = adw_action_row_new();
    GtkWidget *icon =
      gtk_image_new_from_icon_name(is_dir ? "folder-symbolic" : "text-x-generic-symbolic");
    GtkWidget *rm = gtk_button_new_from_icon_name("window-close-symbolic");
    if (is_dir) {
      (void)snprintf(sub, sizeof(sub), "Folder");
    } else if (have_stat && sb.st_size >= 0) {
      total += (uint64_t)sb.st_size;
      fmt_bytes(sub, sizeof(sub), (uint64_t)sb.st_size);
    } else {
      (void)snprintf(sub, sizeof(sub), "File");
    }
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), base);
    adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub);
    adw_action_row_add_prefix(ADW_ACTION_ROW(row), icon);
    gtk_widget_set_valign(rm, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(rm, "flat");
    gtk_widget_add_css_class(rm, "circular");
    g_object_set_data(G_OBJECT(rm), "qidx", GUINT_TO_POINTER(i));
    g_signal_connect(rm, "clicked", G_CALLBACK(on_remove_queue_item), st);
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), rm);
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
    gtk_list_box_append(lb, row);
    g_free(base);
  }
  fmt_bytes(sz, sizeof(sz), total);
  (void)snprintf(desc, sizeof(desc), "%u item(s) queued (%s + folders)", st->send_queue->len, sz);
  adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(st->send_queue_group), desc);
  gtk_widget_set_sensitive(st->send_clear_btn, TRUE);
  gtk_widget_set_sensitive(st->send_now_btn, TRUE);
}

void ui_send_add_path(XferLinuxApp *st, const char *path) {
  guint i;
  if (!st || !path || path[0] == '\0' || !st->send_queue) {
    return;
  }
  for (i = 0u; i < st->send_queue->len; ++i) {
    if (strcmp((const char *)g_ptr_array_index(st->send_queue, i), path) == 0) {
      return;
    }
  }
  if (st->send_queue->len >= 64u) {
    ui_toast(st, "Maximum 64 top-level items per transfer.");
    return;
  }
  g_ptr_array_add(st->send_queue, g_strdup(path));
}

static void on_files_chosen(GObject *src, GAsyncResult *res, gpointer ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  GListModel *model = gtk_file_dialog_open_multiple_finish(GTK_FILE_DIALOG(src), res, NULL);
  guint i, n;
  if (!model) {
    return;
  }
  n = g_list_model_get_n_items(model);
  for (i = 0u; i < n; ++i) {
    GFile *f = G_FILE(g_list_model_get_item(model, i));
    char *p = g_file_get_path(f);
    if (p) {
      ui_send_add_path(st, p);
      g_free(p);
    }
    g_object_unref(f);
  }
  g_object_unref(model);
  ui_send_refresh_queue(st);
}
static void on_folders_chosen(GObject *src, GAsyncResult *res, gpointer ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  GListModel *model =
    gtk_file_dialog_select_multiple_folders_finish(GTK_FILE_DIALOG(src), res, NULL);
  guint i, n;
  if (!model) {
    return;
  }
  n = g_list_model_get_n_items(model);
  for (i = 0u; i < n; ++i) {
    GFile *f = G_FILE(g_list_model_get_item(model, i));
    char *p = g_file_get_path(f);
    if (p) {
      ui_send_add_path(st, p);
      g_free(p);
    }
    g_object_unref(f);
  }
  g_object_unref(model);
  ui_send_refresh_queue(st);
}
static void on_add_files_clicked(GtkButton *b, gpointer ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  GtkFileDialog *dlg = gtk_file_dialog_new();
  (void)b;
  gtk_file_dialog_set_title(dlg, "Select Files to Send");
  gtk_file_dialog_open_multiple(dlg, GTK_WINDOW(st->window), NULL, on_files_chosen, st);
  g_object_unref(dlg);
}
static void on_add_folders_clicked(GtkButton *b, gpointer ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  GtkFileDialog *dlg = gtk_file_dialog_new();
  (void)b;
  gtk_file_dialog_set_title(dlg, "Select Folders to Send");
  gtk_file_dialog_select_multiple_folders(dlg, GTK_WINDOW(st->window), NULL, on_folders_chosen, st);
  g_object_unref(dlg);
}
static void on_clear_clicked(GtkButton *b, gpointer ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  (void)b;
  if (st->send_queue) {
    g_ptr_array_set_size(st->send_queue, 0u);
  }
  ui_send_refresh_queue(st);
}
static gboolean on_drop_files(GtkDropTarget *dt, const GValue *val, double x, double y,
                              gpointer ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  GdkFileList *fl;
  GSList *list, *it;
  (void)dt;
  (void)x;
  (void)y;
  if (!G_VALUE_HOLDS(val, GDK_TYPE_FILE_LIST)) {
    return FALSE;
  }
  fl = (GdkFileList *)g_value_get_boxed(val);
  list = gdk_file_list_get_files(fl);
  for (it = list; it != NULL; it = it->next) {
    char *p = g_file_get_path(G_FILE(it->data));
    if (p) {
      ui_send_add_path(st, p);
      g_free(p);
    }
  }
  g_slist_free(list);
  ui_send_refresh_queue(st);
  return TRUE;
}
static void on_peer_activated(AdwActionRow *row, gpointer ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  const char *addr = (const char *)g_object_get_data(G_OBJECT(row), "peer_addr");
  if (addr && st->send_target_entry) {
    gtk_editable_set_text(GTK_EDITABLE(st->send_target_entry), addr);
  }
}

void ui_send_update_peers(XferLinuxApp *st, const XferPeerInfo *peers, size_t count) {
  GtkListBox *lb = GTK_LIST_BOX(st->send_peers_list);
  size_t i;
  clear_listbox(lb);
  if (!peers || count == 0u) {
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), "No nearby XFER devices found");
    adw_action_row_set_subtitle(ADW_ACTION_ROW(row),
                                "Ensure both devices are on the same Wi-Fi, Ethernet, or hotspot.");
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
    gtk_list_box_append(lb, row);
    return;
  }
  for (i = 0u; i < count; ++i) {
    char sub[128], addr[80];
    GtkWidget *row = adw_action_row_new();
    GtkWidget *icon = gtk_image_new_from_icon_name(os_kind_icon(peers[i].os_kind));
    (void)snprintf(addr, sizeof(addr), "%s:%u", peers[i].ip_str, (unsigned)peers[i].tcp_port);
    (void)snprintf(sub, sizeof(sub), "%s — %s", os_kind_name(peers[i].os_kind), addr);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row),
                                  peers[i].device_name[0] ? peers[i].device_name : "XFER Device");
    adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub);
    adw_action_row_add_prefix(ADW_ACTION_ROW(row), icon);
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
    g_object_set_data_full(G_OBJECT(row), "peer_addr", g_strdup(addr), g_free);
    g_signal_connect(row, "activated", G_CALLBACK(on_peer_activated), st);
    gtk_list_box_append(lb, row);
  }
}
static void on_refresh_peers(GtkButton *b, gpointer ud) {
  (void)b;
  ctrl_discovery_probe((XferLinuxApp *)ud);
}
static void on_send_now(GtkButton *b, gpointer ud) {
  (void)b;
  ctrl_start_send((XferLinuxApp *)ud, NULL);
}

GtkWidget *ui_send_build(XferLinuxApp *st) {
  GtkWidget *page = adw_preferences_page_new(), *qgrp = adw_preferences_group_new();
  GtkWidget *qbtns = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *add_f = gtk_button_new_with_label("Add Files"),
            *add_d = gtk_button_new_with_label("Add Folders");
  GtkWidget *clr = gtk_button_new_with_label("Clear"), *pgrp = adw_preferences_group_new();
  GtkWidget *ref = gtk_button_new_from_icon_name("view-refresh-symbolic");
  GtkWidget *tgrp = adw_preferences_group_new(), *send_btn = gtk_button_new_with_label("Send Now");
  GtkDropTarget *dt;

  st->send_queue_group = qgrp;
  adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(qgrp), "Files to Send");
  gtk_widget_set_valign(qbtns, GTK_ALIGN_CENTER);
  gtk_box_append(GTK_BOX(qbtns), add_f);
  gtk_box_append(GTK_BOX(qbtns), add_d);
  gtk_box_append(GTK_BOX(qbtns), clr);
  adw_preferences_group_set_header_suffix(ADW_PREFERENCES_GROUP(qgrp), qbtns);

  st->send_queue_list = gtk_list_box_new();
  gtk_list_box_set_selection_mode(GTK_LIST_BOX(st->send_queue_list), GTK_SELECTION_NONE);
  gtk_widget_add_css_class(st->send_queue_list, "boxed-list");
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(qgrp), st->send_queue_list);
  adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(qgrp));

  adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(pgrp), "Nearby Devices");
  gtk_widget_set_valign(ref, GTK_ALIGN_CENTER);
  gtk_widget_add_css_class(ref, "flat");
  gtk_widget_set_tooltip_text(ref, "Refresh nearby devices");
  adw_preferences_group_set_header_suffix(ADW_PREFERENCES_GROUP(pgrp), ref);
  st->send_peers_list = gtk_list_box_new();
  gtk_list_box_set_selection_mode(GTK_LIST_BOX(st->send_peers_list), GTK_SELECTION_NONE);
  gtk_widget_add_css_class(st->send_peers_list, "boxed-list");
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(pgrp), st->send_peers_list);
  adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(pgrp));

  adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(tgrp), "Destination");
  st->send_target_entry = adw_entry_row_new();
  adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->send_target_entry),
                                "IP:47911 or xfer://v1?...");
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(tgrp), st->send_target_entry);
  gtk_widget_add_css_class(send_btn, "suggested-action");
  gtk_widget_add_css_class(send_btn, "pill");
  gtk_widget_set_halign(send_btn, GTK_ALIGN_CENTER);
  gtk_widget_set_margin_top(send_btn, 16);
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(tgrp), send_btn);
  adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(tgrp));

  st->send_clear_btn = clr;
  st->send_now_btn = send_btn;
  g_signal_connect(add_f, "clicked", G_CALLBACK(on_add_files_clicked), st);
  g_signal_connect(add_d, "clicked", G_CALLBACK(on_add_folders_clicked), st);
  g_signal_connect(clr, "clicked", G_CALLBACK(on_clear_clicked), st);
  g_signal_connect(ref, "clicked", G_CALLBACK(on_refresh_peers), st);
  g_signal_connect(send_btn, "clicked", G_CALLBACK(on_send_now), st);

  dt = gtk_drop_target_new(GDK_TYPE_FILE_LIST, GDK_ACTION_COPY);
  g_signal_connect(dt, "drop", G_CALLBACK(on_drop_files), st);
  gtk_widget_add_controller(page, GTK_EVENT_CONTROLLER(dt));
  ui_send_refresh_queue(st);
  ui_send_update_peers(st, NULL, 0u);
  return page;
}
