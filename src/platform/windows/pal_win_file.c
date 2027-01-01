#include "pal_win_internal.h"

#include <winioctl.h>
#define WE UINT64_C(116444736000000000)
struct XferPalIoCtx {
  HANDLE ev;
};
static int64_t ftNs(FILETIME f) {
  uint64_t t = ((uint64_t)f.dwHighDateTime << 32) | f.dwLowDateTime;
  return t >= WE ? (int64_t)((t - WE) * 100u) : 0;
}
static FILETIME nsFt(int64_t ns) {
  uint64_t t = WE + (uint64_t)((ns > 0 ? ns : 0) / 100);
  return (FILETIME){(DWORD)t, (DWORD)(t >> 32)};
}
XferStatus xferPalFileOpen(XferPalFile **of, const char *p, uint32_t fl) {
  wchar_t *wp = NULL;
  DWORD ac = 0, sh = FILE_SHARE_READ, dp, at = FILE_ATTRIBUTE_NORMAL;
  HANDLE h;
  XferPalFile *f;
  XferStatus st;
  if (!of || !p) {
    return XFER_ERR_INVALID_ARG;
  }
  *of = NULL;
  if ((st = xferPalWinToWidePath(&wp, p)) != XFER_OK) {
    return st;
  }
  if (fl & XFER_OPEN_READ) {
    ac |= GENERIC_READ;
  }
  if (fl & XFER_OPEN_WRITE) {
    ac |= GENERIC_WRITE;
  }
  if (!(fl & XFER_OPEN_SHARE_READ_ONLY)) {
    sh |= FILE_SHARE_WRITE | FILE_SHARE_DELETE;
  }
  dp = ((fl & XFER_OPEN_CREATE) && (fl & XFER_OPEN_TRUNC))
         ? CREATE_ALWAYS
         : ((fl & XFER_OPEN_CREATE) ? OPEN_ALWAYS
                                    : ((fl & XFER_OPEN_TRUNC) ? TRUNCATE_EXISTING : OPEN_EXISTING));
  if (fl & XFER_OPEN_CONCURRENT) {
    at |= FILE_FLAG_OVERLAPPED;
  }
  if (fl & XFER_OPEN_SEQUENTIAL) {
    at |= FILE_FLAG_SEQUENTIAL_SCAN;
  }
  if (fl & XFER_OPEN_DIRECT) {
    at |= FILE_FLAG_NO_BUFFERING;
  }
  if (fl & XFER_OPEN_NO_FOLLOW) {
    at |= FILE_FLAG_OPEN_REPARSE_POINT;
  }
  h = CreateFileW(wp, ac, sh, NULL, dp, at, NULL);
  free(wp);
  if (h == INVALID_HANDLE_VALUE) {
    return xferPalMapWinErr(GetLastError());
  }
  if (fl & XFER_OPEN_NO_FOLLOW) {
    BY_HANDLE_FILE_INFORMATION in;
    if (GetFileInformationByHandle(h, &in) &&
        (in.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
      (void)CloseHandle(h);
      return XFER_ERR_PATH_UNSAFE;
    }
  }
  if (!(f = malloc(sizeof(*f)))) {
    (void)CloseHandle(h);
    return XFER_ERR_NOMEM;
  }
  f->handle = h;
  f->overlapped = (fl & XFER_OPEN_CONCURRENT) != 0;
  *of = f;
  return XFER_OK;
}
XferStatus xferPalFileWrapFd(XferPalFile **of, int fd, uint32_t fl) {
  (void)of;
  (void)fd;
  (void)fl;
  return XFER_ERR_NOT_SUPPORTED;
}
void xferPalFileClose(XferPalFile *f) {
  if (f) {
    if (f->handle != INVALID_HANDLE_VALUE) {
      (void)CloseHandle(f->handle);
    }
    free(f);
  }
}
XferStatus xferPalIoCtxCreate(XferPalIoCtx **oc) {
  XferPalIoCtx *c = calloc(1, sizeof(*c));
  if (!c) {
    return XFER_ERR_NOMEM;
  }
  if (!(c->ev = CreateEventW(NULL, TRUE, FALSE, NULL))) {
    free(c);
    return XFER_ERR_SYS_INTERNAL;
  }
  *oc = c;
  return XFER_OK;
}
void xferPalIoCtxDestroy(XferPalIoCtx *c) {
  if (c) {
    if (c->ev) {
      (void)CloseHandle(c->ev);
    }
    free(c);
  }
}
XferStatus xferPalFilePread(XferPalFile *f, size_t *or_, uint8_t *ob, size_t len, uint64_t off,
                            XferPalIoCtx *ic) {
  size_t d = 0;
  if (!f || !or_ || (!ob && len)) {
    return XFER_ERR_INVALID_ARG;
  }
  while (d < len) {
    DWORD ch = (len - d > 0x40000000u) ? 0x40000000u : (DWORD)(len - d), got = 0;
    OVERLAPPED ov = {0};
    ov.Offset = (DWORD)(off + d);
    ov.OffsetHigh = (DWORD)((off + d) >> 32);
    if (f->overlapped && ic) {
      (void)ResetEvent(ic->ev);
      ov.hEvent = ic->ev;
    }
    if (!ReadFile(f->handle, ob + d, ch, &got, &ov)) {
      DWORD e = GetLastError();
      if (e == ERROR_IO_PENDING) {
        if (!GetOverlappedResult(f->handle, &ov, &got, TRUE)) {
          e = GetLastError();
          if (e == ERROR_HANDLE_EOF) {
            break;
          }
          *or_ = d;
          return xferPalMapWinErr(e);
        }
      } else if (e == ERROR_HANDLE_EOF) {
        break;
      } else {
        *or_ = d;
        return xferPalMapWinErr(e);
      }
    }
    if (!got) {
      break;
    }
    d += got;
  }
  *or_ = d;
  return XFER_OK;
}
XferStatus xferPalFilePwrite(XferPalFile *f, size_t *ow, const uint8_t *ib, size_t len,
                             uint64_t off, XferPalIoCtx *ic) {
  size_t d = 0;
  if (!f || !ow || (!ib && len)) {
    return XFER_ERR_INVALID_ARG;
  }
  while (d < len) {
    DWORD ch = (len - d > 0x40000000u) ? 0x40000000u : (DWORD)(len - d), put = 0;
    OVERLAPPED ov = {0};
    ov.Offset = (DWORD)(off + d);
    ov.OffsetHigh = (DWORD)((off + d) >> 32);
    if (f->overlapped && ic) {
      (void)ResetEvent(ic->ev);
      ov.hEvent = ic->ev;
    }
    if (!WriteFile(f->handle, ib + d, ch, &put, &ov)) {
      DWORD e = GetLastError();
      if (e == ERROR_IO_PENDING) {
        if (!GetOverlappedResult(f->handle, &ov, &put, TRUE)) {
          *ow = d;
          return xferPalMapWinErr(GetLastError());
        }
      } else {
        *ow = d;
        return xferPalMapWinErr(e);
      }
    }
    d += put;
  }
  *ow = d;
  return XFER_OK;
}
XferStatus xferPalFileStatHandle(XferPalFile *f, XferPalFileStat *o) {
  BY_HANDLE_FILE_INFORMATION in;
  if (!f || !o || !GetFileInformationByHandle(f->handle, &in)) {
    return xferPalMapWinErr(GetLastError());
  }
  memset(o, 0, sizeof(*o));
  o->file_size = ((uint64_t)in.nFileSizeHigh << 32) | in.nFileSizeLow;
  o->mtime_ns = ftNs(in.ftLastWriteTime);
  o->sector_size = 4096;
  o->is_dir = (in.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
  o->is_symlink = (in.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
  o->is_regular = !o->is_dir && !o->is_symlink;
  return XFER_OK;
}
XferStatus xferPalPathStat(const char *p, bool flw, XferPalFileStat *o) {
  wchar_t *wp = NULL;
  WIN32_FILE_ATTRIBUTE_DATA d;
  XferStatus st;
  (void)flw;
  if ((st = xferPalWinToWidePath(&wp, p)) != XFER_OK) {
    return st;
  }
  if (!GetFileAttributesExW(wp, GetFileExInfoStandard, &d)) {
    DWORD e = GetLastError();
    free(wp);
    return xferPalMapWinErr(e);
  }
  free(wp);
  memset(o, 0, sizeof(*o));
  o->file_size = ((uint64_t)d.nFileSizeHigh << 32) | d.nFileSizeLow;
  o->mtime_ns = ftNs(d.ftLastWriteTime);
  o->sector_size = 4096;
  o->is_dir = (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
  o->is_symlink = (d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
  o->is_regular = !o->is_dir && !o->is_symlink;
  return XFER_OK;
}
XferStatus xferPalFilePrealloc(XferPalFile *f, uint64_t sz, bool sp) {
  FILE_END_OF_FILE_INFO eof;
  if (!f) {
    return XFER_ERR_INVALID_ARG;
  }
  if (!sz) {
    return XFER_OK;
  }
  if (sp) {
    DWORD br = 0;
    (void)DeviceIoControl(f->handle, FSCTL_SET_SPARSE, NULL, 0, NULL, 0, &br, NULL);
  }
  eof.EndOfFile.QuadPart = (LONGLONG)sz;
  return SetFileInformationByHandle(f->handle, FileEndOfFileInfo, &eof, sizeof(eof))
           ? XFER_OK
           : xferPalMapWinErr(GetLastError());
}
XferStatus xferPalFileTruncate(XferPalFile *f, uint64_t sz) {
  return xferPalFilePrealloc(f, sz, false);
}
void xferPalFileFlushRangeAsync(XferPalFile *f, uint64_t o, uint64_t l) {
  (void)f;
  (void)o;
  (void)l;
}
void xferPalFileDropCache(XferPalFile *f, uint64_t o, uint64_t l) {
  (void)f;
  (void)o;
  (void)l;
}
XferStatus xferPalFileSync(XferPalFile *f) {
  return (f && FlushFileBuffers(f->handle)) ? XFER_OK : xferPalMapWinErr(GetLastError());
}
XferStatus xferPalFileSetMtime(XferPalFile *f, int64_t ns) {
  FILETIME ft = nsFt(ns);
  return (f && SetFileTime(f->handle, NULL, NULL, &ft)) ? XFER_OK
                                                        : xferPalMapWinErr(GetLastError());
}
XferStatus xferPalFileRenameAtomic(const char *s, const char *d, bool wt) {
  static const DWORD kd[5] = {5, 10, 20, 40, 80};
  wchar_t *ws = NULL, *wd = NULL;
  DWORD fl = MOVEFILE_REPLACE_EXISTING | (wt ? MOVEFILE_WRITE_THROUGH : 0);
  XferStatus st;
  size_t a;
  if ((st = xferPalWinToWidePath(&ws, s)) != XFER_OK) {
    return st;
  }
  if ((st = xferPalWinToWidePath(&wd, d)) != XFER_OK) {
    free(ws);
    return st;
  }
  for (a = 0; a <= 5; ++a) {
    if (MoveFileExW(ws, wd, fl)) {
      st = XFER_OK;
      break;
    }
    DWORD e = GetLastError();
    st = xferPalMapWinErr(e);
    if ((e == ERROR_ACCESS_DENIED || e == ERROR_SHARING_VIOLATION) && a < 5) {
      Sleep(kd[a]);
      continue;
    }
    break;
  }
  free(ws);
  free(wd);
  return st;
}
XferStatus xferPalFileRemove(const char *p) {
  wchar_t *wp = NULL;
  XferStatus st = xferPalWinToWidePath(&wp, p);
  if (st != XFER_OK) {
    return st;
  }
  st = DeleteFileW(wp) ? XFER_OK : xferPalMapWinErr(GetLastError());
  free(wp);
  return st;
}
intptr_t xferPalFileNativeHandle(const XferPalFile *f) {
  return f ? (intptr_t)f->handle : (intptr_t)INVALID_HANDLE_VALUE;
}
