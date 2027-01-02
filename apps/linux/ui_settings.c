#include "xfer_linux.h"

#include <stdio.h>

static void on_name_changed(GtkEditable *ed, gpointer ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  const char *t = gtk_editable_get_text(ed);
  if (t) {
    (void)snprintf(st->cfg.device_name, sizeof(st->cfg.device_name), "%s", t);
    cfg_save(&st->cfg);
  }
}
static void on_theme_changed(GObject *o, GParamSpec *p, gpointer ud) {
  XferLinuxApp *st = ud;
  (void)p;
  st->cfg.theme = (int)adw_combo_row_get_selected(ADW_COMBO_ROW(o));
  cfg_apply_theme(st->cfg.theme);
  cfg_save(&st->cfg);
}
static void on_crypto_changed(GObject *o, GParamSpec *p, gpointer ud) {
  XferLinuxApp *st = ud;
  (void)p;
  st->cfg.crypto_mode = (int)adw_combo_row_get_selected(ADW_COMBO_ROW(o));
  cfg_save(&st->cfg);
}
static void on_integrity_changed(GObject *o, GParamSpec *p, gpointer ud) {
  XferLinuxApp *st = ud;
  (void)p;
  st->cfg.integrity_mode = (int)adw_combo_row_get_selected(ADW_COMBO_ROW(o));
  cfg_save(&st->cfg);
}
static void on_conflict_changed(GObject *o, GParamSpec *p, gpointer ud) {
  XferLinuxApp *st = ud;
  (void)p;
  st->cfg.conflict_policy = (int)adw_combo_row_get_selected(ADW_COMBO_ROW(o));
  cfg_save(&st->cfg);
}
static void on_pool_changed(GObject *o, GParamSpec *p, gpointer ud) {
  static const int kp[4] = {32, 64, 128, 256};
  XferLinuxApp *st = ud;
  guint s = adw_combo_row_get_selected(ADW_COMBO_ROW(o));
  (void)p;
  if (s < 4u) {
    st->cfg.pool_mib = kp[s];
    cfg_save(&st->cfg);
  }
}
static void on_port_changed(GObject *o, GParamSpec *p, gpointer ud) {
  XferLinuxApp *st = ud;
  (void)p;
  st->cfg.tcp_port = (int)adw_spin_row_get_value(ADW_SPIN_ROW(o));
  cfg_save(&st->cfg);
}
static void on_channels_changed(GObject *o, GParamSpec *p, gpointer ud) {
  XferLinuxApp *st = ud;
  (void)p;
  st->cfg.max_channels = (int)adw_spin_row_get_value(ADW_SPIN_ROW(o));
  cfg_save(&st->cfg);
}
static void on_switch_lz4(GObject *o, GParamSpec *p, gpointer ud) {
  XferLinuxApp *st = ud;
  (void)p;
  st->cfg.enable_lz4 = (adw_switch_row_get_active(ADW_SWITCH_ROW(o)) != FALSE);
  cfg_save(&st->cfg);
}
static void on_switch_resume(GObject *o, GParamSpec *p, gpointer ud) {
  XferLinuxApp *st = ud;
  (void)p;
  st->cfg.enable_resume = (adw_switch_row_get_active(ADW_SWITCH_ROW(o)) != FALSE);
  cfg_save(&st->cfg);
}
static void on_switch_bbr(GObject *o, GParamSpec *p, gpointer ud) {
  XferLinuxApp *st = ud;
  (void)p;
  st->cfg.enable_bbr = (adw_switch_row_get_active(ADW_SWITCH_ROW(o)) != FALSE);
  cfg_save(&st->cfg);
}
static void on_switch_fin(GObject *o, GParamSpec *p, gpointer ud) {
  XferLinuxApp *st = ud;
  (void)p;
  st->cfg.enable_async_finalize = (adw_switch_row_get_active(ADW_SWITCH_ROW(o)) != FALSE);
  cfg_save(&st->cfg);
}

static GtkWidget *make_combo(const char *title, const char *const *items, guint selected) {
  GtkWidget *row = adw_combo_row_new();
  GtkStringList *sl = gtk_string_list_new(items);
  adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
  adw_combo_row_set_model(ADW_COMBO_ROW(row), G_LIST_MODEL(sl));
  adw_combo_row_set_selected(ADW_COMBO_ROW(row), selected);
  g_object_unref(sl);
  return row;
}

