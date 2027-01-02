#include "xfer_linux.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  XferLinuxApp *st;
  XferEvent ev;
  char peer_fp[65];
} IdleEvent;

static void send_desktop_notification(XferLinuxApp *st, const char *title, const char *body) {
  GNotification *n;
  if (!st || !st->app || st->shutting_down) {
    return;
  }
  n = g_notification_new(title);
  g_notification_set_body(n, body);
  g_application_send_notification(G_APPLICATION(st->app), "xfer-transfer-result", n);
  g_object_unref(n);
}

static void stop_poll(XferLinuxApp *st) {
  if (st->poll_src_id != 0u) {
    g_source_remove(st->poll_src_id);
    st->poll_src_id = 0u;
  }
}

static gboolean on_poll_stats(gpointer ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  XferStats stats;
  if (!st->session || !st->session_active || st->shutting_down) {
    st->poll_src_id = 0u;
    return G_SOURCE_REMOVE;
  }
  if (xferSessionGetStats(st->session, &stats) == XFER_OK) {
    if (stats.state == XFER_STATE_TRANSFERRING) {
      if (st->speed_count < XFER_SPEED_SAMPLES) {
        st->speed_samples[st->speed_count++] = stats.net_bps;
      } else {
        memmove(&st->speed_samples[0], &st->speed_samples[1],
                (XFER_SPEED_SAMPLES - 1u) * sizeof(uint64_t));
        st->speed_samples[XFER_SPEED_SAMPLES - 1u] = stats.net_bps;
      }
    }
    if (st->xfer_dialog) {
      dialog_update_transfer(st, &stats);
    }
  }
  return G_SOURCE_CONTINUE;
}

static gboolean handle_event_main(gpointer ud) {
  IdleEvent *ie = (IdleEvent *)ud;
  XferLinuxApp *st = ie->st;
  const XferEvent *ev = &ie->ev;
  if (!st->session || st->shutting_down) {
    g_free(ie);
    return G_SOURCE_REMOVE;
  }
  switch (ev->type) {
    case XFER_EVT_AUTH_SAS_READY:
      if (ie->peer_fp[0] != '\0' && trusted_is_known(ie->peer_fp)) {
        (void)xferSessionConfirmAuth(st->session, true);
        ui_toast(st, "Trusted device verified automatically.");
      } else {
        dialog_show_sas(st, ev->sas_code, ie->peer_fp);
      }
      break;
    case XFER_EVT_CONFLICT_PROMPT:
      dialog_show_conflict(st, ev->file_id, ev->path_utf8);
      break;
    case XFER_EVT_STATE_CHANGED:
      st->is_paused = (ev->state == XFER_STATE_PAUSED);
      if ((ev->state == XFER_STATE_MANIFEST_SYNC || ev->state == XFER_STATE_TRANSFERRING) &&
          !st->xfer_dialog) {
        dialog_show_transfer(st);
      }
      break;
    case XFER_EVT_SESSION_ENDED: {
      char msg[320];
      XferStats final_st;
      bool have_st = (xferSessionGetStats(st->session, &final_st) == XFER_OK);
      stop_poll(st);
      dialog_close_transfer(st);
      if (st->discovery && st->is_receiving) {
        (void)xferDiscoverySetAnnounce(st->discovery, false, 0u, st->cfg.device_name);
      }
      if (ev->state != XFER_STATE_COMPLETED && ev->state != XFER_STATE_CANCELLED) {
        XferLogEntry le;
        (void)fprintf(stderr, "XFER failed: %s (%d)\n", xferStatusString(ev->status),
                      (int)ev->status);
        while (xferSessionPopLog(st->session, &le) == XFER_OK) {
          (void)fprintf(stderr, "  [L%u/M%u] %s (%s)\n", (unsigned)le.level, (unsigned)le.module_id,
                        le.msg, xferStatusString((XferStatus)le.status_code));
        }
      }
      xferSessionDestroy(st->session);
      st->session = NULL;
      st->session_active = false;
      st->is_paused = false;
      st->is_receiving = false;
      st->qr_size = 0;
      st->pairing_uri[0] = '\0';
      st->listen_addr[0] = '\0';
      st->speed_count = 0u;
      ui_receive_refresh(st);
      if (ev->state == XFER_STATE_COMPLETED) {
        char sz[32];
        fmt_bytes(sz, sizeof(sz), have_st ? final_st.disk_bytes_done : 0u);
        (void)snprintf(msg, sizeof(msg), "Transfer complete (%s, %u files).", sz,
                       have_st ? final_st.files_done : 0u);
        ui_toast(st, msg);
        send_desktop_notification(st, "XFER Complete", msg);
      } else if (ev->state == XFER_STATE_CANCELLED) {
        ui_toast(st, "Transfer cancelled.");
      } else {
        (void)snprintf(msg, sizeof(msg), "Transfer failed [%s (%d)]: %s",
                       xferStatusString(ev->status), (int)ev->status, xferStatusHint(ev->status));
        ui_toast(st, msg);
        send_desktop_notification(st, "XFER Failed", msg);
      }
      break;
    }
    default:
      break;
  }
  g_free(ie);
  return G_SOURCE_REMOVE;
}

