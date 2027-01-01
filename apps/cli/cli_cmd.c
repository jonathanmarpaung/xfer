#include "cli_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct {
  volatile int sp, en;
  char sas[8];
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
  CE *c = ud;
  if (ev->type == 2) {
    memcpy(c->sas, ev->sas_code, 8);
    c->sp = 1;
  } else if (ev->type == 5) {
    c->en = 1;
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
    while (l && (out[l - 1] == '\n' || out[l - 1] == '\r')) {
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
    bool ok = cliTermReadPassphrase("Confirm passphrase: ", c2, 512) && !strcmp(out, c2);
    xferSecureZero(c2, 512);
    return ok;
  }
  return true;
}
static int runX(const CliOpts *o, XferRole role) {
  XferConfig cfg;
  XferSession *s = NULL;
  XferUriInfo ui;
  CE cs = {0, 0, {0}};
  char hb[128] = {0}, p[512] = {0};
  bool hp = 0, cn = 0, tty = cliTermIsTtyStdout();
  XferStatus st;
  XferStats ss;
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
  cfg.event_cb = onEv;
  cfg.event_user_data = &cs;
  if (role == 1) {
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
      cfg.pairing_mode = 2;
      cfg.expected_peer_pubkey = ui.pubkey;
      cfg.qr_psk = ui.qr_psk;
    } else if (o->to_addr) {
      const char *c = strrchr(o->to_addr, ':');
      if (c && strchr(o->to_addr, ':') == c) {
        size_t hl = (size_t)(c - o->to_addr);
        if (hl >= 128) {
          return 2;
        }
        memcpy(hb, o->to_addr, hl);
        cfg.host = hb;
        if (!pPort(c + 1, &cfg.port)) {
          (void)fprintf(stderr, "Error: invalid port.\n");
          return 2;
        }
      } else {
        cfg.host = o->to_addr;
      }
    } else {
      return 2;
    }
  } else {
    cfg.dest_dir = o->pos_count ? o->pos_args[0] : ".";
    cfg.host = o->bind_ip;
  }
  if (o->crypto == 2 && role == 1) {
    if (!lPass(o, true, p, 512)) {
      xferSecureZero(p, 512);
      return 2;
    }
    cfg.at_rest_passphrase = (const uint8_t *)p;
    cfg.at_rest_passphrase_len = strlen(p);
    hp = true;
  }
  st = xferSessionCreate(&s, &cfg);
  if (hp) {
    xferSecureZero(p, 512);
  }
  if (st || ((st = xferSessionStart(s)) != 0)) {
    (void)fprintf(stderr, "Error: %s (%s)\n", xferStatusString(st), xferStatusHint(st));
    xferSessionDestroy(s);
    return cliMapExitCode(st);
  }
  if (role == 2 && !o->quiet) {
    uint16_t bp = 0;
    uint8_t pk[32], psk[16];
    XferNetAddr ad[8];
    size_t ac = 0;
    const char *ip = "127.0.0.1";
    (void)xferSessionGetBoundPort(s, &bp);
    if (!xferNetGetLocalAddrs(ad, 8, &ac) && ac) {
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
      char u[512];
      printf("Listening on %s:%u (dest: %s)\n", ip, (unsigned)bp, cfg.dest_dir);
      if (!xferUriEncode(u, 512, NULL, ip, bp, pk, psk, "XFER")) {
        if (o->show_qr) {
          cliPrintQr(u, o->ascii_qr);
        }
        printf("URI: %s\n", u);
      }
    }
    (void)fflush(stdout);
  }
  while (!cs.en) {
    if (cliTermSigCount() > 0 && !cn) {
      cn = true;
      (void)xferSessionCancel(s, true);
    }
    if (cs.sp) {
      cs.sp = 0;
      if (o->yes_sas) {
        (void)xferSessionConfirmAuth(s, true);
      } else {
        char ln[32];
        printf("\nVerify SAS: %.3s %.3s — accept? [y/N]: ", cs.sas, cs.sas + 3);
        (void)fflush(stdout);
        while (!cs.en && !cliTermSigCount()) {
          if (cliTermPollLine(ln, 32, 100)) {
            (void)xferSessionConfirmAuth(s, ln[0] == 'y' || ln[0] == 'Y');
            break;
          }
        }
      }
    }
    (void)xferSessionGetStats(s, &ss);
    if (!o->quiet) {
      cliPrintProgress(&ss, o->json_out, tty);
    }
    cliTermSleepMs(100);
  }
  (void)xferSessionGetStats(s, &ss);
  if (!o->quiet && tty && !o->json_out) {
    printf("\n");
  }
  if (!o->quiet && !o->json_out) {
    char ts[32];
    cliFormatBytes(ts, 32, ss.disk_bytes_done);
    printf("Result: %s | %s | %u files | %llu ms\n", xferStateString(ss.state), ts, ss.files_done,
           (unsigned long long)ss.elapsed_ms);
  }
  st = ss.state == 7 ? XFER_OK : ss.last_error;
  xferSessionDestroy(s);
  return cliMapExitCode(st);
}
static int runD(const CliOpts *o) {
  XferDiscoveryConfig dc;
  XferDiscovery *d = NULL;
  uint32_t w = 0;
  xferDiscoveryConfigInit(&dc);
  if (xferDiscoveryCreate(&d, &dc) || xferDiscoveryStart(d)) {
    xferDiscoveryDestroy(d);
    return 3;
  }
  while (!cliTermSigCount() && (o->watch || w < o->discover_timeout_sec * 1000u)) {
    XferPeerInfo ps[64];
    size_t cnt = 0, i;
    uint64_t dr = 0;
    cliTermSleepMs(500);
    w += 500;
    (void)xferDiscoverySnapshot(d, ps, 64, &cnt, &dr);
    if (o->watch || w >= o->discover_timeout_sec * 1000u) {
      if (o->json_out) {
        printf("{\"peers\":[");
        for (i = 0; i < cnt; ++i) {
          char nm[140];
          cliSanitizePrint(nm, 140, ps[i].device_name);
          printf("%s{\"name\":", i ? "," : "");
          pJStr(nm);
          printf(",\"ip\":");
          pJStr(ps[i].ip_str);
          printf(",\"port\":%u}", (unsigned)ps[i].tcp_port);
        }
        printf("],\"dropped\":%llu}\n", (unsigned long long)dr);
      } else {
        for (i = 0; i < cnt; ++i) {
          char nm[140];
          cliSanitizePrint(nm, 140, ps[i].device_name);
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
    uint32_t a = 0, b = 0, c = 0;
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
    return runX(o, 1);
  }
  if (o->cmd == CLI_CMD_RECV) {
    return runX(o, 2);
  }
  if (o->cmd == CLI_CMD_DISCOVER) {
    return runD(o);
  }
  if (o->cmd == CLI_CMD_ENCRYPT || o->cmd == CLI_CMD_DECRYPT) {
    char p[512] = {0};
    XferStatus st;
    if (o->pos_count != 2) {
      return 2;
    }
    if (!lPass(o, o->cmd == CLI_CMD_ENCRYPT, p, 512)) {
      xferSecureZero(p, 512);
      return 2;
    }
    st = xferVaultRun(o->cmd == CLI_CMD_ENCRYPT ? 1 : 2, o->pos_args[0], o->pos_args[1],
                      (const uint8_t *)p, strlen(p), NULL);
    xferSecureZero(p, 512);
    return cliMapExitCode(st);
  }
  return 2;
}
