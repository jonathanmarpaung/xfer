#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <direct.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <time.h>
#endif

#include "xfer/xfer.h"

static uint64_t g_s[4] = {0x9E3779B97F4A7C15ULL, 0xBF58476D1CE4E5B9ULL, 0x94D049BB133111EBULL,
                          0xD6E8FEB86659FD93ULL};

static uint64_t rotl64(uint64_t x, int k) {
  return (x << k) | (x >> (64 - k));
}

static uint64_t xNext(void) {
  uint64_t r = rotl64(g_s[1] * 5u, 7) * 9u;
  uint64_t t = g_s[1] << 17;
  g_s[2] ^= g_s[0];
  g_s[3] ^= g_s[1];
  g_s[1] ^= g_s[2];
  g_s[0] ^= g_s[3];
  g_s[2] ^= t;
  g_s[3] = rotl64(g_s[3], 45);
  return r;
}

static void mkDir1(const char *p) {
#if defined(_WIN32)
  (void)_mkdir(p);
#else
  (void)mkdir(p, 0755);
#endif
}

static void sleepMs(unsigned ms) {
#if defined(_WIN32)
  Sleep(ms);
#else
  struct timespec ts;
  ts.tv_sec = (time_t)(ms / 1000u);
  ts.tv_nsec = (long)((ms % 1000u) * 1000000u);
  (void)nanosleep(&ts, NULL);
#endif
}

static int genF(const char *p, uint64_t bytes) {
  FILE *f = fopen(p, "wb");
  uint8_t *b = (uint8_t *)malloc(1048576u);
  uint64_t rem = bytes;
  if (!f || !b) {
    free(b);
    if (f) {
      (void)fclose(f);
    }
    return 1;
  }
  while (rem) {
    size_t n = rem > 1048576u ? 1048576u : (size_t)rem;
    size_t i;
    for (i = 0u; i + 8u <= n; i += 8u) {
      uint64_t v = xNext();
      memcpy(b + i, &v, 8u);
    }
    while (i < n) {
      b[i++] = (uint8_t)xNext();
    }
    if (fwrite(b, 1u, n, f) != n) {
      free(b);
      (void)fclose(f);
      return 1;
    }
    rem -= n;
  }
  (void)fflush(f);
#if !defined(_WIN32)
  (void)posix_fadvise(fileno(f), 0, 0, POSIX_FADV_DONTNEED);
#endif
  (void)fclose(f);
  free(b);
  return 0;
}

static int genTree(const char *dir, uint32_t count, uint32_t kib) {
  uint32_t i;
  uint32_t dirs = count > 100u ? 100u : (count ? count : 1u);
  char path[4096];
  mkDir1(dir);
  for (i = 0u; i < dirs; ++i) {
    int n = snprintf(path, sizeof(path), "%s/d_%03u", dir, (unsigned)i);
    if (n <= 0 || (size_t)n >= sizeof(path)) {
      return 1;
    }
    mkDir1(path);
  }
  for (i = 0u; i < count; ++i) {
    int n =
      snprintf(path, sizeof(path), "%s/d_%03u/f_%06u.bin", dir, (unsigned)(i % dirs), (unsigned)i);
    if (n <= 0 || (size_t)n >= sizeof(path)) {
      return 1;
    }
    if (genF(path, (uint64_t)kib * 1024u) != 0) {
      return 1;
    }
  }
  return 0;
}

typedef struct {
  volatile int done;
  XferSession *sess;
} ProfEv;

static void onProfEv(const XferEvent *ev, void *ud) {
  ProfEv *c = (ProfEv *)ud;
  if (ev->type == XFER_EVT_AUTH_SAS_READY) {
    (void)xferSessionConfirmAuth(c->sess, true);
  } else if (ev->type == XFER_EVT_SESSION_ENDED) {
    c->done = 1;
  }
}

