#include "cli_internal.h"

#include <conio.h>
#include <io.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>
static volatile LONG g_sig = 0;
static BOOL WINAPI onC(DWORD t) {
  (void)t;
  if (InterlockedIncrement(&g_sig) >= 2) {
    ExitProcess(130);
  }
  return TRUE;
}
void cliTermInit(void) {
  HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
  DWORD m = 0;
  (void)SetConsoleOutputCP(CP_UTF8);
  if (GetConsoleMode(h, &m)) {
    (void)SetConsoleMode(h, m | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
  }
  (void)SetConsoleCtrlHandler(onC, TRUE);
}
bool cliTermIsTtyStdout(void) {
  return _isatty(_fileno(stdout)) != 0;
}
bool cliTermIsTtyStdin(void) {
  return _isatty(_fileno(stdin)) != 0;
}
int cliTermSigCount(void) {
  return (int)g_sig;
}
void cliTermSleepMs(uint32_t ms) {
  Sleep(ms);
}
bool cliTermPollLine(char *o, size_t c, uint32_t ms) {
  return WaitForSingleObject(GetStdHandle(STD_INPUT_HANDLE), ms) == WAIT_OBJECT_0 && _kbhit() &&
         fgets(o, (int)c, stdin) != NULL;
}
bool cliTermReadPassphrase(const char *pr, char *o, size_t c) {
  HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
  DWORD m = 0;
  size_t l;
  bool tty = cliTermIsTtyStdin();
  if (tty) {
    (void)fprintf(stderr, "%s", pr);
    (void)fflush(stderr);
    if (GetConsoleMode(h, &m)) {
      (void)SetConsoleMode(h, m & (DWORD)(~ENABLE_ECHO_INPUT));
    }
  }
  if (!fgets(o, (int)c, stdin)) {
    if (tty) {
      (void)SetConsoleMode(h, m);
    }
    return false;
  }
  if (tty) {
    (void)SetConsoleMode(h, m);
    (void)fprintf(stderr, "\n");
  }
  l = strlen(o);
  while (l && (o[l - 1] == '\n' || o[l - 1] == '\r')) {
    o[--l] = '\0';
  }
  return true;
}
