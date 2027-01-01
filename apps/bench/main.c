#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(_WIN32)
#include <fcntl.h>
#endif
static uint64_t g_s[4] = {0x9E3779B97F4A7C15ULL, 0xBF58476D1CE4E5B9ULL, 0x94D049BB133111EBULL,
                          0xD6E8FEB86659FD93ULL};
static uint64_t rotl(uint64_t x, int k) {
  return (x << k) | (x >> (64 - k));
}
static uint64_t xNext(void) {
  uint64_t r = rotl(g_s[1] * 5, 7) * 9, t = g_s[1] << 17;
  g_s[2] ^= g_s[0];
  g_s[3] ^= g_s[1];
  g_s[1] ^= g_s[2];
  g_s[0] ^= g_s[3];
  g_s[2] ^= t;
  g_s[3] = rotl(g_s[3], 45);
  return r;
}
static int genF(const char *p, uint64_t bytes) {
  FILE *f = fopen(p, "wb");
  uint8_t *b = malloc(1048576u);
  uint64_t rem = bytes;
  if (!f || !b) {
    free(b);
    if (f) {
      (void)fclose(f);
    }
    return 1;
  }
  while (rem) {
    size_t n = rem > 1048576u ? 1048576u : (size_t)rem, i;
    for (i = 0; i + 8 <= n; i += 8) {
      uint64_t v = xNext();
      memcpy(b + i, &v, 8);
    }
    if (fwrite(b, 1, n, f) != n) {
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
int main(int argc, char **argv) {
  if (argc >= 4 && !strcmp(argv[1], "--gen-file")) {
    return genF(argv[2], (uint64_t)strtoull(argv[3], NULL, 10) * 1048576u);
  }
  printf("Usage: xfer-bench --gen-file PATH SIZE_MIB\n");
  return 0;
}
