#include "xfer_linux.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void chart_draw_cb(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer ud) {
  const XferLinuxApp *st = (const XferLinuxApp *)ud;
  uint64_t mx = 1u;
  size_t i;
  double w = (double)width, h = (double)height;
  (void)area;
  cairo_set_source_rgba(cr, 0.5, 0.5, 0.5, 0.25);
  cairo_set_line_width(cr, 1.0);
  cairo_move_to(cr, 0.0, h - 0.5);
  cairo_line_to(cr, w, h - 0.5);
  cairo_stroke(cr);
  if (!st || st->speed_count < 2u) {
    return;
  }
  for (i = 0u; i < st->speed_count; ++i) {
    if (st->speed_samples[i] > mx) {
      mx = st->speed_samples[i];
    }
  }
  cairo_set_source_rgb(cr, 0.145, 0.388, 0.922);
  cairo_set_line_width(cr, 2.5);
  for (i = 0u; i < st->speed_count; ++i) {
    double x = ((double)i / (double)(st->speed_count - 1u)) * w;
    double y = h - ((double)st->speed_samples[i] / (double)mx) * (h - 8.0) - 4.0;
    if (i == 0u) {
      cairo_move_to(cr, x, y);
    } else {
      cairo_line_to(cr, x, y);
    }
  }
  cairo_stroke(cr);
}

static void on_xd_pause(GtkButton *b, gpointer ud) {
  (void)b;
  ctrl_toggle_pause((XferLinuxApp *)ud);
}
static void on_xd_cancel(GtkButton *b, gpointer ud) {
  (void)b;
  ctrl_cancel((XferLinuxApp *)ud, true);
}

void dialog_show_transfer(XferLinuxApp *st) {
  AdwDialog *dlg;
  GtkWidget *box, *r1, *r2, *btns, *cancel_btn;
  if (st->xfer_dialog) {
    return;
  }
  dlg = adw_dialog_new();
  adw_dialog_set_title(dlg, st->is_receiving ? "Receiving" : "Sending");
  adw_dialog_set_can_close(dlg, FALSE);
  adw_dialog_set_content_width(dlg, 420);
  box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
  gtk_widget_set_margin_top(box, 20);
  gtk_widget_set_margin_bottom(box, 20);
  gtk_widget_set_margin_start(box, 20);
  gtk_widget_set_margin_end(box, 20);
  st->xd_title = gtk_label_new("Connecting...");
  gtk_widget_add_css_class(st->xd_title, "title-3");
  gtk_box_append(GTK_BOX(box), st->xd_title);
  st->xd_bytes_bar = gtk_progress_bar_new();
  gtk_box_append(GTK_BOX(box), st->xd_bytes_bar);
  r1 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  st->xd_bytes_label = gtk_label_new("0 B / 0 B");
  st->xd_speed_label = gtk_label_new("0 B/s");
  gtk_widget_set_hexpand(st->xd_bytes_label, TRUE);
  gtk_widget_set_halign(st->xd_bytes_label, GTK_ALIGN_START);
  gtk_widget_add_css_class(st->xd_bytes_label, "xfer-tnum");
  gtk_widget_add_css_class(st->xd_speed_label, "xfer-tnum");
  gtk_box_append(GTK_BOX(r1), st->xd_bytes_label);
  gtk_box_append(GTK_BOX(r1), st->xd_speed_label);
  gtk_box_append(GTK_BOX(box), r1);
  st->xd_files_bar = gtk_progress_bar_new();
  gtk_widget_add_css_class(st->xd_files_bar, "xfer-progress-files");
  gtk_box_append(GTK_BOX(box), st->xd_files_bar);
  r2 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  st->xd_files_label = gtk_label_new("0 / 0 files");
  st->xd_eta_label = gtk_label_new("ETA --");
  gtk_widget_set_hexpand(st->xd_files_label, TRUE);
  gtk_widget_set_halign(st->xd_files_label, GTK_ALIGN_START);
  gtk_widget_add_css_class(st->xd_files_label, "xfer-tnum");
  gtk_widget_add_css_class(st->xd_eta_label, "xfer-tnum");
  gtk_box_append(GTK_BOX(r2), st->xd_files_label);
  gtk_box_append(GTK_BOX(r2), st->xd_eta_label);
  gtk_box_append(GTK_BOX(box), r2);
  st->xd_chart = gtk_drawing_area_new();
  gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(st->xd_chart), 72);
  gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(st->xd_chart), chart_draw_cb, st, NULL);
  gtk_box_append(GTK_BOX(box), st->xd_chart);
  st->xd_meta_label = gtk_label_new("");
  gtk_widget_add_css_class(st->xd_meta_label, "dim-label");
  gtk_box_append(GTK_BOX(box), st->xd_meta_label);
  btns = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
  gtk_widget_set_halign(btns, GTK_ALIGN_END);
  gtk_widget_set_margin_top(btns, 8);
  st->xd_pause_btn = gtk_button_new_with_label("Pause");
  cancel_btn = gtk_button_new_with_label("Cancel");
  gtk_widget_add_css_class(cancel_btn, "destructive-action");
  gtk_box_append(GTK_BOX(btns), st->xd_pause_btn);
  gtk_box_append(GTK_BOX(btns), cancel_btn);
  gtk_box_append(GTK_BOX(box), btns);
  g_signal_connect(st->xd_pause_btn, "clicked", G_CALLBACK(on_xd_pause), st);
  g_signal_connect(cancel_btn, "clicked", G_CALLBACK(on_xd_cancel), st);
  adw_dialog_set_child(dlg, box);
  st->xfer_dialog = dlg;
  adw_dialog_present(dlg, GTK_WIDGET(st->window));
}

