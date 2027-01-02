#include "cli_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(__STDC_NO_ATOMICS__)
#include <stdatomic.h>
typedef _Atomic int CliFlag;
static int flagLoad(const CliFlag *f) {
  return atomic_load_explicit(f, memory_order_acquire);
}
static void flagStore(CliFlag *f, int v) {
  atomic_store_explicit(f, v, memory_order_release);
}
#else
typedef volatile int CliFlag;
static int flagLoad(const CliFlag *f) {
  return *f;
}
static void flagStore(CliFlag *f, int v) {
  *f = v;
}
#endif

typedef struct {
  CliFlag sp;
  CliFlag cp;
  CliFlag en;
  uint32_t cfid;
  char sas[8];
  char cpath[512];
} CE;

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

static bool pHostPort(const char *in, char *ho, size_t hc, uint16_t *po) {
  size_t len;
  const char *c;
  if (!in || !in[0] || !ho || hc < 2u || !po) {
    return false;
  }
  len = strlen(in);
  if (in[0] == '[') {
    const char *rb = strchr(in, ']');
    size_t hl;
    if (!rb || rb == in + 1) {
      return false;
    }
    hl = (size_t)(rb - (in + 1));
    if (hl >= hc) {
      return false;
    }
    memcpy(ho, in + 1, hl);
    ho[hl] = '\0';
    if (rb[1] == '\0') {
      return true;
    }
    if (rb[1] != ':') {
      return false;
    }
    return pPort(rb + 2, po);
  }
  c = strrchr(in, ':');
  if (c && strchr(in, ':') == c) {
    size_t hl = (size_t)(c - in);
    if (!hl || hl >= hc) {
      return false;
    }
    memcpy(ho, in, hl);
    ho[hl] = '\0';
    return pPort(c + 1, po);
  }
  if (len >= hc) {
    return false;
  }
  memcpy(ho, in, len + 1u);
  return true;
}

static void pJStr(const char *s) {
  const uint8_t *p = (const uint8_t *)s;
  putchar('"');
  if (p) {
    while (*p) {
      uint8_t c = *p++;
      if (c == '"' || c == '\\') {
        putchar('\\');
        putchar((int)c);
      } else if (c <= 0x1Fu || c == 0x7Fu) {
        printf("\\u%04x", (unsigned)c);
      } else {
        putchar((int)c);
      }
    }
  }
  putchar('"');
}

static void onEv(const XferEvent *ev, void *ud) {
  CE *c = (CE *)ud;
  if (ev->type == XFER_EVT_AUTH_SAS_READY) {
    memcpy(c->sas, ev->sas_code, sizeof(c->sas));
    flagStore(&c->sp, 1);
  } else if (ev->type == XFER_EVT_CONFLICT_PROMPT) {
    c->cfid = ev->file_id;
    memcpy(c->cpath, ev->path_utf8, sizeof(c->cpath));
    c->cpath[sizeof(c->cpath) - 1u] = '\0';
    flagStore(&c->cp, 1);
  } else if (ev->type == XFER_EVT_SESSION_ENDED) {
    flagStore(&c->en, 1);
  }
}

static bool lPass(const CliOpts *o, bool cf, char *out, size_t c) {
  if (o->pass_file) {
    FILE *f = !strcmp(o->pass_file, "-") ? stdin : fopen(o->pass_file, "rb");
    size_t l;
    if (!f) {
      return false;
    }
    if (!fgets(out, (int)c, f)) {
      if (f != stdin) {
        (void)fclose(f);
      }
      return false;
    }
    if (f != stdin) {
      (void)fclose(f);
    }
    l = strlen(out);
    while (l && (out[l - 1u] == '\n' || out[l - 1u] == '\r')) {
      out[--l] = '\0';
    }
    return true;
  }
  {
    const char *e = getenv("XFER_PASSPHRASE");
    if (e) {
      (void)fprintf(stderr, "Warning: reading passphrase from XFER_PASSPHRASE.\n");
      (void)snprintf(out, c, "%s", e);
      return true;
    }
  }
  if (!cliTermReadPassphrase("Passphrase: ", out, c)) {
    return false;
  }
  if (cf) {
    char c2[512];
    bool ok = cliTermReadPassphrase("Confirm passphrase: ", c2, sizeof(c2)) && !strcmp(out, c2);
    xferSecureZero(c2, sizeof(c2));
    return ok;
  }
  return true;
}

