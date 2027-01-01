#include "cli_internal.h"
int main(int argc, char **argv) {
  CliOpts o;
  int rc;
  cliTermInit();
  if ((rc = cliParseArgs(&o, argc, argv)) != 0) {
    return rc;
  }
  return cliRunCommand(&o);
}