void dialog_update_transfer(XferLinuxApp *st, const XferStats *s) {
  char b1[32], b2[32], sp[32], eta[32], line[96];
  double bf, ff;
  if (!st->xfer_dialog || !s) {
    return;
  }
  gtk_label_set_text(GTK_LABEL(st->xd_title), xferStateString(s->state));
  bf = s->total_bytes ? (double)s->disk_bytes_done / (double)s->total_bytes : 0.0;
  if (bf > 1.0) {
    bf = 1.0;
  }
  ff = s->total_files ? (double)s->files_done / (double)s->total_files : 0.0;
  if (ff > 1.0) {
    ff = 1.0;
  }
  gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(st->xd_bytes_bar), bf);
  gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(st->xd_files_bar), ff);
  fmt_bytes(b1, sizeof(b1), s->disk_bytes_done);
  fmt_bytes(b2, sizeof(b2), s->total_bytes);
  fmt_bytes(sp, sizeof(sp), s->net_bps);
  fmt_eta(eta, sizeof(eta), s->eta_seconds);
  (void)snprintf(line, sizeof(line), "%s / %s", b1, b2);
  gtk_label_set_text(GTK_LABEL(st->xd_bytes_label), line);
  (void)snprintf(line, sizeof(line), "%s/s", sp);
  gtk_label_set_text(GTK_LABEL(st->xd_speed_label), line);
  (void)snprintf(line, sizeof(line), "%u / %u files", s->files_done, s->total_files);
  gtk_label_set_text(GTK_LABEL(st->xd_files_label), line);
  (void)snprintf(line, sizeof(line), "ETA %s", eta);
  gtk_label_set_text(GTK_LABEL(st->xd_eta_label), line);
  (void)snprintf(line, sizeof(line), "%u channel(s) · %s", (unsigned)s->active_channels,
                 s->is_at_rest ? "At-Rest (.xferenc)"
                               : (s->is_encrypted ? "Encrypted" : "Plaintext"));
  gtk_label_set_text(GTK_LABEL(st->xd_meta_label), line);
  gtk_button_set_label(GTK_BUTTON(st->xd_pause_btn),
                       s->state == XFER_STATE_PAUSED ? "Resume" : "Pause");
  gtk_widget_queue_draw(st->xd_chart);
}

void dialog_close_transfer(XferLinuxApp *st) {
  if (st->xfer_dialog) {
    adw_dialog_force_close(st->xfer_dialog);
    st->xfer_dialog = NULL;
  }
}

typedef struct {
  XferLinuxApp *st;
  GtkWidget *trust_chk;
  char fp[65];
} SasCtx;
static void on_sas_resp(AdwAlertDialog *d, const char *resp, gpointer ud) {
  SasCtx *c = (SasCtx *)ud;
  bool accept = (resp && strcmp(resp, "accept") == 0);
  (void)d;
  if (accept && c->trust_chk && gtk_check_button_get_active(GTK_CHECK_BUTTON(c->trust_chk)) &&
      c->fp[0] != '\0') {
    trusted_save(c->fp, "Verified peer");
  }
  if (c->st->session) {
    (void)xferSessionConfirmAuth(c->st->session, accept);
  }
  g_free(c);
}
void dialog_show_sas(XferLinuxApp *st, const char *sas_code, const char *fp_hex) {
  AdwDialog *dlg = adw_alert_dialog_new("Verify Pairing Code",
                                        "Confirm this 6-digit code matches on both screens.");
  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10), *lbl;
  char fmt[16];
  SasCtx *ctx = (SasCtx *)g_malloc0(sizeof(*ctx));
  ctx->st = st;
  if (fp_hex) {
    (void)snprintf(ctx->fp, sizeof(ctx->fp), "%s", fp_hex);
  }
  if (sas_code && strlen(sas_code) >= 6u) {
    (void)snprintf(fmt, sizeof(fmt), "%.3s %.3s", sas_code, sas_code + 3);
  } else {
    (void)snprintf(fmt, sizeof(fmt), "%s", sas_code ? sas_code : "------");
  }
  lbl = gtk_label_new(fmt);
  gtk_widget_add_css_class(lbl, "xfer-sas-code");
  gtk_widget_set_halign(lbl, GTK_ALIGN_CENTER);
  gtk_box_append(GTK_BOX(box), lbl);
  if (ctx->fp[0] != '\0') {
    char sfp[32];
    GtkWidget *fpl;
    (void)snprintf(sfp, sizeof(sfp), "Key: %.16s...", ctx->fp);
    fpl = gtk_label_new(sfp);
    gtk_widget_add_css_class(fpl, "xfer-mono-dim");
    gtk_box_append(GTK_BOX(box), fpl);
    ctx->trust_chk = gtk_check_button_new_with_label("Remember this device fingerprint (TOFU)");
    gtk_widget_set_halign(ctx->trust_chk, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(box), ctx->trust_chk);
  }
  adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(dlg), box);
  adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "reject", "Reject");
  adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "accept", "Match & Continue");
  adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(dlg), "reject",
                                           ADW_RESPONSE_DESTRUCTIVE);
  adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(dlg), "accept", ADW_RESPONSE_SUGGESTED);
  adw_dialog_set_can_close(dlg, FALSE);
  g_signal_connect(dlg, "response", G_CALLBACK(on_sas_resp), ctx);
  adw_dialog_present(dlg, GTK_WIDGET(st->window));
}

