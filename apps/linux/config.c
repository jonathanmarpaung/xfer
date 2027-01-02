#include "xfer_linux.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void cfg_dir_path(char *out, size_t cap) {
  const char *base = g_get_user_config_dir();
  (void)snprintf(out, cap, "%s/xfer", base ? base : ".");
}
static int clamp_int(int v, int lo, int hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}
static bool is_valid_fp(const char *s) {
  size_t i;
  if (!s) {
    return false;
  }
  for (i = 0u; i < 64u; ++i) {
    char c = s[i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
      return false;
    }
  }
  return s[64] == '\0';
}

void cfg_load(XferLinuxConfig *cfg) {
  char dir[4096], path[4128];
  const char *dl = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
  const char *home = g_get_home_dir();
  GKeyFile *kf = NULL;
  memset(cfg, 0, sizeof(*cfg));
  if (gethostname(cfg->device_name, sizeof(cfg->device_name) - 1u) != 0 ||
      cfg->device_name[0] == '\0') {
    (void)snprintf(cfg->device_name, sizeof(cfg->device_name), "Linux-Device");
  }
  cfg->device_name[sizeof(cfg->device_name) - 1u] = '\0';
  cfg->theme = 0;
  cfg->crypto_mode = (int)XFER_CRYPTO_TRANSIT;
  cfg->integrity_mode = (int)XFER_INTEGRITY_AEAD_ONLY;
  cfg->pool_mib = 128;
  cfg->max_channels = 4;
  cfg->tcp_port = (int)XFER_DEFAULT_PORT;
  cfg->enable_lz4 = true;
  cfg->enable_resume = true;
  cfg->enable_bbr = false;
  cfg->enable_async_finalize = true;
  cfg->conflict_policy = (int)XFER_CONFLICT_AUTO_RENAME;
  (void)snprintf(cfg->recv_dir, sizeof(cfg->recv_dir), "%s/XFER",
                 (dl && dl[0]) ? dl : (home ? home : "."));

  cfg_dir_path(dir, sizeof(dir));
  (void)snprintf(path, sizeof(path), "%s/config.ini", dir);
  kf = g_key_file_new();
  if (g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, NULL)) {
    GError *err = NULL;
    int iv;
    gboolean bv;
    char *s = g_key_file_get_string(kf, "xfer", "device_name", NULL);
    if (s && s[0]) {
      (void)snprintf(cfg->device_name, sizeof(cfg->device_name), "%s", s);
    }
    g_free(s);
    s = g_key_file_get_string(kf, "xfer", "recv_dir", NULL);
    if (s && s[0]) {
      (void)snprintf(cfg->recv_dir, sizeof(cfg->recv_dir), "%s", s);
    }
    g_free(s);
    iv = g_key_file_get_integer(kf, "xfer", "theme", &err);
    if (!err) {
      cfg->theme = clamp_int(iv, 0, 2);
    }
    g_clear_error(&err);
    iv = g_key_file_get_integer(kf, "xfer", "crypto_mode", &err);
    if (!err) {
      cfg->crypto_mode = clamp_int(iv, 0, 2);
    }
    g_clear_error(&err);
    iv = g_key_file_get_integer(kf, "xfer", "integrity_mode", &err);
    if (!err) {
      cfg->integrity_mode = clamp_int(iv, 0, 2);
    }
    g_clear_error(&err);
    iv = g_key_file_get_integer(kf, "xfer", "pool_mib", &err);
    if (!err) {
      cfg->pool_mib = clamp_int(iv, 32, 256);
    }
    g_clear_error(&err);
    iv = g_key_file_get_integer(kf, "xfer", "max_channels", &err);
    if (!err) {
      cfg->max_channels = clamp_int(iv, 1, 8);
    }
    g_clear_error(&err);
    iv = g_key_file_get_integer(kf, "xfer", "tcp_port", &err);
    if (!err) {
      cfg->tcp_port = clamp_int(iv, 1024, 65535);
    }
    g_clear_error(&err);
    iv = g_key_file_get_integer(kf, "xfer", "conflict_policy", &err);
    if (!err) {
      cfg->conflict_policy = clamp_int(iv, 0, 3);
    }
    g_clear_error(&err);
    bv = g_key_file_get_boolean(kf, "xfer", "enable_lz4", &err);
    if (!err) {
      cfg->enable_lz4 = (bv != FALSE);
    }
    g_clear_error(&err);
    bv = g_key_file_get_boolean(kf, "xfer", "enable_resume", &err);
    if (!err) {
      cfg->enable_resume = (bv != FALSE);
    }
    g_clear_error(&err);
    bv = g_key_file_get_boolean(kf, "xfer", "enable_bbr", &err);
    if (!err) {
      cfg->enable_bbr = (bv != FALSE);
    }
    g_clear_error(&err);
    bv = g_key_file_get_boolean(kf, "xfer", "enable_async_finalize", &err);
    if (!err) {
      cfg->enable_async_finalize = (bv != FALSE);
    }
    g_clear_error(&err);
  }
  g_key_file_unref(kf);
}