static int runProfile(const char *src, const char *dst, const char *mode) {
  XferConfig rc, sc;
  XferSession *rs = NULL, *ss = NULL;
  ProfEv re = {0, NULL}, se = {0, NULL};
  uint16_t port = 0u;
  const char *srcs[1];
  XferStats rst, sst;
  int tr = 0;
  srcs[0] = src;

  xferConfigInitDefault(&rc);
  xferConfigInitDefault(&sc);
  rc.role = XFER_ROLE_RECEIVER;
  rc.host = "127.0.0.1";
  rc.port = 0u;
  rc.dest_dir = dst;
  rc.event_cb = onProfEv;
  rc.event_user_data = &re;
  sc.role = XFER_ROLE_SENDER;
  sc.host = "127.0.0.1";
  sc.source_paths = srcs;
  sc.source_count = 1u;
  sc.event_cb = onProfEv;
  sc.event_user_data = &se;

  if (!strcmp(mode, "none")) {
    rc.crypto_mode = sc.crypto_mode = XFER_CRYPTO_NONE;
  } else if (!strcmp(mode, "fast-tcp")) {
    rc.crypto_mode = sc.crypto_mode = XFER_CRYPTO_NONE;
    rc.enable_lz4 = sc.enable_lz4 = false;
    rc.integrity_mode = sc.integrity_mode = XFER_INTEGRITY_FAST_TCP_ONLY;
  } else if (!strcmp(mode, "aead-only")) {
    rc.crypto_mode = sc.crypto_mode = XFER_CRYPTO_TRANSIT;
    rc.integrity_mode = sc.integrity_mode = XFER_INTEGRITY_AEAD_ONLY;
  } else if (!strcmp(mode, "at-rest")) {
    static const char *kp = "bench-passphrase-2027";
    rc.crypto_mode = sc.crypto_mode = XFER_CRYPTO_AT_REST;
    sc.at_rest_passphrase = (const uint8_t *)kp;
    sc.at_rest_passphrase_len = strlen(kp);
  } else {
    rc.crypto_mode = sc.crypto_mode = XFER_CRYPTO_TRANSIT;
  }

  if (xferSessionCreate(&rs, &rc) != XFER_OK) {
    return 2;
  }
  re.sess = rs;
  if (xferSessionStart(rs) != XFER_OK || xferSessionGetBoundPort(rs, &port) != XFER_OK) {
    xferSessionDestroy(rs);
    return 3;
  }
  sc.port = port;
  if (xferSessionCreate(&ss, &sc) != XFER_OK) {
    xferSessionDestroy(rs);
    return 4;
  }
  se.sess = ss;
  if (xferSessionStart(ss) != XFER_OK) {
    xferSessionDestroy(ss);
    xferSessionDestroy(rs);
    return 5;
  }

  while ((!re.done || !se.done) && tr < 6000) {
    sleepMs(10u);
    tr++;
  }
  (void)xferSessionGetStats(ss, &sst);
  (void)xferSessionGetStats(rs, &rst);
  xferSessionDestroy(ss);
  xferSessionDestroy(rs);

  printf(
    "{\"mode\":\"%s\",\"sender_state\":%d,\"recv_state\":%d,\"bytes\":%llu,"
    "\"elapsed_ms\":%llu,"
    "\"send_disk_ms\":%.2f,\"send_cpu_ms\":%.2f,\"send_crypto_ms\":%.2f,\"send_net_ms\":%.2f,"
    "\"recv_disk_ms\":%.2f,\"recv_cpu_ms\":%.2f,\"recv_crypto_ms\":%.2f,\"recv_net_ms\":%.2f}\n",
    mode, (int)sst.state, (int)rst.state, (unsigned long long)rst.disk_bytes_done,
    (unsigned long long)sst.elapsed_ms, (double)sst.prof_disk_ns / 1e6,
    (double)sst.prof_cpu_ns / 1e6, (double)sst.prof_crypto_ns / 1e6, (double)sst.prof_net_ns / 1e6,
    (double)rst.prof_disk_ns / 1e6, (double)rst.prof_cpu_ns / 1e6, (double)rst.prof_crypto_ns / 1e6,
    (double)rst.prof_net_ns / 1e6);
  return (sst.state == XFER_STATE_COMPLETED && rst.state == XFER_STATE_COMPLETED) ? 0 : 6;
}

int main(int argc, char **argv) {
  if (argc >= 4 && !strcmp(argv[1], "--gen-file")) {
    return genF(argv[2], (uint64_t)strtoull(argv[3], NULL, 10) * 1048576u);
  }
  if (argc >= 5 && !strcmp(argv[1], "--gen-tree")) {
    return genTree(argv[2], (uint32_t)strtoul(argv[3], NULL, 10),
                   (uint32_t)strtoul(argv[4], NULL, 10));
  }
  if (argc >= 5 && !strcmp(argv[1], "--profile")) {
    return runProfile(argv[2], argv[3], argv[4]);
  }
  printf("Usage:\n"
         "  xfer-bench --gen-file PATH SIZE_MIB\n"
         "  xfer-bench --gen-tree DIR COUNT SIZE_KIB\n"
         "  xfer-bench --profile SRC DST transit|aead-only|none|fast-tcp|at-rest\n");
  return 0;
}
