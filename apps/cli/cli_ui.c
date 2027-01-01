#include "cli_internal.h"

#include <qrcodegen.h>
#include <stdio.h>
void cliSanitizePrint(char *o, size_t c, const char *in) {
  size_t i = 0, k = 0;
  if (!o || !c) {
    return;
  }
  if (!in) {
    o[0] = '\0';
    return;
  }
  while (in[i] && k + 1 < c) {
    uint8_t ch = (uint8_t)in[i++];
    o[k++] = (ch <= 0x1Fu || ch == 0x7Fu || (ch >= 0x80u && ch <= 0x9Fu)) ? '?' : (char)ch;
  }
  o[k] = '\0';
}
void cliFormatBytes(char *o, size_t c, uint64_t b) {
  const char *u = "B";
  double v = (double)b;
  if (v >= 1073741824.0) {
    v /= 1073741824.0;
    u = "GiB";
  } else if (v >= 1048576.0) {
    v /= 1048576.0;
    u = "MiB";
  } else if (v >= 1024.0) {
    v /= 1024.0;
    u = "KiB";
  }
  (void)snprintf(o, c, "%.2f %s", v, u);
}
void cliPrintQr(const char *t, bool asc) {
  uint8_t qr[qrcodegen_BUFFER_LEN_MAX], tmp[qrcodegen_BUFFER_LEN_MAX];
  int sz, y, x;
  if (!qrcodegen_encodeText(t, tmp, qr, qrcodegen_Ecc_LOW, qrcodegen_VERSION_MIN,
                            qrcodegen_VERSION_MAX, qrcodegen_Mask_AUTO, true)) {
    return;
  }
  sz = qrcodegen_getSize(qr);
  if (asc) {
    for (y = -2; y < sz + 2; ++y) {
      for (x = -2; x < sz + 2; ++x) {
        fputs(qrcodegen_getModule(qr, x, y) ? "##" : "  ", stdout);
      }
      fputc('\n', stdout);
    }
  } else {
    for (y = -2; y < sz + 2; y += 2) {
      for (x = -2; x < sz + 2; ++x) {
        bool tp = qrcodegen_getModule(qr, x, y),
             bt = (y + 1 < sz + 2) && qrcodegen_getModule(qr, x, y + 1);
        fputs(tp && bt ? "\xE2\x96\x88" : (tp ? "\xE2\x96\x80" : (bt ? "\xE2\x96\x84" : " ")),
              stdout);
      }
      fputc('\n', stdout);
    }
  }
}
void cliPrintProgress(const XferStats *s, bool jm, bool tty) {
  char ds[32], ts[32], ss[32];
  double pct = s->total_bytes ? (double)s->disk_bytes_done * 100.0 / (double)s->total_bytes : 0.0;
  if (jm) {
    printf("{\"state\":\"%s\",\"bytes_done\":%llu,\"total_bytes\":%llu,\"files_done\":%u,\"total_"
           "files\":%u,\"net_bps\":%llu}\n",
           xferStateString(s->state), (unsigned long long)s->disk_bytes_done,
           (unsigned long long)s->total_bytes, s->files_done, s->total_files,
           (unsigned long long)s->net_bps);
    (void)fflush(stdout);
    return;
  }
  if (!tty) {
    return;
  }
  cliFormatBytes(ds, 32, s->disk_bytes_done);
  cliFormatBytes(ts, 32, s->total_bytes);
  cliFormatBytes(ss, 32, s->net_bps);
  printf("\r[%5.1f%%] %s / %s | %u/%u files | %s/s | %s   ", pct, ds, ts, s->files_done,
         s->total_files, ss, xferStateString(s->state));
  (void)fflush(stdout);
}
int cliMapExitCode(XferStatus st) {
  if (!st) {
    return 0;
  }
  if (st == XFER_ERR_CANCELLED) {
    return 130;
  }
  if (st == XFER_ERR_INVALID_ARG) {
    return 2;
  }
  if (st <= -300 && st > -400) {
    return 3;
  }
  if (st <= -400 && st > -500) {
    return 4;
  }
  return ((st <= -200 && st > -300) || st == XFER_ERR_PROTO_CHECKSUM) ? 5 : 1;
}