static int runX(const CliOpts *o, XferRole role) {
  XferConfig cfg;
  XferSession *s = NULL;
  XferUriInfo ui;
  CE cs;
  char hb[128] = {0}, p[512] = {0};
  bool hp = false, cn = false, tty = cliTermIsTtyStdout();
  FILE *pf = o->json_out ? stderr : stdout;
  XferStatus st;
  XferStats ss;

  memset(&cs, 0, sizeof(cs));
  xferConfigInitDefault(&cfg);
  cfg.role = role;
  cfg.port = o->port;
  cfg.slab_size = o->slab_size;
  cfg.pool_bytes = o->pool_bytes;
  cfg.max_channels = o->channels;
  cfg.rate_limit_bps = o->rate_bps;
  cfg.crypto_mode = o->crypto;
  cfg.pairing_mode = o->pair;
  cfg.conflict_policy = o->conflict;
  cfg.integrity_mode = o->integrity;
  cfg.error_policy = o->err_policy;
  cfg.enable_lz4 = o->enable_lz4;
  cfg.enable_resume = o->enable_resume;
  cfg.enable_bbr = o->enable_bbr;
  cfg.enable_async_finalize = o->enable_async_finalize;
  cfg.event_cb = onEv;
  cfg.event_user_data = &cs;

  if (role == XFER_ROLE_SENDER) {
    if (!o->pos_count) {
      return 2;
    }
    cfg.source_paths = o->pos_args;
    cfg.source_count = o->pos_count;
    if (o->uri) {
      if (xferUriDecode(&ui, o->uri) != XFER_OK) {
        return 2;
      }
      cfg.host = ui.host;
      cfg.port = ui.port;
      cfg.pairing_mode = XFER_PAIR_QR;
      cfg.expected_peer_pubkey = ui.pubkey;
      cfg.qr_psk = ui.qr_psk;
    } else if (o->to_addr) {
      if (!pHostPort(o->to_addr, hb, sizeof(hb), &cfg.port)) {
        (void)fprintf(stderr, "Error: invalid host or port.\n");
        return 2;
      }
      cfg.host = hb;
    } else {
      return 2;
    }
  } else {
    cfg.dest_dir = o->pos_count ? o->pos_args[0] : ".";
    cfg.host = o->bind_ip;
  }

  if (o->crypto == XFER_CRYPTO_AT_REST && role == XFER_ROLE_SENDER) {
    if (!lPass(o, true, p, sizeof(p)) || p[0] == '\0') {
      xferSecureZero(p, sizeof(p));
      (void)fprintf(stderr, "Error: passphrase required for --crypto at-rest.\n");
      return 2;
    }
    cfg.at_rest_passphrase = (const uint8_t *)p;
    cfg.at_rest_passphrase_len = strlen(p);
    hp = true;
  }

  st = xferSessionCreate(&s, &cfg);
  if (hp) {
    xferSecureZero(p, sizeof(p));
  }
  if (st != XFER_OK || ((st = xferSessionStart(s)) != XFER_OK)) {
    (void)fprintf(stderr, "Error: %s (%s)\n", xferStatusString(st), xferStatusHint(st));
    xferSessionDestroy(s);
    return cliMapExitCode(st);
  }

  if (role == XFER_ROLE_RECEIVER && !o->quiet) {
    uint16_t bp = 0u;
    uint8_t pk[32], psk[16];
    XferNetAddr ad[8];
    size_t ac = 0u;
    const char *ip = "127.0.0.1";
    (void)xferSessionGetBoundPort(s, &bp);
    if (xferNetGetLocalAddrs(ad, 8u, &ac) == XFER_OK && ac > 0u) {
      ip = ad[0].ip_str;
    }
    if (o->bind_ip) {
      ip = o->bind_ip;
    }
    (void)xferSessionGetLocalPairingInfo(s, pk, psk);
    if (o->json_out) {
      printf("{\"listening\":true,\"ip\":");
      pJStr(ip);
      printf(",\"port\":%u}\n", (unsigned)bp);
    } else {
      char u[513];
      printf("Listening on %s:%u (dest: %s)\n", ip, (unsigned)bp, cfg.dest_dir);
      if (xferUriEncode(u, sizeof(u), NULL, ip, bp, pk, psk, "XFER") == XFER_OK) {
        if (o->show_qr) {
          cliPrintQr(u, o->ascii_qr);
        }
        printf("URI: %s\n", u);
      }
    }
    xferSecureZero(psk, sizeof(psk));
    (void)fflush(stdout);
  }

  while (!flagLoad(&cs.en)) {
    if (cliTermSigCount() > 0 && !cn) {
      cn = true;
      (void)xferSessionCancel(s, true);
    }
    if (flagLoad(&cs.sp)) {
      flagStore(&cs.sp, 0);
      if (o->yes_sas) {
        (void)xferSessionConfirmAuth(s, true);
      } else {
        char ln[32];
        bool accepted = false;
        (void)fprintf(pf, "\nVerify SAS: %.3s %.3s — accept? [y/N]: ", cs.sas, cs.sas + 3);
        (void)fflush(pf);
        while (!flagLoad(&cs.en) && !cliTermSigCount()) {
          if (cliTermPollLine(ln, sizeof(ln), 100u)) {
            accepted = (ln[0] == 'y' || ln[0] == 'Y');
            break;
          }
          if (feof(stdin) || ferror(stdin)) {
            break;
          }
        }
        if (!flagLoad(&cs.en)) {
          (void)xferSessionConfirmAuth(s, accepted);
        }
      }
    }
    if (flagLoad(&cs.cp)) {
      uint32_t fid = cs.cfid;
      char safe[512], ln[32];
      XferConflictPolicy dec = XFER_CONFLICT_SKIP;
      cliSanitizePrint(safe, sizeof(safe), cs.cpath);
      flagStore(&cs.cp, 0);
      (void)fprintf(pf, "\nConflict: \"%s\" exists — [r]ename / [o]verwrite / [S]kip: ", safe);
      (void)fflush(pf);
      while (!flagLoad(&cs.en) && !cliTermSigCount()) {
        if (cliTermPollLine(ln, sizeof(ln), 100u)) {
          if (ln[0] == 'r' || ln[0] == 'R') {
            dec = XFER_CONFLICT_AUTO_RENAME;
          } else if (ln[0] == 'o' || ln[0] == 'O') {
            dec = XFER_CONFLICT_OVERWRITE;
          }
          break;
        }
        if (feof(stdin) || ferror(stdin)) {
          break;
        }
      }
      if (!flagLoad(&cs.en)) {
        (void)xferSessionResolveConflict(s, fid, dec);
      }
    }
    (void)xferSessionGetStats(s, &ss);
    if (!o->quiet) {
      cliPrintProgress(&ss, o->json_out, tty);
    }
    cliTermSleepMs(20u);
  }

  (void)xferSessionGetStats(s, &ss);
  if (!o->quiet && tty && !o->json_out) {
    printf("\n");
  }
  if (!o->quiet && !o->json_out) {
    char ts[32];
    cliFormatBytes(ts, sizeof(ts), ss.disk_bytes_done);
    printf("Result: %s | %s | %u files (%u skipped) | %llu ms\n", xferStateString(ss.state), ts,
           ss.files_done, ss.files_skipped, (unsigned long long)ss.elapsed_ms);
  }
  st = (ss.state == XFER_STATE_COMPLETED) ? XFER_OK : ss.last_error;
  xferSessionDestroy(s);
  return cliMapExitCode(st);
}

