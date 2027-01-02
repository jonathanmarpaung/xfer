#include "mem_safe.h"
#include "pal_win_internal.h"

#include <stdio.h>
struct XferPalDirScan {
  HANDLE h;
  WIN32_FIND_DATAW d;
  bool first;
};
struct XferPalDirCache {
  size_t me;
};
XferStatus xferPalDirCreate(const char *p, bool pr) {
  wchar_t *wp = NULL;
  XferStatus st;
  (void)pr;
  if ((st = xferPalWinToWidePath(&wp, p)) != XFER_OK) {
    return st;
  }
  if (!CreateDirectoryW(wp, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
    st = xferPalMapWinErr(GetLastError());
  }
  free(wp);
  return st;
}
XferStatus xferPalDirCreateRecursive(const char *p, bool pr) {
  char t[4200];
  size_t l = 0, i;
  if (xferStrCopy(t, sizeof(t), p, &l) != XFER_OK) {
    return XFER_ERR_BUFFER_TOO_SMALL;
  }
  for (i = 1; i < l; ++i) {
    if (t[i] == '/' || t[i] == '\\') {
      char sv = t[i];
      t[i] = '\0';
      if (!(i == 2 && t[1] == ':')) {
        (void)xferPalDirCreate(t, pr);
      }
      t[i] = sv;
    }
  }
  return xferPalDirCreate(t, pr);
}
XferStatus xferPalDirRemoveEmpty(const char *p) {
  wchar_t *wp = NULL;
  XferStatus st = xferPalWinToWidePath(&wp, p);
  if (st != XFER_OK) {
    return st;
  }
  st = RemoveDirectoryW(wp) ? XFER_OK : xferPalMapWinErr(GetLastError());
  free(wp);
  return st;
}
XferStatus xferPalDirSync(const char *p) {
  (void)p;
  return XFER_OK;
}
XferStatus xferPalDiskFreeSpace(uint64_t *of, uint64_t *ot, const char *p) {
  wchar_t *wp = NULL;
  ULARGE_INTEGER av, to;
  XferStatus st = xferPalWinToWidePath(&wp, p);
  if (st != XFER_OK) {
    return st;
  }
  if (!GetDiskFreeSpaceExW(wp, &av, &to, NULL)) {
    DWORD e = GetLastError();
    free(wp);
    return xferPalMapWinErr(e);
  }
  free(wp);
  if (of) {
    *of = av.QuadPart;
  }
  if (ot) {
    *ot = to.QuadPart;
  }
  return XFER_OK;
}
XferStatus xferPalDirScanOpen(XferPalDirScan **os, const char *d) {
  char pat[4200];
  wchar_t *wp = NULL;
  XferPalDirScan *s;
  XferStatus st;
  int n = snprintf(pat, sizeof(pat), "%s\\*", d);
  if (n <= 0 || (size_t)n >= sizeof(pat)) {
    return XFER_ERR_BUFFER_TOO_SMALL;
  }
  if ((st = xferPalWinToWidePath(&wp, pat)) != XFER_OK) {
    return st;
  }
  if (!(s = calloc(1, sizeof(*s)))) {
    free(wp);
    return XFER_ERR_NOMEM;
  }
  s->h = FindFirstFileExW(wp, FindExInfoBasic, &s->d, FindExSearchNameMatch, NULL,
                          FIND_FIRST_EX_LARGE_FETCH);
  free(wp);
  if (s->h == INVALID_HANDLE_VALUE) {
    DWORD e = GetLastError();
    free(s);
    return xferPalMapWinErr(e);
  }
  s->first = true;
  *os = s;
  return XFER_OK;
}
XferStatus xferPalDirScanNext(XferPalDirScan *s, XferPalDirEntry *e, bool *done) {
  uint64_t t;
  *done = false;
  for (;;) {
    if (s->first) {
      s->first = false;
    } else if (!FindNextFileW(s->h, &s->d)) {
      DWORD er = GetLastError();
      if (er == ERROR_NO_MORE_FILES) {
        *done = true;
        return XFER_OK;
      }
      return xferPalMapWinErr(er);
    }
    if (wcscmp(s->d.cFileName, L".") != 0 && wcscmp(s->d.cFileName, L"..") != 0) {
      break;
    }
  }
  memset(e, 0, sizeof(*e));
  if (WideCharToMultiByte(CP_UTF8, 0, s->d.cFileName, -1, e->name, 256, NULL, NULL) <= 0) {
    return XFER_ERR_PATH_UNSAFE;
  }
  e->is_dir = (s->d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
  e->is_symlink = (s->d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
  e->is_regular = !e->is_dir && !e->is_symlink;
  e->file_size = ((uint64_t)s->d.nFileSizeHigh << 32) | s->d.nFileSizeLow;
  t = ((uint64_t)s->d.ftLastWriteTime.dwHighDateTime << 32) | s->d.ftLastWriteTime.dwLowDateTime;
  e->mtime_ns =
    t >= UINT64_C(116444736000000000) ? (int64_t)((t - UINT64_C(116444736000000000)) * 100u) : 0;
  return XFER_OK;
}
void xferPalDirScanClose(XferPalDirScan *s) {
  if (s) {
    (void)FindClose(s->h);
    free(s);
  }
}
XferStatus xferPalDirCacheCreate(XferPalDirCache **oc, size_t me) {
  XferPalDirCache *c = calloc(1, sizeof(*c));
  if (!c) {
    return XFER_ERR_NOMEM;
  }
  c->me = me;
  *oc = c;
  return XFER_OK;
}
void xferPalDirCacheDestroy(XferPalDirCache *c) {
  free(c);
}
XferStatus xferPalDirCacheOpenFile(XferPalDirCache *c, const char *d, const char *l, uint32_t fl,
                                   XferPalFile **of) {
  char f[4200];
  int n = snprintf(f, sizeof(f), "%s\\%s", d, l);
  (void)c;
  return (n > 0 && (size_t)n < sizeof(f)) ? xferPalFileOpen(of, f, fl | XFER_OPEN_NO_FOLLOW)
                                          : XFER_ERR_BUFFER_TOO_SMALL;
}
