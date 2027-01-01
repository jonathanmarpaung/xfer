#include "cli_internal.h"

#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
static volatile sig_atomic_t g_sig = 0;
static void onSig(int s) {
  (void)s;
  if (++g_sig >= 2) {
    _exit(130);
  }
}
void cliTermInit(void) {
  struct sigaction sa = {0};
  sa.sa_handler = onSig;
  (void)sigaction(SIGINT, &sa, NULL);
  (void)sigaction(SIGTERM, &sa, NULL);
  sa.sa_handler = SIG_IGN;
  (void)sigaction(SIGPIPE, &sa, NULL);
}
bool cliTermIsTtyStdout(void) {
  return isatty(STDOUT_FILENO) != 0;
}
bool cliTermIsTtyStdin(void) {
  return isatty(STDIN_FILENO) != 0;
}
int cliTermSigCount(void) {
  return (int)g_sig;
}
void cliTermSleepMs(uint32_t ms) {
  struct timespec t = {(time_t)(ms / 1000), (long)((ms % 1000) * 1000000)};
  (void)nanosleep(&t, NULL);
}
bool cliTermPollLine(char *o, size_t c, uint32_t ms) {
  struct pollfd p = {STDIN_FILENO, POLLIN, 0};
  return poll(&p, 1, (int)ms) > 0 && (p.revents & POLLIN) && fgets(o, (int)c, stdin) != NULL;
}
bool cliTermReadPassphrase(const char *pr, char *o, size_t c) {
  struct termios ot, nt;
  bool tty = cliTermIsTtyStdin();
  size_t l;
  if (tty) {
    (void)fprintf(stderr, "%s", pr);
    (void)fflush(stderr);
    if (tcgetattr(0, &ot) == 0) {
      nt = ot;
      nt.c_lflag &= (tcflag_t)(~ECHO);
      (void)tcsetattr(0, TCSANOW, &nt);
    }
  }
  if (!fgets(o, (int)c, stdin)) {
    if (tty) {
      (void)tcsetattr(0, TCSANOW, &ot);
    }
    return false;
  }
  if (tty) {
    (void)tcsetattr(0, TCSANOW, &ot);
    (void)fprintf(stderr, "\n");
  }
  l = strlen(o);
  while (l && (o[l - 1] == '\n' || o[l - 1] == '\r')) {
    o[--l] = '\0';
  }
  return true;
}
