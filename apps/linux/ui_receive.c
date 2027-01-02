#include "xfer_linux.h"

#include <stdio.h>

static void on_dest_chosen(GObject *src, GAsyncResult *res, gpointer ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  GFile *f = gtk_file_dialog_select_folder_finish(GTK_FILE_DIALOG(src), res, NULL);
  if (!f) {
    return;
  }
  {
    char *p = g_file_get_path(f);
    if (p) {
      (void)snprintf(st->cfg.recv_dir, sizeof(st->cfg.recv_dir), "%s", p);
      cfg_save(&st->cfg);
      ui_receive_refresh(st);
      g_free(p);
    }
  }
  g_object_unref(f);
}
static void on_change_dest(GtkButton *b, gpointer ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  GtkFileDialog *dlg = gtk_file_dialog_new();
  (void)b;
  gtk_file_dialog_set_title(dlg, "Choose Receive Folder");
  gtk_file_dialog_select_folder(dlg, GTK_WINDOW(st->window), NULL, on_dest_chosen, st);
  g_object_unref(dlg);
}
static void on_toggle_recv(GtkButton *b, gpointer ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  (void)b;
  if (st->session_active && st->is_receiving) {
    ctrl_cancel(st, false);
  } else {
    ctrl_start_receive(st);
  }
}
static void on_copy_uri(GtkButton *b, gpointer ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  (void)b;
  if (st->pairing_uri[0] == '\0') {
    return;
  }
  gdk_clipboard_set_text(gtk_widget_get_clipboard(GTK_WIDGET(st->window)), st->pairing_uri);
  ui_toast(st, "Pairing URI copied to clipboard.");
}

void ui_receive_refresh(XferLinuxApp *st) {
  bool listening = (st->session_active && st->is_receiving);
  if (listening) {
    char msg[160];
    (void)snprintf(msg, sizeof(msg), "Listening on %s",
                   st->listen_addr[0] ? st->listen_addr : "0.0.0.0");
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->recv_status_label), "Receiving");
    adw_action_row_set_subtitle(ADW_ACTION_ROW(st->recv_status_label), msg);
    gtk_button_set_label(GTK_BUTTON(st->recv_toggle_btn), "Stop Receiving");
    gtk_widget_remove_css_class(st->recv_toggle_btn, "suggested-action");
    gtk_widget_add_css_class(st->recv_toggle_btn, "destructive-action");
  } else {
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->recv_status_label), "Standby");
    adw_action_row_set_subtitle(ADW_ACTION_ROW(st->recv_status_label),
                                "Start receiving to announce this device on the local network.");
    gtk_button_set_label(GTK_BUTTON(st->recv_toggle_btn), "Start Receiving");
    gtk_widget_remove_css_class(st->recv_toggle_btn, "destructive-action");
    gtk_widget_add_css_class(st->recv_toggle_btn, "suggested-action");
  }
  adw_action_row_set_subtitle(ADW_ACTION_ROW(st->recv_dest_row), st->cfg.recv_dir);
  gtk_widget_set_visible(st->recv_qr_box, listening && st->qr_size > 0);
  if (listening && st->pairing_uri[0] != '\0') {
    adw_action_row_set_subtitle(ADW_ACTION_ROW(st->recv_uri_row), st->pairing_uri);
    gtk_widget_queue_draw(st->recv_qr_area);
  }
}

GtkWidget *ui_receive_build(XferLinuxApp *st) {
  GtkWidget *page = adw_preferences_page_new(), *grp = adw_preferences_group_new();
  GtkWidget *chg = gtk_button_new_with_label("Change"),
            *tog = gtk_button_new_with_label("Start Receiving");
  GtkWidget *qr_grp = adw_preferences_group_new(),
            *qr_frame = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  GtkWidget *copy_btn = gtk_button_new_with_label("Copy URI");

  adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(grp), "Receive Files");
  st->recv_status_label = adw_action_row_new();
  gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(st->recv_status_label), FALSE);
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), st->recv_status_label);

  st->recv_dest_row = adw_action_row_new();
  adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->recv_dest_row), "Destination Folder");
  gtk_widget_set_valign(chg, GTK_ALIGN_CENTER);
  adw_action_row_add_suffix(ADW_ACTION_ROW(st->recv_dest_row), chg);
  gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(st->recv_dest_row), FALSE);
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), st->recv_dest_row);

  gtk_widget_add_css_class(tog, "suggested-action");
  gtk_widget_add_css_class(tog, "pill");
  gtk_widget_set_halign(tog, GTK_ALIGN_CENTER);
  gtk_widget_set_margin_top(tog, 16);
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), tog);
  adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(grp));

  adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(qr_grp), "QR Pairing");
  st->recv_qr_area = gtk_drawing_area_new();
  gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(st->recv_qr_area), 220);
  gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(st->recv_qr_area), 220);
  gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(st->recv_qr_area), qr_draw_cb, st, NULL);
  gtk_widget_add_css_class(qr_frame, "xfer-qr-frame");
  gtk_widget_set_halign(qr_frame, GTK_ALIGN_CENTER);
  gtk_widget_set_margin_bottom(qr_frame, 12);
  gtk_box_append(GTK_BOX(qr_frame), st->recv_qr_area);
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(qr_grp), qr_frame);

  st->recv_uri_row = adw_action_row_new();
  adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->recv_uri_row), "Pairing URI");
  gtk_widget_set_valign(copy_btn, GTK_ALIGN_CENTER);
  adw_action_row_add_suffix(ADW_ACTION_ROW(st->recv_uri_row), copy_btn);
  gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(st->recv_uri_row), FALSE);
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(qr_grp), st->recv_uri_row);
  adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(qr_grp));

  st->recv_toggle_btn = tog;
  st->recv_qr_box = qr_grp;
  st->recv_copy_btn = copy_btn;
  g_signal_connect(chg, "clicked", G_CALLBACK(on_change_dest), st);
  g_signal_connect(tog, "clicked", G_CALLBACK(on_toggle_recv), st);
  g_signal_connect(copy_btn, "clicked", G_CALLBACK(on_copy_uri), st);
  ui_receive_refresh(st);
  return page;
}