static void on_xfer_event_bg(const XferEvent *ev, void *ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  IdleEvent *ie;
  if (!st || !ev) {
    return;
  }
  ie = (IdleEvent *)g_malloc0(sizeof(*ie));
  ie->st = st;
  ie->ev = *ev;
  if (ev->type == XFER_EVT_AUTH_SAS_READY && st->session) {
    uint8_t pk[XFER_PUBKEY_BYTES];
    bool valid = false;
    if (xferSessionGetPeerPubkey(st->session, pk, &valid) == XFER_OK && valid) {
      (void)xferPubkeyFingerprint(ie->peer_fp, pk);
    }
  }
  g_idle_add(handle_event_main, ie);
}

static void apply_common_cfg(const XferLinuxApp *st, XferConfig *cfg) {
  xferConfigInitDefault(cfg);
  cfg->device_name = st->cfg.device_name;
  cfg->port = (uint16_t)st->cfg.tcp_port;
  cfg->pool_bytes = (size_t)st->cfg.pool_mib * 1048576u;
  cfg->max_channels = (uint16_t)st->cfg.max_channels;
  cfg->crypto_mode = (XferCryptoMode)st->cfg.crypto_mode;
  cfg->integrity_mode = (XferIntegrityMode)st->cfg.integrity_mode;
  cfg->conflict_policy = (XferConflictPolicy)st->cfg.conflict_policy;
  cfg->enable_lz4 = st->cfg.enable_lz4;
  cfg->enable_resume = st->cfg.enable_resume;
  cfg->enable_bbr = st->cfg.enable_bbr;
  cfg->enable_async_finalize = st->cfg.enable_async_finalize;
  if (cfg->crypto_mode == XFER_CRYPTO_NONE && cfg->integrity_mode == XFER_INTEGRITY_AEAD_ONLY) {
    cfg->integrity_mode = XFER_INTEGRITY_FULL_XXH3;
  }
  if (cfg->integrity_mode == XFER_INTEGRITY_FAST_TCP_ONLY &&
      (cfg->crypto_mode != XFER_CRYPTO_NONE || cfg->enable_lz4)) {
    cfg->integrity_mode =
      (cfg->crypto_mode == XFER_CRYPTO_NONE) ? XFER_INTEGRITY_FULL_XXH3 : XFER_INTEGRITY_AEAD_ONLY;
  }
  cfg->event_cb = on_xfer_event_bg;
  cfg->event_user_data = (void *)(uintptr_t)st;
}

