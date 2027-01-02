#include "cli_internal.h"

#include <stdio.h>
#include <string.h>

static bool pSz(const char *s, uint64_t *o) {
  uint64_t v = 0u, m = 1u;
  size_t i = 0u, l = s ? strlen(s) : 0u;
  if (!l) {
    return false;
  }
  while (i < l && s[i] >= '0' && s[i] <= '9') {
    uint64_t d = (uint64_t)(s[i] - '0');
    if (v > (UINT64_MAX - d) / 10u) {
      return false;
    }
    v = v * 10u + d;
    i++;
  }
  if (!i) {
    return false;
  }
  if (i < l) {
    char u = s[i];
    if (i + 1u != l) {
      return false;
    }
    if (u == 'K' || u == 'k') {
      m = 1024u;
    } else if (u == 'M' || u == 'm') {
      m = 1048576u;
    } else if (u == 'G' || u == 'g') {
      m = 1073741824u;
    } else {
      return false;
    }
  }
  if (v > UINT64_MAX / m) {
    return false;
  }
  *o = v * m;
  return true;
}

void cliPrintHelp(void) {
  printf("XFER - High-speed, bounded-memory, encrypted LAN file transfer\n\n"
         "Usage: xfer-cli <send|recv|discover|encrypt|decrypt|version> [options] [args...]\n\n"
         "Options:\n"
         "  --to HOST[:PORT]               Receiver address (IPv4, hostname, or [IPv6]:PORT)\n"
         "  --uri URI                      Mutual-auth pairing URI (xfer://v1?...)\n"
         "  --port P                       TCP port (default: 47911; 0 for ephemeral on recv)\n"
         "  --bind IP                      Local bind address on recv\n"
         "  --qr, --ascii                  Print pairing QR code (Unicode or ASCII)\n"
         "  --crypto MODE                  transit (default), at-rest (.xferenc), or none\n"
         "  --passphrase-file FILE         Read passphrase from file or '-' (stdin)\n"
         "  --aead-only                    Skip per-slab XXH3-64 when AEAD encryption is active\n"
         "  --fast-tcp                     Skip XXH3-64 (requires --crypto none --no-lz4)\n"
         "  --bbr                          Enable TCP BBR congestion control (Linux)\n"
         "  --no-async-finalize            Disable background receiver fsync/rename thread\n"
         "  --rate SIZE                    Outbound rate limit in bytes/sec (e.g. 50M)\n"
         "  --slab SIZE                    Slab size (power of 2, 256K..16M; default: 4M)\n"
         "  --pool SIZE                    RAM pool budget (>= 1M; default: 128M)\n"
         "  --channels 1..8                Max parallel data channels\n"
         "  --no-lz4, --no-resume          Disable adaptive LZ4 or resume checkpoints\n"
         "  --conflict POLICY              rename (default), overwrite, skip, or ask\n"
         "  --on-error fail|skip           Behavior on source read error\n"
         "  --yes-sas                      Auto-accept 6-digit SAS code\n"
         "  --timeout SEC, --watch         Discovery duration or continuous watch\n"
         "  --json, --quiet                Machine-readable JSON or quiet mode\n\n"
         "Examples:\n"
         "  xfer-cli recv ./incoming --qr --conflict ask\n"
         "  xfer-cli send ./project --to 192.168.137.1 --aead-only\n"
         "  xfer-cli send ./secrets --to 10.42.0.1 --crypto at-rest\n"
         "  xfer-cli encrypt ./backup.zip ./backup.zip.xferenc\n"
         "  xfer-cli discover --timeout 3\n");
}

