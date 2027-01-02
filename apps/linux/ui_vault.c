#include "xfer_linux.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  XferLinuxApp *st;
  XferVaultMode mode;
  char src[4096], dst[4096];
  uint8_t *pass;
  size_t pass_len;
  XferStatus result;
} VaultJob;
typedef struct {
  XferLinuxApp *st;
  uint32_t fd;
} VaultProg;

static void vault_job_free(gpointer p) {
  VaultJob *j = (VaultJob *)p;
  if (!j) {
    return;
  }
  if (j->pass) {
    xferSecureZero(j->pass, j->pass_len);
    g_free(j->pass);
  }
  g_free(j);
}
static gboolean on_vault_prog_main(gpointer ud) {
  VaultProg *vp = (VaultProg *)ud;
  char msg[64];
  if (vp->st && vp->st->vault_running && !vp->st->shutting_down) {
    gtk_progress_bar_pulse(GTK_PROGRESS_BAR(vp->st->vault_progress));
    (void)snprintf(msg, sizeof(msg), "Processed %u file(s)...", vp->fd);
    gtk_label_set_text(GTK_LABEL(vp->st->vault_status_label), msg);
  }
  g_free(vp);
  return G_SOURCE_REMOVE;
}
static void on_vault_prog_bg(uint32_t fd, uint32_t ft, uint64_t bd, uint64_t bt, void *ud) {
  VaultProg *vp = (VaultProg *)g_malloc0(sizeof(*vp));
  (void)ft;
  (void)bd;
  (void)bt;
  vp->st = (XferLinuxApp *)ud;
  vp->fd = fd;
  g_idle_add(on_vault_prog_main, vp);
}
static void vault_thread_fn(GTask *task, gpointer src_obj, gpointer task_data, GCancellable *canc) {
  VaultJob *j = (VaultJob *)task_data;
  XferVaultOpts opts;
  (void)src_obj;
  (void)canc;
  xferVaultOptsInit(&opts);
  opts.progress_cb = on_vault_prog_bg;
  opts.progress_user_data = j->st;
  opts.cancel_flag = &j->st->vault_cancel;
  j->result = xferVaultRun(j->mode, j->src, j->dst, j->pass, j->pass_len, &opts);
  if (j->pass) {
    xferSecureZero(j->pass, j->pass_len);
  }
  g_task_return_boolean(task, j->result == XFER_OK ? TRUE : FALSE);
}
static void on_vault_done(GObject *src_obj, GAsyncResult *res, gpointer ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  VaultJob *j = (VaultJob *)g_task_get_task_data(G_TASK(res));
  char msg[320];
  (void)src_obj;
  st->vault_running = false;
  if (st->shutting_down) {
    return;
  }
  gtk_widget_set_sensitive(st->vault_run_btn, TRUE);
  gtk_widget_set_visible(st->vault_progress, FALSE);
  if (j && j->result == XFER_OK) {
    (void)snprintf(msg, sizeof(msg), "Vault complete: %.280s", j->dst);
    gtk_label_set_text(GTK_LABEL(st->vault_status_label), msg);
    ui_toast(st, "Vault operation completed.");
  } else {
    XferStatus rc = j ? j->result : XFER_ERR_SYS_INTERNAL;
    (void)snprintf(msg, sizeof(msg), "Vault failed: %s", xferStatusHint(rc));
    gtk_label_set_text(GTK_LABEL(st->vault_status_label), msg);
    ui_toast(st, msg);
  }
}
static void on_vault_src_chosen(GObject *src, GAsyncResult *res, gpointer ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  GFile *f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, NULL);
  if (!f) {
    return;
  }
  {
    char *p = g_file_get_path(f);
    if (p) {
      size_t pl = strlen(p);
      (void)snprintf(st->vault_src, sizeof(st->vault_src), "%s", p);
      adw_action_row_set_subtitle(ADW_ACTION_ROW(st->vault_src_row), st->vault_src);
      if (st->vault_encrypt) {
        (void)snprintf(st->vault_dst, sizeof(st->vault_dst), "%s.xferenc", p);
      } else if (pl > 8u && strcmp(p + pl - 8u, ".xferenc") == 0) {
        (void)snprintf(st->vault_dst, sizeof(st->vault_dst), "%.*s", (int)(pl - 8u), p);
      } else {
        (void)snprintf(st->vault_dst, sizeof(st->vault_dst), "%s.dec", p);
      }
      adw_action_row_set_subtitle(ADW_ACTION_ROW(st->vault_dst_row), st->vault_dst);
      g_free(p);
    }
  }
  g_object_unref(f);
}
static void on_pick_vault_src(GtkButton *b, gpointer ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  GtkFileDialog *dlg = gtk_file_dialog_new();
  (void)b;
  gtk_file_dialog_set_title(dlg, "Select File for Vault");
  gtk_file_dialog_open(dlg, GTK_WINDOW(st->window), NULL, on_vault_src_chosen, st);
  g_object_unref(dlg);
}
static void on_mode_toggled(GtkToggleButton *btn, gpointer ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  if (!gtk_toggle_button_get_active(btn)) {
    return;
  }
  st->vault_encrypt = (GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "is_enc")) != 0);
  gtk_widget_set_visible(st->vault_confirm_entry, st->vault_encrypt);
  gtk_button_set_label(GTK_BUTTON(st->vault_run_btn),
                       st->vault_encrypt ? "Encrypt File" : "Decrypt File");
}
static void on_run_vault(GtkButton *b, gpointer ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  const char *p1, *p2;
  VaultJob *j;
  GTask *task;
  (void)b;
  if (st->vault_running) {
    return;
  }
  if (st->vault_src[0] == '\0' || st->vault_dst[0] == '\0') {
    ui_toast(st, "Select a source file first.");
    return;
  }
  p1 = gtk_editable_get_text(GTK_EDITABLE(st->vault_pass_entry));
  p2 = gtk_editable_get_text(GTK_EDITABLE(st->vault_confirm_entry));
  if (!p1 || p1[0] == '\0') {
    ui_toast(st, "Enter a passphrase.");
    return;
  }
  if (st->vault_encrypt && (!p2 || strcmp(p1, p2) != 0)) {
    ui_toast(st, "Passphrases do not match.");
    return;
  }
  j = (VaultJob *)g_malloc0(sizeof(*j));
  j->st = st;
  j->mode = st->vault_encrypt ? XFER_VAULT_ENCRYPT : XFER_VAULT_DECRYPT;
  (void)snprintf(j->src, sizeof(j->src), "%s", st->vault_src);
  (void)snprintf(j->dst, sizeof(j->dst), "%s", st->vault_dst);
  j->pass_len = strlen(p1);
  j->pass = (uint8_t *)g_malloc(j->pass_len);
  memcpy(j->pass, p1, j->pass_len);
  gtk_editable_set_text(GTK_EDITABLE(st->vault_pass_entry), "");
  gtk_editable_set_text(GTK_EDITABLE(st->vault_confirm_entry), "");
  st->vault_cancel = 0;
  st->vault_running = true;
  gtk_widget_set_sensitive(st->vault_run_btn, FALSE);
  gtk_widget_set_visible(st->vault_progress, TRUE);
  gtk_label_set_text(GTK_LABEL(st->vault_status_label), "Deriving key (Argon2id)...");
  task = g_task_new(NULL, NULL, on_vault_done, st);
  g_task_set_task_data(task, j, vault_job_free);
  g_task_run_in_thread(task, vault_thread_fn);
  g_object_unref(task);
}