static int runD(const CliOpts *o) {
  XferDiscoveryConfig dc;
  XferDiscovery *d = NULL;
  uint32_t w = 0u;
  xferDiscoveryConfigInit(&dc);
  if (xferDiscoveryCreate(&d, &dc) != XFER_OK || xferDiscoveryStart(d) != XFER_OK) {
    xferDiscoveryDestroy(d);
    return 3;
  }
  while (!cliTermSigCount() && (o->watch || w < o->discover_timeout_sec * 1000u)) {
    XferPeerInfo ps[64];
    size_t cnt = 0u, i;
    uint64_t dr = 0u;
    cliTermSleepMs(500u);
    w += 500u;
    (void)xferDiscoverySnapshot(d, ps, 64u, &cnt, &dr);
    if (o->watch || w >= o->discover_timeout_sec * 1000u) {
      if (o->json_out) {
        printf("{\"peers\":[");
        for (i = 0u; i < cnt; ++i) {
          char nm[140];
          cliSanitizePrint(nm, sizeof(nm), ps[i].device_name);
          printf("%s{\"name\":", i ? "," : "");
          pJStr(nm);
          printf(",\"ip\":");
          pJStr(ps[i].ip_str);
          printf(",\"port\":%u}", (unsigned)ps[i].tcp_port);
        }
        printf("],\"dropped\":%llu}\n", (unsigned long long)dr);
      } else {
        for (i = 0u; i < cnt; ++i) {
          char nm[140];
          cliSanitizePrint(nm, sizeof(nm), ps[i].device_name);
          printf("%-24s %s:%u\n", nm, ps[i].ip_str, (unsigned)ps[i].tcp_port);
        }
        if (!cnt) {
          printf("No nearby XFER devices found.\n");
        }
      }
      (void)fflush(stdout);
    }
  }
  xferDiscoveryDestroy(d);
  return 0;
}

