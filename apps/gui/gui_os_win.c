#include "gui_os.h"

#include <shlobj.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>
void guiOsPrepareEnv(void) {
  PWSTR l = NULL;
  if (SUCCEEDED(SHGetKnownFolderPath(&FOLDERID_LocalAppData, 0, NULL, &l))) {
    wchar_t d[MAX_PATH + 32];
    (void)_snwprintf(d, MAX_PATH + 32, L"%s\\xfer\\webview2", l);
    (void)SetEnvironmentVariableW(L"WEBVIEW2_USER_DATA_FOLDER", d);
    CoTaskMemFree(l);
  }
}
bool guiOsGetConfigPath(char *o, size_t c) {
  PWSTR r = NULL;
  char b[4096], d[4128];
  int n;
  if (FAILED(SHGetKnownFolderPath(&FOLDERID_RoamingAppData, 0, NULL, &r))) {
    return false;
  }
  (void)WideCharToMultiByte(CP_UTF8, 0, r, -1, b, 4096, NULL, NULL);
  CoTaskMemFree(r);
  n = snprintf(d, 4128, "%s\\xfer", b);
  if (n <= 0 || n >= 4128) {
    return false;
  }
  (void)CreateDirectoryA(d, NULL);
  n = snprintf(o, c, "%s\\config.ini", d);
  return n > 0 && (size_t)n < c;
}
void guiOsAlertError(const char *t, const char *m) {
  (void)MessageBoxA(NULL, m, t, MB_OK | MB_ICONERROR);
}
void guiOsCopyClipboard(void *w, const char *t) {
  size_t l;
  HGLOBAL h;
  void *p;
  (void)w;
  if (!t || !OpenClipboard(NULL)) {
    return;
  }
  l = strlen(t) + 1;
  (void)EmptyClipboard();
  if ((h = GlobalAlloc(GMEM_MOVEABLE, l)) && (p = GlobalLock(h))) {
    memcpy(p, t, l);
    (void)GlobalUnlock(h);
    (void)SetClipboardData(CF_TEXT, h);
  }
  (void)CloseClipboard();
}
