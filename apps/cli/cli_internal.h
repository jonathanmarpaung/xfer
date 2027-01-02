#ifndef XFER_CLI_INTERNAL_H
#define XFER_CLI_INTERNAL_H
#include <xfer/xfer.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef enum {
  CLI_CMD_NONE = 0,
  CLI_CMD_SEND,
  CLI_CMD_RECV,
  CLI_CMD_DISCOVER,
  CLI_CMD_ENCRYPT,
  CLI_CMD_DECRYPT,
  CLI_CMD_VERSION,
  CLI_CMD_HELP
} CliCmd;
typedef struct {
  CliCmd cmd;
  const char *pos_args[64];
  size_t pos_count;
  const char *to_addr;
  const char *uri;
  const char *bind_ip;
  const char *pass_file;
  uint16_t port;
  uint16_t channels;
  XferCryptoMode crypto;
  XferPairingMode pair;
  XferConflictPolicy conflict;
  XferIntegrityMode integrity;
  XferErrorPolicy err_policy;
  uint32_t slab_size;
  uint32_t discover_timeout_sec;
  size_t pool_bytes;
  uint64_t rate_bps;
  bool show_qr;
  bool yes_sas;
  bool enable_lz4;
  bool enable_resume;
  bool enable_bbr;
  bool enable_async_finalize;
  bool json_out;
  bool quiet;
  bool ascii_qr;
  bool watch;
} CliOpts;
int cliParseArgs(CliOpts *o, int argc, char **argv);
void cliPrintHelp(void);
void cliTermInit(void);
bool cliTermIsTtyStdout(void);
bool cliTermIsTtyStdin(void);
int cliTermSigCount(void);
void cliTermSleepMs(uint32_t ms);
bool cliTermPollLine(char *o, size_t cap, uint32_t ms);
bool cliTermReadPassphrase(const char *pr, char *o, size_t cap);
void cliSanitizePrint(char *o, size_t cap, const char *in);
void cliFormatBytes(char *o, size_t cap, uint64_t b);
void cliPrintQr(const char *t, bool ascii);
void cliPrintProgress(const XferStats *st, bool jm, bool tty);
int cliMapExitCode(XferStatus st);
int cliRunCommand(const CliOpts *o);
#endif
