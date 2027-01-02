#ifndef XFER_LINUX_H
#define XFER_LINUX_H

#include "xfer/xfer.h"

#include <adwaita.h>
#include <cairo.h>
#include <gtk/gtk.h>
#include <qrcodegen.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define XFER_APP_ID "dev.xfer.Xfer"
#define XFER_SPEED_SAMPLES 60u
#define XFER_DEFAULT_PORT 47911u
#define XFER_DEFAULT_UDP 47910u

typedef struct {
  char device_name[129];
  int theme;
  int crypto_mode;
  int integrity_mode;
  int pool_mib;
  int max_channels;
  int tcp_port;
  bool enable_lz4;
  bool enable_resume;
  bool enable_bbr;
  bool enable_async_finalize;
  int conflict_policy;
  char recv_dir[4096];
} XferLinuxConfig;

typedef struct {
  AdwApplication *app;
  AdwApplicationWindow *window;
  AdwToastOverlay *toast_overlay;
  AdwViewStack *stack;

  XferLinuxConfig cfg;
  XferSession *session;
  bool is_receiving;
  bool is_paused;
  bool session_active;
  bool shutting_down;
  volatile int vault_cancel;
  XferDiscovery *discovery;

  GPtrArray *send_queue;
  uint64_t speed_samples[XFER_SPEED_SAMPLES];
  size_t speed_count;
  guint poll_src_id;
  guint disc_src_id;

  uint8_t qr_buf[qrcodegen_BUFFER_LEN_MAX];
  int qr_size;
  char pairing_uri[513];
  char listen_addr[128];

  GtkWidget *send_queue_list;
  GtkWidget *send_queue_group;
  GtkWidget *send_peers_list;
  GtkWidget *send_target_entry;
  GtkWidget *send_now_btn;
  GtkWidget *send_clear_btn;

  GtkWidget *recv_status_label;
  GtkWidget *recv_dest_row;
  GtkWidget *recv_toggle_btn;
  GtkWidget *recv_qr_area;
  GtkWidget *recv_qr_box;
  GtkWidget *recv_uri_row;
  GtkWidget *recv_copy_btn;

  bool vault_encrypt;
  bool vault_running;
  char vault_src[4096];
  char vault_dst[4096];
  GtkWidget *vault_src_row;
  GtkWidget *vault_dst_row;
  GtkWidget *vault_pass_entry;
  GtkWidget *vault_confirm_entry;
  GtkWidget *vault_run_btn;
  GtkWidget *vault_progress;
  GtkWidget *vault_status_label;

  AdwDialog *xfer_dialog;
  GtkWidget *xd_title;
  GtkWidget *xd_bytes_bar;
  GtkWidget *xd_bytes_label;
  GtkWidget *xd_speed_label;
  GtkWidget *xd_files_bar;
  GtkWidget *xd_files_label;
  GtkWidget *xd_eta_label;
  GtkWidget *xd_meta_label;
  GtkWidget *xd_chart;
  GtkWidget *xd_pause_btn;
} XferLinuxApp;

void cfg_load(XferLinuxConfig *cfg);
void cfg_save(const XferLinuxConfig *cfg);
void cfg_apply_theme(int theme);
bool trusted_is_known(const char *fp_hex);
void trusted_save(const char *fp_hex, const char *label);

void fmt_bytes(char *out, size_t cap, uint64_t bytes);
void fmt_eta(char *out, size_t cap, uint64_t sec);
bool parse_host_port(const char *input, char *host_out, size_t host_cap, uint16_t *port_out);
const char *os_kind_icon(uint8_t os_kind);
const char *os_kind_name(uint8_t os_kind);
void ui_toast(XferLinuxApp *st, const char *msg);

bool qr_encode_uri(XferLinuxApp *st, const char *uri);
void qr_draw_cb(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer ud);

GtkWidget *ui_send_build(XferLinuxApp *st);
void ui_send_refresh_queue(XferLinuxApp *st);
void ui_send_add_path(XferLinuxApp *st, const char *path);
void ui_send_update_peers(XferLinuxApp *st, const XferPeerInfo *peers, size_t count);

GtkWidget *ui_receive_build(XferLinuxApp *st);
void ui_receive_refresh(XferLinuxApp *st);
GtkWidget *ui_vault_build(XferLinuxApp *st);
GtkWidget *ui_settings_build(XferLinuxApp *st);

void dialog_show_transfer(XferLinuxApp *st);
void dialog_update_transfer(XferLinuxApp *st, const XferStats *stats);
void dialog_close_transfer(XferLinuxApp *st);
void dialog_show_sas(XferLinuxApp *st, const char *sas_code, const char *fp_hex);
void dialog_show_conflict(XferLinuxApp *st, uint32_t file_id, const char *rel_path);
void dialog_prompt_at_rest_pass(XferLinuxApp *st);

void ctrl_start_send(XferLinuxApp *st, const char *passphrase);
void ctrl_start_receive(XferLinuxApp *st);
void ctrl_cancel(XferLinuxApp *st, bool keep_partial);
void ctrl_toggle_pause(XferLinuxApp *st);
void ctrl_shutdown(XferLinuxApp *st);
void ctrl_discovery_start(XferLinuxApp *st);
void ctrl_discovery_probe(XferLinuxApp *st);

#endif