int cliRunCommand(const CliOpts *o) {
  if (o->cmd == CLI_CMD_HELP) {
    cliPrintHelp();
    return 0;
  }
  if (o->cmd == CLI_CMD_VERSION) {
    uint32_t a = 0u, b = 0u, c = 0u;
    xferVersionGet(&a, &b, &c);
    if (o->json_out) {
      printf("{\"version\":\"%u.%u.%u\",\"protocol\":\"%u.%u\",\"lz4\":%d,\"crypto\":%d}\n", a, b,
             c, XFER_PROTO_MAJOR, XFER_PROTO_MINOR, XFER_HAS_LZ4, XFER_HAS_CRYPTO);
    } else {
      printf("xfer %u.%u.%u (protocol %u.%u, lz4=%d, crypto=%d)\n", a, b, c, XFER_PROTO_MAJOR,
             XFER_PROTO_MINOR, XFER_HAS_LZ4, XFER_HAS_CRYPTO);
    }
    return 0;
  }
  if (o->cmd == CLI_CMD_SEND) {
    return runX(o, XFER_ROLE_SENDER);
  }
  if (o->cmd == CLI_CMD_RECV) {
    return runX(o, XFER_ROLE_RECEIVER);
  }
  if (o->cmd == CLI_CMD_DISCOVER) {
    return runD(o);
  }
  if (o->cmd == CLI_CMD_ENCRYPT || o->cmd == CLI_CMD_DECRYPT) {
    char p[512] = {0};
    XferStatus st;
    if (o->pos_count != 2u) {
      return 2;
    }
    if (!lPass(o, o->cmd == CLI_CMD_ENCRYPT, p, sizeof(p))) {
      xferSecureZero(p, sizeof(p));
      return 2;
    }
    st = xferVaultRun(o->cmd == CLI_CMD_ENCRYPT ? XFER_VAULT_ENCRYPT : XFER_VAULT_DECRYPT,
                      o->pos_args[0], o->pos_args[1], (const uint8_t *)p, strlen(p), NULL);
    xferSecureZero(p, sizeof(p));
    return cliMapExitCode(st);
  }
  return 2;
}
