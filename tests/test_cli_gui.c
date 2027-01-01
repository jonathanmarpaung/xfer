#include "cli_internal.h"
#include "gui_config.h"
#include "gui_json.h"
#include "gui_qr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <utest.h>

UTEST(cli_gui, checks) {
  const char *td = getenv("TEMP");
  char cfgp[256];
  CliOpts o;
  char *a1[] = {"xfer-cli", "send", "--to", "10.0.0.2", "--", "-w.txt"};
  char *a2[] = {"xfer-cli", "send", "--passphrase", "x"};
  char *a3[] = {"xfer-cli", "send", "--fast-tcp", "--crypto", "transit"};
  char san[64], buf[256], out[64], svg[32768];
  GuiJsonBuf jb;
  GuiConfig c, c2;
  if (td == NULL || td[0] == '\0') {
    td = getenv("TMPDIR");
  }
  if (td == NULL || td[0] == '\0') {
    td = "/tmp";
  }
  (void)snprintf(cfgp, sizeof(cfgp), "%s/xg.ini", td);
  ASSERT_EQ(cliParseArgs(&o, 6, a1), 0);
  ASSERT_STREQ(o.pos_args[0], "-w.txt");
  ASSERT_EQ(cliParseArgs(&o, 4, a2), 2);
  ASSERT_EQ(cliParseArgs(&o, 5, a3), 2);
  cliSanitizePrint(san, sizeof(san), "ok\x1b[31m");
  ASSERT_STREQ(san, "ok?[31m");
  guiJsonInit(&jb, buf, sizeof(buf));
  guiJsonStr(&jb, "<script>\xE2\x80\xA8");
  ASSERT_TRUE(strstr(buf, "\\u003cscript\\u003e") != NULL && strstr(buf, "\\u2028") != NULL);
  ASSERT_FALSE(guiJsonCheckDepth("[[[[[[[[[1]]]]]]]]]", 8u));
  ASSERT_TRUE(guiJsonGetStr("[{\"k\":\"v\"}]", "k", out, sizeof(out)));
  ASSERT_STREQ(out, "v");
  guiConfigDefaults(&c);
  (void)snprintf(c.device_name, sizeof(c.device_name), "A\nB=1");
  ASSERT_TRUE(guiConfigSave(&c, cfgp) && guiConfigLoad(&c2, cfgp));
  ASSERT_STREQ(c2.device_name, "AB=1");
  (void)remove(cfgp);
  ASSERT_TRUE(guiQrToSvg("xfer://v1?h=127.0.0.1&p=47911&k=AAAA&t=BBBB", svg, sizeof(svg)) &&
              strstr(svg, "<svg") != NULL);
}

UTEST_MAIN()