void cfg_save(const XferLinuxConfig *cfg) {
  char dir[4096], path[4128];
  GKeyFile *kf = g_key_file_new();
  cfg_dir_path(dir, sizeof(dir));
  (void)g_mkdir_with_parents(dir, 0700);
  (void)snprintf(path, sizeof(path), "%s/config.ini", dir);
  g_key_file_set_string(kf, "xfer", "device_name", cfg->device_name);
  g_key_file_set_string(kf, "xfer", "recv_dir", cfg->recv_dir);
  g_key_file_set_integer(kf, "xfer", "theme", cfg->theme);
  g_key_file_set_integer(kf, "xfer", "crypto_mode", cfg->crypto_mode);
  g_key_file_set_integer(kf, "xfer", "integrity_mode", cfg->integrity_mode);
  g_key_file_set_integer(kf, "xfer", "pool_mib", cfg->pool_mib);
  g_key_file_set_integer(kf, "xfer", "max_channels", cfg->max_channels);
  g_key_file_set_integer(kf, "xfer", "tcp_port", cfg->tcp_port);
  g_key_file_set_integer(kf, "xfer", "conflict_policy", cfg->conflict_policy);
  g_key_file_set_boolean(kf, "xfer", "enable_lz4", cfg->enable_lz4 ? TRUE : FALSE);
  g_key_file_set_boolean(kf, "xfer", "enable_resume", cfg->enable_resume ? TRUE : FALSE);
  g_key_file_set_boolean(kf, "xfer", "enable_bbr", cfg->enable_bbr ? TRUE : FALSE);
  g_key_file_set_boolean(kf, "xfer", "enable_async_finalize",
                         cfg->enable_async_finalize ? TRUE : FALSE);
  (void)g_key_file_save_to_file(kf, path, NULL);
  g_key_file_unref(kf);
}

void cfg_apply_theme(int theme) {
  AdwStyleManager *sm = adw_style_manager_get_default();
  adw_style_manager_set_color_scheme(
    sm, theme == 1 ? ADW_COLOR_SCHEME_FORCE_LIGHT
                   : (theme == 2 ? ADW_COLOR_SCHEME_FORCE_DARK : ADW_COLOR_SCHEME_DEFAULT));
}

bool trusted_is_known(const char *fp_hex) {
  char dir[4096], path[4128];
  GKeyFile *kf;
  bool found = false;
  if (!is_valid_fp(fp_hex)) {
    return false;
  }
  cfg_dir_path(dir, sizeof(dir));
  (void)snprintf(path, sizeof(path), "%s/trusted.ini", dir);
  kf = g_key_file_new();
  if (g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, NULL)) {
    found = (g_key_file_has_key(kf, "devices", fp_hex, NULL) != FALSE);
  }
  g_key_file_unref(kf);
  return found;
}

void trusted_save(const char *fp_hex, const char *label) {
  char dir[4096], path[4128];
  GKeyFile *kf;
  if (!is_valid_fp(fp_hex)) {
    return;
  }
  cfg_dir_path(dir, sizeof(dir));
  (void)g_mkdir_with_parents(dir, 0700);
  (void)snprintf(path, sizeof(path), "%s/trusted.ini", dir);
  kf = g_key_file_new();
  (void)g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, NULL);
  g_key_file_set_string(kf, "devices", fp_hex, (label && label[0]) ? label : "Trusted peer");
  (void)g_key_file_save_to_file(kf, path, NULL);
  g_key_file_unref(kf);
}