int cliParseArgs(CliOpts *o, int argc, char **argv) {
  int i;
  bool po = false, saw_fast = false, saw_aead = false;
  memset(o, 0, sizeof(*o));
  o->port = XFER_DEFAULT_TCP_PORT;
  o->crypto = XFER_CRYPTO_TRANSIT;
  o->pair = XFER_PAIR_SAS;
  o->integrity = XFER_INTEGRITY_FULL_XXH3;
  o->slab_size = XFER_SLAB_DEFAULT_BYTES;
  o->pool_bytes = XFER_POOL_DEFAULT_BYTES;
  o->discover_timeout_sec = 3u;
  o->enable_lz4 = true;
  o->enable_resume = true;
  o->enable_bbr = false;
  o->enable_async_finalize = true;

  if (argc < 2) {
    o->cmd = CLI_CMD_HELP;
    return 0;
  }
  if (!strcmp(argv[1], "send")) {
    o->cmd = CLI_CMD_SEND;
  } else if (!strcmp(argv[1], "recv")) {
    o->cmd = CLI_CMD_RECV;
  } else if (!strcmp(argv[1], "discover")) {
    o->cmd = CLI_CMD_DISCOVER;
  } else if (!strcmp(argv[1], "encrypt")) {
    o->cmd = CLI_CMD_ENCRYPT;
  } else if (!strcmp(argv[1], "decrypt")) {
    o->cmd = CLI_CMD_DECRYPT;
  } else if (!strcmp(argv[1], "version") || !strcmp(argv[1], "--version")) {
    o->cmd = CLI_CMD_VERSION;
  } else if (!strcmp(argv[1], "help") || !strcmp(argv[1], "--help") || !strcmp(argv[1], "-h")) {
    o->cmd = CLI_CMD_HELP;
  } else {
    (void)fprintf(stderr, "Error: unknown command '%s'.\n", argv[1]);
    return 2;
  }

  for (i = 2; i < argc; ++i) {
    const char *a = argv[i], *val = NULL;
    char k[64];
    if (!po && !strcmp(a, "--")) {
      po = true;
      continue;
    }
    if (!po && a[0] == '-' && a[1]) {
      const char *eq = strchr(a, '=');
      size_t kl = eq ? (size_t)(eq - a) : strlen(a);
      if (kl >= sizeof(k)) {
        return 2;
      }
      memcpy(k, a, kl);
      k[kl] = '\0';
      if (eq) {
        val = eq + 1;
      }

      if (!strcmp(k, "--help") || !strcmp(k, "-h")) {
        o->cmd = CLI_CMD_HELP;
        return 0;
      } else if (!strcmp(k, "--qr")) {
        o->show_qr = true;
      } else if (!strcmp(k, "--ascii")) {
        o->ascii_qr = true;
      } else if (!strcmp(k, "--yes-sas")) {
        o->yes_sas = true;
      } else if (!strcmp(k, "--no-lz4")) {
        o->enable_lz4 = false;
      } else if (!strcmp(k, "--no-resume")) {
        o->enable_resume = false;
      } else if (!strcmp(k, "--bbr")) {
        o->enable_bbr = true;
      } else if (!strcmp(k, "--no-async-finalize")) {
        o->enable_async_finalize = false;
      } else if (!strcmp(k, "--fast-tcp")) {
        saw_fast = true;
        o->integrity = XFER_INTEGRITY_FAST_TCP_ONLY;
      } else if (!strcmp(k, "--aead-only")) {
        saw_aead = true;
        o->integrity = XFER_INTEGRITY_AEAD_ONLY;
      } else if (!strcmp(k, "--json")) {
        o->json_out = true;
      } else if (!strcmp(k, "--quiet")) {
        o->quiet = true;
      } else if (!strcmp(k, "--watch")) {
        o->watch = true;
      } else if (!strcmp(k, "--passphrase")) {
        (void)fprintf(stderr, "Error: --passphrase is disabled for security.\n");
        return 2;
      } else {
        uint64_t num = 0u;
        if (!val) {
          if (i + 1 >= argc) {
            return 2;
          }
          val = argv[++i];
        }
        if (!strcmp(k, "--to")) {
          o->to_addr = val;
        } else if (!strcmp(k, "--uri")) {
          o->uri = val;
          o->pair = XFER_PAIR_QR;
        } else if (!strcmp(k, "--bind")) {
          o->bind_ip = val;
        } else if (!strcmp(k, "--passphrase-file")) {
          o->pass_file = val;
        } else if (!strcmp(k, "--port")) {
          if (!pSz(val, &num) || num > 65535u) {
            return 2;
          }
          o->port = (uint16_t)num;
        } else if (!strcmp(k, "--slab")) {
          if (!pSz(val, &num) || !num || (num & (num - 1u)) || num < XFER_SLAB_MIN_BYTES ||
              num > XFER_SLAB_MAX_BYTES) {
            return 2;
          }
          o->slab_size = (uint32_t)num;
        } else if (!strcmp(k, "--pool")) {
          if (!pSz(val, &num) || num < 1048576u) {
            return 2;
          }
          o->pool_bytes = (size_t)num;
        } else if (!strcmp(k, "--channels")) {
          if (!pSz(val, &num) || num < 1u || num > 8u) {
            return 2;
          }
          o->channels = (uint16_t)num;
        } else if (!strcmp(k, "--rate")) {
          if (!pSz(val, &num)) {
            return 2;
          }
          o->rate_bps = num;
        } else if (!strcmp(k, "--timeout")) {
          if (!pSz(val, &num) || num > 3600u) {
            return 2;
          }
          o->discover_timeout_sec = (uint32_t)num;
        } else if (!strcmp(k, "--crypto")) {
          if (!strcmp(val, "transit")) {
            o->crypto = XFER_CRYPTO_TRANSIT;
          } else if (!strcmp(val, "at-rest")) {
            o->crypto = XFER_CRYPTO_AT_REST;
          } else if (!strcmp(val, "none")) {
            o->crypto = XFER_CRYPTO_NONE;
          } else {
            return 2;
          }
        } else if (!strcmp(k, "--conflict")) {
          if (!strcmp(val, "rename")) {
            o->conflict = XFER_CONFLICT_AUTO_RENAME;
          } else if (!strcmp(val, "overwrite")) {
            o->conflict = XFER_CONFLICT_OVERWRITE;
          } else if (!strcmp(val, "skip")) {
            o->conflict = XFER_CONFLICT_SKIP;
          } else if (!strcmp(val, "ask")) {
            o->conflict = XFER_CONFLICT_ASK;
          } else {
            return 2;
          }
        } else if (!strcmp(k, "--on-error")) {
          if (!strcmp(val, "fail")) {
            o->err_policy = XFER_ON_ERR_FAIL_FAST;
          } else if (!strcmp(val, "skip")) {
            o->err_policy = XFER_ON_ERR_SKIP_AND_REPORT;
          } else {
            return 2;
          }
        } else {
          return 2;
        }
      }
    } else {
      if (o->pos_count >= 64u) {
        return 2;
      }
      o->pos_args[o->pos_count++] = a;
    }
  }

  if (saw_fast && saw_aead) {
    (void)fprintf(stderr, "Error: --fast-tcp and --aead-only are mutually exclusive.\n");
    return 2;
  }
  if (o->integrity == XFER_INTEGRITY_FAST_TCP_ONLY &&
      (o->crypto != XFER_CRYPTO_NONE || o->enable_lz4)) {
    (void)fprintf(stderr, "Error: --fast-tcp requires --crypto none and --no-lz4.\n");
    return 2;
  }
  if (o->integrity == XFER_INTEGRITY_AEAD_ONLY && o->crypto == XFER_CRYPTO_NONE) {
    (void)fprintf(stderr,
                  "Error: --aead-only requires encryption (--crypto transit or at-rest).\n");
    return 2;
  }
  return 0;
}