GtkWidget *ui_vault_build(XferLinuxApp *st) {
  GtkWidget *page = adw_preferences_page_new(), *grp = adw_preferences_group_new();
  GtkWidget *seg = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  GtkWidget *enc = gtk_toggle_button_new_with_label("Encrypt"),
            *dec = gtk_toggle_button_new_with_label("Decrypt");
  GtkWidget *pick = gtk_button_new_with_label("Browse"),
            *run = gtk_button_new_with_label("Encrypt File");
  st->vault_encrypt = true;
  adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(grp), "Offline Vault (.xferenc)");
  adw_preferences_group_set_description(
    ADW_PREFERENCES_GROUP(grp),
    "Argon2id + XChaCha20-Poly1305 encryption. Passphrases are never stored.");
  gtk_widget_add_css_class(seg, "linked");
  gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(dec), GTK_TOGGLE_BUTTON(enc));
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(enc), TRUE);
  g_object_set_data(G_OBJECT(enc), "is_enc", GINT_TO_POINTER(1));
  g_object_set_data(G_OBJECT(dec), "is_enc", GINT_TO_POINTER(0));
  gtk_box_append(GTK_BOX(seg), enc);
  gtk_box_append(GTK_BOX(seg), dec);
  adw_preferences_group_set_header_suffix(ADW_PREFERENCES_GROUP(grp), seg);
  st->vault_src_row = adw_action_row_new();
  adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->vault_src_row), "Source File");
  adw_action_row_set_subtitle(ADW_ACTION_ROW(st->vault_src_row), "Not selected");
  gtk_widget_set_valign(pick, GTK_ALIGN_CENTER);
  adw_action_row_add_suffix(ADW_ACTION_ROW(st->vault_src_row), pick);
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), st->vault_src_row);
  st->vault_dst_row = adw_action_row_new();
  adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->vault_dst_row), "Output File");
  adw_action_row_set_subtitle(ADW_ACTION_ROW(st->vault_dst_row), "Auto-filled from source");
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), st->vault_dst_row);
  st->vault_pass_entry = adw_password_entry_row_new();
  adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->vault_pass_entry), "Passphrase");
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), st->vault_pass_entry);
  st->vault_confirm_entry = adw_password_entry_row_new();
  adw_preferences_row_set_title(ADW_PREFERENCES_ROW(st->vault_confirm_entry), "Confirm Passphrase");
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), st->vault_confirm_entry);
  st->vault_progress = gtk_progress_bar_new();
  gtk_widget_set_margin_top(st->vault_progress, 12);
  gtk_widget_set_visible(st->vault_progress, FALSE);
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), st->vault_progress);
  st->vault_status_label = gtk_label_new("");
  gtk_widget_set_margin_top(st->vault_status_label, 8);
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), st->vault_status_label);
  gtk_widget_add_css_class(run, "suggested-action");
  gtk_widget_add_css_class(run, "pill");
  gtk_widget_set_halign(run, GTK_ALIGN_CENTER);
  gtk_widget_set_margin_top(run, 16);
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), run);
  adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(grp));
  st->vault_run_btn = run;
  g_signal_connect(enc, "toggled", G_CALLBACK(on_mode_toggled), st);
  g_signal_connect(dec, "toggled", G_CALLBACK(on_mode_toggled), st);
  g_signal_connect(pick, "clicked", G_CALLBACK(on_pick_vault_src), st);
  g_signal_connect(run, "clicked", G_CALLBACK(on_run_vault), st);
  return page;
}
