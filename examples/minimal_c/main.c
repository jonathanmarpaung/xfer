#include <stdio.h>
#include <xfer/xfer.h>
int main(void) {
  uint32_t major = 0u, minor = 0u, patch = 0u;
  char hostname[128], secret[16] = "temporary-token";
  xferVersionGet(&major, &minor, &patch);
  if (xferNetGetHostname(hostname, sizeof(hostname)) != XFER_OK) {
    (void)snprintf(hostname, sizeof(hostname), "unknown-host");
  }
  printf("XFER library %u.%u.%u (protocol %u.%u)\n", major, minor, patch, XFER_PROTO_MAJOR, XFER_PROTO_MINOR);
  printf("Features: LZ4=%d CRYPTO=%d\n", XFER_HAS_LZ4, XFER_HAS_CRYPTO);
  printf("Hostname: %s\nStatus OK: %s\n", hostname, xferStatusString(XFER_OK));
  xferSecureZero(secret, sizeof(secret));
  return 0;
}
