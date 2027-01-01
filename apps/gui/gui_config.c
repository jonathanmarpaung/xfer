#include "gui_config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void sNl(char *d, size_t c, const char *s) {
  size_t i = 0, o = 0;
  if (!d || !c) {
    return;
  }
  if (!s) {
    d[0] = '\0';
    return;
  }
  while (s[i] && o + 1 < c) {
    char ch = s[i++];
    if (ch != '\r' && ch != '\n') {
      d[o++] = ch;
    }
  }
  d[o] = '\0';
}
void guiConfigDefaults(GuiConfig *c) {
  memset(c, 0, sizeof(*c));
  (void)snprintf(c->device_name, 129, "XFER-Device");
  (void)snprintf(c->dest_dir, 4096, ".");
  (void)snprintf(c->theme, 16, "system");
  (void)snprintf(c->crypto_mode, 16, "transit");
  (void)snprintf(c->conflict, 16, "rename");
  c->pool_mib = 128;
  c->slab_kib = 4096;
  c->tcp_port = 47911;
  c->udp_port = 47910;
  c->enable_lz4 = true;
  c->enable_resume = true;
}
bool guiConfigLoad(GuiConfig *c, const char *p) {
  FILE *f;
  char ln[4200];
  guiConfigDefaults(c);
  if (!p || !(f = fopen(p, "rb"))) {
    return false;
  }
  while (fgets(ln, sizeof(ln), f)) {
    char *eq = strchr(ln, '=');
    size_t vl;
    if (!eq || ln[0] == '#') {
      continue;
    }
    *eq++ = '\0';
    vl = strlen(eq);
    while (vl && (eq[vl - 1] == '\n' || eq[vl - 1] == '\r')) {
      eq[--vl] = '\0';
    }
    if (!strcmp(ln, "device_name")) {
      sNl(c->device_name, 129, eq);
    } else if (!strcmp(ln, "dest_dir")) {
      sNl(c->dest_dir, 4096, eq);
    } else if (!strcmp(ln, "theme") &&
               (!strcmp(eq, "light") || !strcmp(eq, "dark") || !strcmp(eq, "system"))) {
      sNl(c->theme, 16, eq);
    } else if (!strcmp(ln, "crypto_mode") &&
               (!strcmp(eq, "transit") || !strcmp(eq, "at-rest") || !strcmp(eq, "none"))) {
      sNl(c->crypto_mode, 16, eq);
    } else if (!strcmp(ln, "conflict") &&
               (!strcmp(eq, "rename") || !strcmp(eq, "overwrite") || !strcmp(eq, "skip"))) {
      sNl(c->conflict, 16, eq);
    } else if (!strcmp(ln, "pool_mib")) {
      unsigned long v = strtoul(eq, NULL, 10);
      if (v >= 16 && v <= 2048) {
        c->pool_mib = (uint32_t)v;
      }
    } else if (!strcmp(ln, "slab_kib")) {
      unsigned long v = strtoul(eq, NULL, 10);
      if (v >= 256 && v <= 16384 && !(v & (v - 1))) {
        c->slab_kib = (uint32_t)v;
      }
    } else if (!strcmp(ln, "tcp_port")) {
      unsigned long v = strtoul(eq, NULL, 10);
      if (v >= 1 && v <= 65535) {
        c->tcp_port = (uint16_t)v;
      }
    } else if (!strcmp(ln, "udp_port")) {
      unsigned long v = strtoul(eq, NULL, 10);
      if (v >= 1 && v <= 65535) {
        c->udp_port = (uint16_t)v;
      }
    } else if (!strcmp(ln, "enable_lz4")) {
      c->enable_lz4 = !strcmp(eq, "1");
    } else if (!strcmp(ln, "enable_resume")) {
      c->enable_resume = !strcmp(eq, "1");
    }
  }
  (void)fclose(f);
  return true;
}
bool guiConfigSave(const GuiConfig *c, const char *p) {
  char tmp[4200], dn[129], dd[4096];
  FILE *f;
  if (!c || !p || snprintf(tmp, 4200, "%s.tmp", p) >= 4200) {
    return false;
  }
  sNl(dn, 129, c->device_name);
  sNl(dd, 4096, c->dest_dir);
  if (!(f = fopen(tmp, "wb"))) {
    return false;
  }
  (void)fprintf(f,
                "# XFER configuration (passphrases are never stored "
                "here)\ndevice_name=%s\ndest_dir=%s\ntheme=%s\ncrypto_mode=%s\nconflict=%s\npool_"
                "mib=%u\nslab_kib=%u\ntcp_port=%u\nudp_port=%u\nenable_lz4=%d\nenable_resume=%d\n",
                dn, dd, c->theme, c->crypto_mode, c->conflict, c->pool_mib, c->slab_kib,
                c->tcp_port, c->udp_port, c->enable_lz4 ? 1 : 0, c->enable_resume ? 1 : 0);
  (void)fflush(f);
  (void)fclose(f);
  return rename(tmp, p) == 0;
}