void ctrl_start_send(XferLinuxApp *st, const char *passphrase) {
  XferConfig cfg;
  XferUriInfo ui;
  char host[128];
  uint16_t port;
  const char *target;
  const char **paths;
  guint i;
  XferStatus rc;
  if (st->session_active) {
    ui_toast(st, "A transfer is already active.");
    return;
  }
  if (!st->send_queue || st->send_queue->len == 0u) {
    ui_toast(st, "Add at least one file or folder first.");
    return;
  }
  target = gtk_editable_get_text(GTK_EDITABLE(st->send_target_entry));
  if (!target || target[0] == '\0') {
    ui_toast(st, "Enter a receiver address or paste a pairing URI.");
    return;
  }
  apply_common_cfg(st, &cfg);
  cfg.role = XFER_ROLE_SENDER;
  if (g_str_has_prefix(target, "xfer://v1?")) {
    if (xferUriDecode(&ui, target) != XFER_OK) {
      ui_toast(st, "Invalid xfer:// pairing URI.");
      return;
    }
    cfg.host = ui.host;
    cfg.port = ui.port;
    cfg.pairing_mode = XFER_PAIR_QR;
    cfg.expected_peer_pubkey = ui.pubkey;
    cfg.qr_psk = ui.qr_psk;
  } else {
    port = (uint16_t)st->cfg.tcp_port;
    if (!parse_host_port(target, host, sizeof(host), &port)) {
      ui_toast(st, "Invalid host or port (use IP:47911).");
      return;
    }
    cfg.host = host;
    cfg.port = port;
    cfg.pairing_mode = XFER_PAIR_SAS;
  }
  if (cfg.crypto_mode == XFER_CRYPTO_AT_REST) {
    if (!passphrase || passphrase[0] == '\0') {
      dialog_prompt_at_rest_pass(st);
      return;
    }
    cfg.at_rest_passphrase = (const uint8_t *)passphrase;
    cfg.at_rest_passphrase_len = strlen(passphrase);
  }
  paths = (const char **)g_new0(const char *, st->send_queue->len);
  for (i = 0u; i < st->send_queue->len; ++i) {
    paths[i] = (const char *)g_ptr_array_index(st->send_queue, i);
  }
  cfg.source_paths = paths;
  cfg.source_count = (size_t)st->send_queue->len;
  rc = xferSessionCreate(&st->session, &cfg);
  g_free((gpointer)paths);
  if (rc != XFER_OK) {
    char msg[256];
    (void)snprintf(msg, sizeof(msg), "Cannot create session: %s", xferStatusHint(rc));
    ui_toast(st, msg);
    return;
  }
  st->is_receiving = false;
  st->is_paused = false;
  st->session_active = true;
  st->speed_count = 0u;
  dialog_show_transfer(st);
  rc = xferSessionStart(st->session);
  if (rc != XFER_OK) {
    char msg[256];
    xferSessionDestroy(st->session);
    st->session = NULL;
    st->session_active = false;
    dialog_close_transfer(st);
    (void)snprintf(msg, sizeof(msg), "Cannot start session: %s", xferStatusHint(rc));
    ui_toast(st, msg);
    return;
  }
  st->poll_src_id = g_timeout_add(500u, on_poll_stats, st);
}