typedef struct {
  XferLinuxApp *st;
  uint32_t file_id;
} ConflictCtx;
static void on_conflict_resp(AdwAlertDialog *d, const char *resp, gpointer ud) {
  ConflictCtx *c = (ConflictCtx *)ud;
  XferConflictPolicy pol = XFER_CONFLICT_SKIP;
  (void)d;
  if (resp && strcmp(resp, "rename") == 0) {
    pol = XFER_CONFLICT_AUTO_RENAME;
  } else if (resp && strcmp(resp, "overwrite") == 0) {
    pol = XFER_CONFLICT_OVERWRITE;
  }
  if (c->st->session) {
    (void)xferSessionResolveConflict(c->st->session, c->file_id, pol);
  }
  g_free(c);
}
void dialog_show_conflict(XferLinuxApp *st, uint32_t file_id, const char *rel_path) {
  char body[640];
  AdwDialog *dlg;
  ConflictCtx *ctx = (ConflictCtx *)g_malloc0(sizeof(*ctx));
  ctx->st = st;
  ctx->file_id = file_id;
  (void)snprintf(body, sizeof(body), "\"%s\" already exists in the destination folder.",
                 rel_path ? rel_path : "File");
  dlg = adw_alert_dialog_new("File Already Exists", body);
  adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "skip", "Skip");
  adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "rename", "Keep Both");
  adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "overwrite", "Overwrite");
  adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(dlg), "overwrite",
                                           ADW_RESPONSE_DESTRUCTIVE);
  adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(dlg), "rename", ADW_RESPONSE_SUGGESTED);
  adw_dialog_set_can_close(dlg, FALSE);
  g_signal_connect(dlg, "response", G_CALLBACK(on_conflict_resp), ctx);
  adw_dialog_present(dlg, GTK_WIDGET(st->window));
}

typedef struct {
  XferLinuxApp *st;
  GtkWidget *e1;
  GtkWidget *e2;
} PassCtx;
static void on_pass_resp(AdwAlertDialog *d, const char *resp, gpointer ud) {
  PassCtx *c = (PassCtx *)ud;
  (void)d;
  if (resp && strcmp(resp, "ok") == 0) {
    const char *p1 = gtk_editable_get_text(GTK_EDITABLE(c->e1)),
               *p2 = gtk_editable_get_text(GTK_EDITABLE(c->e2));
    if (!p1 || p1[0] == '\0' || !p2 || strcmp(p1, p2) != 0) {
      ui_toast(c->st, "Passphrases are empty or do not match.");
    } else {
      char *copy = g_strdup(p1);
      gtk_editable_set_text(GTK_EDITABLE(c->e1), "");
      gtk_editable_set_text(GTK_EDITABLE(c->e2), "");
      ctrl_start_send(c->st, copy);
      xferSecureZero(copy, strlen(copy));
      g_free(copy);
    }
  }
  g_free(c);
}
void dialog_prompt_at_rest_pass(XferLinuxApp *st) {
  AdwDialog *dlg =
    adw_alert_dialog_new("At-Rest Encryption Passphrase",
                         "Files will be encrypted as .xferenc before leaving this device.");
  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
  PassCtx *ctx = (PassCtx *)g_malloc0(sizeof(*ctx));
  ctx->st = st;
  ctx->e1 = gtk_password_entry_new();
  ctx->e2 = gtk_password_entry_new();
  gtk_password_entry_set_show_peek_icon(GTK_PASSWORD_ENTRY(ctx->e1), TRUE);
  gtk_password_entry_set_show_peek_icon(GTK_PASSWORD_ENTRY(ctx->e2), TRUE);
  g_object_set(ctx->e1, "placeholder-text", "Passphrase", (char *)NULL);
  g_object_set(ctx->e2, "placeholder-text", "Confirm passphrase", (char *)NULL);
  gtk_box_append(GTK_BOX(box), ctx->e1);
  gtk_box_append(GTK_BOX(box), ctx->e2);
  adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(dlg), box);
  adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "cancel", "Cancel");
  adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "ok", "Encrypt & Send");
  adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(dlg), "ok", ADW_RESPONSE_SUGGESTED);
  g_signal_connect(dlg, "response", G_CALLBACK(on_pass_resp), ctx);
  adw_dialog_present(dlg, GTK_WIDGET(st->window));
}
