#include "gui_bridge.h"

#include "gui_json.h"
#include "gui_os.h"
#include "gui_qr.h"

#include <nfd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void rOk(webview_t w, const char *id, const char *dj) {
  size_t l = strlen(dj) + 32;
  char *b = malloc(l);
  if (!b) {
    return;
  }
  (void)snprintf(b, l, "{\"ok\":true,\"data\":%s}", dj);
  webview_return(w, id, 0, b);
  free(b);
}
static void rErr(webview_t w, const char *id, int c, const char *m) {
  char b[512];
  GuiJsonBuf jb;
  guiJsonInit(&jb, b, 512);
  guiJsonRaw(&jb, "{\"ok\":false,\"code\":");
  guiJsonI64(&jb, c);
  guiJsonRaw(&jb, ",\"error\":");
  guiJsonStr(&jb, m);
  guiJsonRaw(&jb, "}");
  webview_return(w, id, 0, b);
}
typedef struct {
  webview_t w;
  char *js;
} EJ;
static void runE(webview_t w, void *a) {
  EJ *j = a;
  (void)w;
  webview_eval(j->w, j->js);
  free(j->js);
  free(j);
}
void guiBridgeEmit(GuiApp *a, const char *jo) {
  EJ *j;
  size_t l;
  if (!a || a->shutting_down || !jo) {
    return;
  }
  l = strlen(jo) + 32;
  if (!(j = malloc(sizeof(*j)))) {
    return;
  }
  j->w = a->w;
  if (!(j->js = malloc(l))) {
    free(j);
    return;
  }
  (void)snprintf(j->js, l, "window.__xferOnEvent(%s);", jo);
  webview_dispatch(a->w, runE, j);
}
static void onEv(const XferEvent *ev, void *ud) {
  char b[1024];
  GuiJsonBuf jb;
  guiJsonInit(&jb, b, 1024);
  guiJsonRaw(&jb, "{\"type\":\"state\",\"state\":");
  guiJsonStr(&jb, xferStateString(ev->state));
  guiJsonRaw(&jb, ",\"code\":");
  guiJsonI64(&jb, ev->status);
  guiJsonRaw(&jb, ",\"hint\":");
  guiJsonStr(&jb, xferStatusHint(ev->status));
  if (ev->type == 2) {
    guiJsonRaw(&jb, ",\"sas\":");
    guiJsonStr(&jb, ev->sas_code);
  }
  guiJsonRaw(&jb, "}");
  guiBridgeEmit(ud, b);
}
void guiBridgeOnDrop(const char *p, void *ud) {
  char b[4600];
  GuiJsonBuf jb;
  guiJsonInit(&jb, b, 4600);
  guiJsonRaw(&jb, "{\"type\":\"files_dropped\",\"paths\":[");
  guiJsonStr(&jb, p);
  guiJsonRaw(&jb, "]}");
  guiBridgeEmit(ud, b);
}
static void rpcInit(const char *id, const char *req, void *ud) {
  GuiApp *a = ud;
  char b[4096];
  GuiJsonBuf jb;
  XferNetAddr ad[8];
  size_t ac = 0, i;
  (void)req;
  guiJsonInit(&jb, b, 4096);
  guiJsonRaw(&jb, "{\"version\":\"" XFER_VERSION_STRING "\",\"device_name\":");
  guiJsonStr(&jb, a->cfg.device_name);
  guiJsonRaw(&jb, ",\"dest_dir\":");
  guiJsonStr(&jb, a->cfg.dest_dir);
  guiJsonRaw(&jb, ",\"theme\":");
  guiJsonStr(&jb, a->cfg.theme);
  guiJsonRaw(&jb, ",\"crypto_mode\":");
  guiJsonStr(&jb, a->cfg.crypto_mode);
  guiJsonRaw(&jb, ",\"pool_mib\":");
  guiJsonU64(&jb, a->cfg.pool_mib);
  guiJsonRaw(&jb, ",\"addrs\":[");
  if (!xferNetGetLocalAddrs(ad, 8, &ac)) {
    for (i = 0; i < ac; ++i) {
      if (i) {
        guiJsonRaw(&jb, ",");
      }
      guiJsonRaw(&jb, "{\"ip\":");
      guiJsonStr(&jb, ad[i].ip_str);
      guiJsonRaw(&jb, "}");
    }
  }
  guiJsonRaw(&jb, "]}");
  rOk(a->w, id, b);
}
static void rpcSave(const char *id, const char *req, void *ud) {
  GuiApp *a = ud;
  uint64_t v = 0;
  bool b = 0;
  if (!guiJsonCheckDepth(req, 8)) {
    rErr(a->w, id, -1, "Invalid JSON");
    return;
  }
  (void)guiJsonGetStr(req, "device_name", a->cfg.device_name, 129);
  (void)guiJsonGetStr(req, "dest_dir", a->cfg.dest_dir, 4096);
  (void)guiJsonGetStr(req, "theme", a->cfg.theme, 16);
  (void)guiJsonGetStr(req, "crypto_mode", a->cfg.crypto_mode, 16);
  if (guiJsonGetU64(req, "pool_mib", &v) && v >= 16 && v <= 2048) {
    a->cfg.pool_mib = (uint32_t)v;
  }
  if (guiJsonGetBool(req, "enable_lz4", &b)) {
    a->cfg.enable_lz4 = b;
  }
  (void)guiConfigSave(&a->cfg, a->cfg_path);
  rOk(a->w, id, "true");
}
static void rpcPick(const char *id, const char *req, void *ud) {
  GuiApp *a = ud;
  char k[16] = "files";
  char *b = malloc(65536u);
  GuiJsonBuf jb;
  if (!b) {
    return;
  }
  (void)guiJsonGetStr(req, "kind", k, 16);
  guiJsonInit(&jb, b, 65536u);
  guiJsonRaw(&jb, "[");
  if (!strcmp(k, "dest")) {
    nfdu8char_t *o = NULL;
    if (NFD_PickFolderU8(&o, a->cfg.dest_dir) == NFD_OKAY && o) {
      guiJsonStr(&jb, o);
      NFD_FreePathU8(o);
    }
  } else {
    const nfdpathset_t *ps = NULL;
    if ((!strcmp(k, "folders") ? NFD_PickFolderMultipleU8(&ps, NULL)
                               : NFD_OpenDialogMultipleU8(&ps, NULL, 0, NULL)) == NFD_OKAY &&
        ps) {
      nfdpathsetsize_t c = 0, i;
      (void)NFD_PathSet_GetCount(ps, &c);
      if (c > 4096) {
        c = 4096;
      }
      for (i = 0; i < c; ++i) {
        nfdu8char_t *p = NULL;
        if (NFD_PathSet_GetPathU8(ps, i, &p) == NFD_OKAY && p) {
          if (i) {
            guiJsonRaw(&jb, ",");
          }
          guiJsonStr(&jb, p);
          NFD_PathSet_FreePathU8(p);
        }
      }
      NFD_PathSet_Free(ps);
    }
  }
  guiJsonRaw(&jb, "]");
  rOk(a->w, id, b);
  free(b);
}
static void rpcDisc(const char *id, const char *req, void *ud) {
  GuiApp *a = ud;
  XferPeerInfo ps[64];
  size_t c = 0, i;
  uint64_t dr = 0;
  char *b = malloc(16384u);
  GuiJsonBuf jb;
  (void)req;
  if (!b) {
    return;
  }
  (void)xferDiscoverySnapshot(a->disc, ps, 64, &c, &dr);
  guiJsonInit(&jb, b, 16384u);
  guiJsonRaw(&jb, "[");
  for (i = 0; i < c; ++i) {
    if (i) {
      guiJsonRaw(&jb, ",");
    }
    guiJsonRaw(&jb, "{\"name\":");
    guiJsonStr(&jb, ps[i].device_name);
    guiJsonRaw(&jb, ",\"ip\":");
    guiJsonStr(&jb, ps[i].ip_str);
    guiJsonRaw(&jb, ",\"port\":");
    guiJsonU64(&jb, ps[i].tcp_port);
    guiJsonRaw(&jb, "}");
  }
  guiJsonRaw(&jb, "]");
  rOk(a->w, id, b);
  free(b);
}
static bool pPort(const char *s, uint16_t *o) {
  char *e = NULL;
  unsigned long v;
  if (!s || !o || *s < '0' || *s > '9') {
    return false;
  }
  v = strtoul(s, &e, 10);
  if (!e || *e || !v || v > 65535ul) {
    return false;
  }
  *o = (uint16_t)v;
  return true;
}
static void rpcSend(const char *id, const char *req, void *ud) {
  GuiApp *a = ud;
  char t[512], p0[4096], h[128];
  const char *ps[1];
  XferConfig cfg;
  XferUriInfo ui;
  XferStatus st;
  if (!guiJsonCheckDepth(req, 8) || !guiJsonGetStr(req, "target", t, 512) ||
      !guiJsonGetStr(req, "path", p0, 4096) || !p0[0]) {
    rErr(a->w, id, -1, "Select a file and target.");
    return;
  }
  if (a->sess) {
    xferSessionDestroy(a->sess);
    a->sess = NULL;
  }
  xferConfigInitDefault(&cfg);
  cfg.role = 1;
  ps[0] = p0;
  cfg.source_paths = ps;
  cfg.source_count = 1;
  cfg.device_name = a->cfg.device_name;
  cfg.pool_bytes = (size_t)a->cfg.pool_mib * 1048576u;
  cfg.enable_lz4 = a->cfg.enable_lz4;
  cfg.event_cb = onEv;
  cfg.event_user_data = a;
  if (!strncmp(t, "xfer://v1?", 10)) {
    if (xferUriDecode(&ui, t)) {
      rErr(a->w, id, -1, "Invalid URI.");
      return;
    }
    cfg.host = ui.host;
    cfg.port = ui.port;
    cfg.pairing_mode = 2;
    cfg.expected_peer_pubkey = ui.pubkey;
    cfg.qr_psk = ui.qr_psk;
  } else {
    const char *c = strrchr(t, ':');
    if (c && strchr(t, ':') == c) {
      size_t hl = (size_t)(c - t);
      if (hl >= 128) {
        return;
      }
      memcpy(h, t, hl);
      h[hl] = '\0';
      cfg.host = h;
      if (!pPort(c + 1, &cfg.port)) {
        rErr(a->w, id, -1, "Invalid port.");
        return;
      }
    } else {
      cfg.host = t;
      cfg.port = a->cfg.tcp_port;
    }
  }
  st = xferSessionCreate(&a->sess, &cfg);
  if (!st) {
    st = xferSessionStart(a->sess);
  }
  if (st) {
    xferSessionDestroy(a->sess);
    a->sess = NULL;
    rErr(a->w, id, st, xferStatusHint(st));
    return;
  }
  rOk(a->w, id, "true");
}
static void rpcRecv(const char *id, const char *req, void *ud) {
  GuiApp *a = ud;
  XferConfig cfg;
  XferStatus st;
  uint16_t bp = 0;
  uint8_t pk[32], psk[16];
  char u[512];
  char *svg = malloc(65536u), *b = malloc(70000u);
  XferNetAddr ad[8];
  size_t ac = 0;
  const char *ip = "127.0.0.1";
  GuiJsonBuf jb;
  (void)req;
  if (!svg || !b) {
    free(svg);
    free(b);
    return;
  }
  if (a->sess) {
    xferSessionDestroy(a->sess);
    a->sess = NULL;
  }
  xferConfigInitDefault(&cfg);
  cfg.role = 2;
  cfg.dest_dir = a->cfg.dest_dir;
  cfg.port = a->cfg.tcp_port;
  cfg.device_name = a->cfg.device_name;
  cfg.pool_bytes = (size_t)a->cfg.pool_mib * 1048576u;
  cfg.enable_lz4 = a->cfg.enable_lz4;
  cfg.event_cb = onEv;
  cfg.event_user_data = a;
  st = xferSessionCreate(&a->sess, &cfg);
  if (!st) {
    st = xferSessionStart(a->sess);
  }
  if (st) {
    xferSessionDestroy(a->sess);
    a->sess = NULL;
    free(svg);
    free(b);
    rErr(a->w, id, st, xferStatusHint(st));
    return;
  }
  (void)xferSessionGetBoundPort(a->sess, &bp);
  (void)xferSessionGetLocalPairingInfo(a->sess, pk, psk);
  if (!xferNetGetLocalAddrs(ad, 8, &ac) && ac) {
    ip = ad[0].ip_str;
  }
  (void)xferDiscoverySetAnnounce(a->disc, true, bp, a->cfg.device_name);
  (void)xferUriEncode(u, 512, NULL, ip, bp, pk, psk, a->cfg.device_name);
  if (!guiQrToSvg(u, svg, 65536u)) {
    svg[0] = '\0';
  }
  guiJsonInit(&jb, b, 70000u);
  guiJsonRaw(&jb, "{\"ip\":");
  guiJsonStr(&jb, ip);
  guiJsonRaw(&jb, ",\"port\":");
  guiJsonU64(&jb, bp);
  guiJsonRaw(&jb, ",\"uri\":");
  guiJsonStr(&jb, u);
  guiJsonRaw(&jb, ",\"svg\":");
  guiJsonStr(&jb, svg);
  guiJsonRaw(&jb, "}");
  rOk(a->w, id, b);
  free(svg);
  free(b);
}
static void rpcStop(const char *id, const char *req, void *ud) {
  GuiApp *a = ud;
  (void)req;
  (void)xferDiscoverySetAnnounce(a->disc, false, 0, NULL);
  if (a->sess) {
    xferSessionDestroy(a->sess);
    a->sess = NULL;
  }
  rOk(a->w, id, "true");
}
static void rpcStats(const char *id, const char *req, void *ud) {
  GuiApp *a = ud;
  XferStats s;
  char b[512];
  GuiJsonBuf jb;
  (void)req;
  if (!a->sess || xferSessionGetStats(a->sess, &s)) {
    rOk(a->w, id, "null");
    return;
  }
  guiJsonInit(&jb, b, 512);
  guiJsonRaw(&jb, "{\"state\":");
  guiJsonStr(&jb, xferStateString(s.state));
  guiJsonRaw(&jb, ",\"disk_bytes_done\":");
  guiJsonU64(&jb, s.disk_bytes_done);
  guiJsonRaw(&jb, ",\"total_bytes\":");
  guiJsonU64(&jb, s.total_bytes);
  guiJsonRaw(&jb, ",\"files_done\":");
  guiJsonU64(&jb, s.files_done);
  guiJsonRaw(&jb, ",\"total_files\":");
  guiJsonU64(&jb, s.total_files);
  guiJsonRaw(&jb, ",\"net_bps\":");
  guiJsonU64(&jb, s.net_bps);
  guiJsonRaw(&jb, ",\"eta\":");
  guiJsonU64(&jb, s.eta_seconds);
  guiJsonRaw(&jb, "}");
  rOk(a->w, id, b);
}
static void rpcAuth(const char *id, const char *req, void *ud) {
  GuiApp *a = ud;
  bool acc = 0;
  (void)guiJsonGetBool(req, "accepted", &acc);
  if (a->sess) {
    (void)xferSessionConfirmAuth(a->sess, acc);
  }
  rOk(a->w, id, "true");
}
static void rpcPause(const char *id, const char *req, void *ud) {
  GuiApp *a = ud;
  (void)req;
  if (a->sess) {
    (void)xferSessionPause(a->sess);
  }
  rOk(a->w, id, "true");
}
static void rpcResume(const char *id, const char *req, void *ud) {
  GuiApp *a = ud;
  (void)req;
  if (a->sess) {
    (void)xferSessionResume(a->sess);
  }
  rOk(a->w, id, "true");
}
static void rpcCancel(const char *id, const char *req, void *ud) {
  GuiApp *a = ud;
  bool kp = 1;
  (void)guiJsonGetBool(req, "keep_partial", &kp);
  if (a->sess) {
    (void)xferSessionCancel(a->sess, kp);
  }
  rOk(a->w, id, "true");
}
static void rpcCopy(const char *id, const char *req, void *ud) {
  GuiApp *a = ud;
  char t[1024];
  if (guiJsonGetStr(req, "text", t, 1024)) {
    guiOsCopyClipboard(a->w, t);
  }
  rOk(a->w, id, "true");
}
void guiBridgeRegister(GuiApp *a) {
  webview_bind(a->w, "xfer_init_state", rpcInit, a);
  webview_bind(a->w, "xfer_save_config", rpcSave, a);
  webview_bind(a->w, "xfer_pick_paths", rpcPick, a);
  webview_bind(a->w, "xfer_discover_poll", rpcDisc, a);
  webview_bind(a->w, "xfer_start_send", rpcSend, a);
  webview_bind(a->w, "xfer_start_recv", rpcRecv, a);
  webview_bind(a->w, "xfer_stop_recv", rpcStop, a);
  webview_bind(a->w, "xfer_stats", rpcStats, a);
  webview_bind(a->w, "xfer_confirm_auth", rpcAuth, a);
  webview_bind(a->w, "xfer_pause", rpcPause, a);
  webview_bind(a->w, "xfer_resume", rpcResume, a);
  webview_bind(a->w, "xfer_cancel", rpcCancel, a);
  webview_bind(a->w, "xfer_copy_text", rpcCopy, a);
}
