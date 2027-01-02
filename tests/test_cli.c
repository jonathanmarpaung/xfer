#include <stdio.h>
#include <string.h>
#include <utest.h>

#include "cli_internal.h"

UTEST(cli, parse_basic_and_v2_flags) {
  CliOpts o;
  char *a1[] = {"xfer-cli", "send", "--to", "10.0.0.2", "--", "-w.txt"};
  char *a2[] = {"xfer-cli", "send", "--passphrase", "x"};
  char *a3[] = {"xfer-cli", "send", "--fast-tcp", "--crypto", "transit"};
  char *a4[] = {"xfer-cli", "send", "--aead-only", "--crypto", "none"};
  char *a5[] = {"xfer-cli", "send", "--fast-tcp", "--aead-only"};
  char *a6[] = {"xfer-cli", "send", "--to", "[fe80::1]:48000", "--aead-only", "--bbr",
                "--no-async-finalize", "--crypto", "at-rest", "a.bin"};
  char *a7[] = {"xfer-cli", "recv", "--conflict", "ask", "./out"};
  char *a8[] = {"xfer-cli", "recv", "--conflict", "invalid"};
  char san[64], sz[32];

  ASSERT_EQ(cliParseArgs(&o, 6, a1), 0);
  ASSERT_STREQ(o.pos_args[0], "-w.txt");
  ASSERT_TRUE(o.enable_async_finalize);
  ASSERT_FALSE(o.enable_bbr);

  ASSERT_EQ(cliParseArgs(&o, 4, a2), 2);
  ASSERT_EQ(cliParseArgs(&o, 5, a3), 2);
  ASSERT_EQ(cliParseArgs(&o, 5, a4), 2);
  ASSERT_EQ(cliParseArgs(&o, 4, a5), 2);

  ASSERT_EQ(cliParseArgs(&o, 10, a6), 0);
  ASSERT_EQ(o.cmd, CLI_CMD_SEND);
  ASSERT_EQ(o.integrity, XFER_INTEGRITY_AEAD_ONLY);
  ASSERT_EQ(o.crypto, XFER_CRYPTO_AT_REST);
  ASSERT_TRUE(o.enable_bbr);
  ASSERT_FALSE(o.enable_async_finalize);
  ASSERT_STREQ(o.to_addr, "[fe80::1]:48000");

  ASSERT_EQ(cliParseArgs(&o, 5, a7), 0);
  ASSERT_EQ(o.conflict, XFER_CONFLICT_ASK);
  ASSERT_EQ(cliParseArgs(&o, 4, a8), 2);

  cliSanitizePrint(san, sizeof(san), "ok\x1b[31m");
  ASSERT_STREQ(san, "ok?[31m");
  cliFormatBytes(sz, sizeof(sz), 1048576u);
  ASSERT_STREQ(sz, "1.00 MiB");
}

UTEST_MAIN()