GtkWidget *ui_settings_build(XferLinuxApp *st) {
  static const char *const k_themes[] = {"Follow System", "Light", "Dark", NULL};
  static const char *const k_crypto[] = {"None (Plaintext)", "In-Transit (XChaCha20)",
                                         "At-Rest (.xferenc)", NULL};
  static const char *const k_integ[] = {"Full XXH3-64", "Fast TCP (No Hash)", "AEAD-Only (Faster)",
                                        NULL};
  static const char *const k_conf[] = {"Auto-Rename", "Overwrite", "Skip", "Ask Every Time", NULL};
  static const char *const k_pool[] = {"32 MiB", "64 MiB", "128 MiB", "256 MiB", NULL};
  guint pool_idx = (st->cfg.pool_mib <= 32)
                     ? 0u
                     : (st->cfg.pool_mib <= 64 ? 1u : (st->cfg.pool_mib <= 128 ? 2u : 3u));
  GtkWidget *page = adw_preferences_page_new(), *g_gen = adw_preferences_group_new();
  GtkWidget *g_sec = adw_preferences_group_new(), *g_perf = adw_preferences_group_new(),
            *g_abt = adw_preferences_group_new();
  GtkWidget *name_r = adw_entry_row_new(),
            *theme_r = make_combo("Appearance", k_themes, (guint)st->cfg.theme);
  GtkWidget *port_r = adw_spin_row_new_with_range(1024.0, 65535.0, 1.0);
  GtkWidget *crypto_r = make_combo("Encryption Mode", k_crypto, (guint)st->cfg.crypto_mode);
  GtkWidget *integ_r = make_combo("Integrity Mode", k_integ, (guint)st->cfg.integrity_mode);
  GtkWidget *conf_r = make_combo("File Conflict Policy", k_conf, (guint)st->cfg.conflict_policy);
  GtkWidget *pool_r = make_combo("RAM Pool Budget", k_pool, pool_idx);
  GtkWidget *ch_r = adw_spin_row_new_with_range(1.0, 8.0, 1.0);
  GtkWidget *lz4_r = adw_switch_row_new(), *res_r = adw_switch_row_new();
  GtkWidget *bbr_r = adw_switch_row_new(), *fin_r = adw_switch_row_new(),
            *abt_r = adw_action_row_new();
  char ver[96];
  uint32_t mj = 0u, mn = 0u, pt = 0u;

  adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g_gen), "General");
  adw_preferences_row_set_title(ADW_PREFERENCES_ROW(name_r), "Device Name");
  gtk_editable_set_text(GTK_EDITABLE(name_r), st->cfg.device_name);
  adw_preferences_row_set_title(ADW_PREFERENCES_ROW(port_r), "TCP Port");
  adw_spin_row_set_value(ADW_SPIN_ROW(port_r), (double)st->cfg.tcp_port);
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_gen), name_r);
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_gen), theme_r);
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_gen), port_r);

  adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g_sec), "Security");
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_sec), crypto_r);
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_sec), integ_r);
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_sec), conf_r);

  adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g_perf), "Performance");
  adw_preferences_row_set_title(ADW_PREFERENCES_ROW(ch_r), "Max Parallel Channels");
  adw_spin_row_set_value(ADW_SPIN_ROW(ch_r), (double)st->cfg.max_channels);
  adw_preferences_row_set_title(ADW_PREFERENCES_ROW(lz4_r), "Adaptive LZ4 Compression");
  adw_switch_row_set_active(ADW_SWITCH_ROW(lz4_r), st->cfg.enable_lz4 ? TRUE : FALSE);
  adw_preferences_row_set_title(ADW_PREFERENCES_ROW(res_r), "Resume Checkpoints");
  adw_switch_row_set_active(ADW_SWITCH_ROW(res_r), st->cfg.enable_resume ? TRUE : FALSE);
  adw_preferences_row_set_title(ADW_PREFERENCES_ROW(bbr_r), "TCP BBR Congestion Control");
  adw_switch_row_set_active(ADW_SWITCH_ROW(bbr_r), st->cfg.enable_bbr ? TRUE : FALSE);
  adw_preferences_row_set_title(ADW_PREFERENCES_ROW(fin_r), "Async Finalizer (fsync)");
  adw_switch_row_set_active(ADW_SWITCH_ROW(fin_r), st->cfg.enable_async_finalize ? TRUE : FALSE);
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_perf), pool_r);
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_perf), ch_r);
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_perf), lz4_r);
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_perf), res_r);
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_perf), bbr_r);
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_perf), fin_r);

  xferVersionGet(&mj, &mn, &pt);
  (void)snprintf(ver, sizeof(ver), "XFER %u.%u.%u · Protocol %u.%u · MIT License", mj, mn, pt,
                 XFER_PROTO_MAJOR, XFER_PROTO_MINOR);
  adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g_abt), "About");
  adw_preferences_row_set_title(ADW_PREFERENCES_ROW(abt_r), "XFER for Linux (GTK4)");
  adw_action_row_set_subtitle(ADW_ACTION_ROW(abt_r), ver);
  adw_preferences_group_add(ADW_PREFERENCES_GROUP(g_abt), abt_r);

  adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g_gen));
  adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g_sec));
  adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g_perf));
  adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g_abt));

  g_signal_connect(name_r, "changed", G_CALLBACK(on_name_changed), st);
  g_signal_connect(theme_r, "notify::selected", G_CALLBACK(on_theme_changed), st);
  g_signal_connect(port_r, "notify::value", G_CALLBACK(on_port_changed), st);
  g_signal_connect(crypto_r, "notify::selected", G_CALLBACK(on_crypto_changed), st);
  g_signal_connect(integ_r, "notify::selected", G_CALLBACK(on_integrity_changed), st);
  g_signal_connect(conf_r, "notify::selected", G_CALLBACK(on_conflict_changed), st);
  g_signal_connect(pool_r, "notify::selected", G_CALLBACK(on_pool_changed), st);
  g_signal_connect(ch_r, "notify::value", G_CALLBACK(on_channels_changed), st);
  g_signal_connect(lz4_r, "notify::active", G_CALLBACK(on_switch_lz4), st);
  g_signal_connect(res_r, "notify::active", G_CALLBACK(on_switch_resume), st);
  g_signal_connect(bbr_r, "notify::active", G_CALLBACK(on_switch_bbr), st);
  g_signal_connect(fin_r, "notify::active", G_CALLBACK(on_switch_fin), st);
  return page;
}