void ctrl_start_receive(XferLinuxApp *st) {
  XferConfig cfg;
  XferStatus rc;
  uint16_t bp = 0u;
  uint8_t pk[XFER_PUBKEY_BYTES], psk[XFER_QR_PSK_BYTES];
  XferNetAddr addrs[8];
  size_t ac = 0u;
  const char *ip = "127.0.0.1";
  if (st->session_active) {
    ui_toast(st, "A session is already active.");
    return;
  }
  (void)g_mkdir_with_parents(st->cfg.recv_dir, 0755);
  apply_common_cfg(st, &cfg);
  cfg.role = XFER_ROLE_RECEIVER;
  cfg.dest_dir = st->cfg.recv_dir;
  rc = xferSessionCreate(&st->session, &cfg);
  if (rc != XFER_OK) {
    char msg[256];
    (void)snprintf(msg, sizeof(msg), "Cannot create receiver: %s", xferStatusHint(rc));
    ui_toast(st, msg);
    return;
  }
  st->is_receiving = true;
  st->is_paused = false;
  st->session_active = true;
  st->speed_count = 0u;
  rc = xferSessionStart(st->session);
  if (rc != XFER_OK) {
    char msg[256];
    xferSessionDestroy(st->session);
    st->session = NULL;
    st->session_active = false;
    st->is_receiving = false;
    (void)snprintf(msg, sizeof(msg), "Cannot start receiver: %s", xferStatusHint(rc));
    ui_toast(st, msg);
    return;
  }
  (void)xferSessionGetBoundPort(st->session, &bp);
  if (bp == 0u) {
    bp = (uint16_t)st->cfg.tcp_port;
  }
  if (xferNetGetLocalAddrs(addrs, 8u, &ac) == XFER_OK && ac > 0u) {
    ip = addrs[0].ip_str;
  }
  (void)snprintf(st->listen_addr, sizeof(st->listen_addr), "%s:%u", ip, (unsigned)bp);
  if (xferSessionGetLocalPairingInfo(st->session, pk, psk) == XFER_OK) {
    if (xferUriEncode(st->pairing_uri, sizeof(st->pairing_uri), NULL, ip, bp, pk, psk,
                      st->cfg.device_name) == XFER_OK) {
      (void)qr_encode_uri(st, st->pairing_uri);
    }
    xferSecureZero(psk, sizeof(psk));
  }
  if (st->discovery) {
    (void)xferDiscoverySetAnnounce(st->discovery, true, bp, st->cfg.device_name);
  }
  ui_receive_refresh(st);
  st->poll_src_id = g_timeout_add(500u, on_poll_stats, st);
}

void ctrl_cancel(XferLinuxApp *st, bool kp) {
  if (st->session) {
    (void)xferSessionCancel(st->session, kp);
  }
}
void ctrl_toggle_pause(XferLinuxApp *st) {
  if (st->session) {
    if (st->is_paused) {
      (void)xferSessionResume(st->session);
    } else {
      (void)xferSessionPause(st->session);
    }
  }
}

static gboolean on_poll_discovery(gpointer ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  XferPeerInfo peers[64];
  size_t count = 0u;
  uint64_t dropped = 0u;
  if (!st->discovery || st->shutting_down) {
    st->disc_src_id = 0u;
    return G_SOURCE_REMOVE;
  }
  if (xferDiscoverySnapshot(st->discovery, peers, 64u, &count, &dropped) == XFER_OK) {
    ui_send_update_peers(st, peers, count);
  }
  return G_SOURCE_CONTINUE;
}

void ctrl_discovery_start(XferLinuxApp *st) {
  XferDiscoveryConfig dc;
  if (st->discovery) {
    return;
  }
  xferDiscoveryConfigInit(&dc);
  dc.udp_port = XFER_DEFAULT_UDP;
  dc.device_name = st->cfg.device_name;
  if (xferDiscoveryCreate(&st->discovery, &dc) == XFER_OK) {
    if (xferDiscoveryStart(st->discovery) == XFER_OK) {
      st->disc_src_id = g_timeout_add(1500u, on_poll_discovery, st);
    } else {
      xferDiscoveryDestroy(st->discovery);
      st->discovery = NULL;
    }
  }
}
void ctrl_discovery_probe(XferLinuxApp *st) {
  if (st->discovery) {
    (void)xferDiscoveryProbeNow(st->discovery);
  }
}

void ctrl_shutdown(XferLinuxApp *st) {
  st->shutting_down = true;
  st->vault_cancel = 1;
  stop_poll(st);
  if (st->disc_src_id != 0u) {
    g_source_remove(st->disc_src_id);
    st->disc_src_id = 0u;
  }
  if (st->session) {
    (void)xferSessionCancel(st->session, true);
    xferSessionDestroy(st->session);
    st->session = NULL;
  }
  if (st->discovery) {
    xferDiscoveryDestroy(st->discovery);
    st->discovery = NULL;
  }
  cfg_save(&st->cfg);
}
