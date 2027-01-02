#ifndef XFER_PAL_WIN_INTERNAL_H
#define XFER_PAL_WIN_INTERNAL_H
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include "atomic.h"
#include "pal.h"

#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>
struct XferPalCancel {
  XferAtomicU32 triggered;
  WSAEVENT ev;
};
struct XferPalFile {
  HANDLE handle;
  bool overlapped;
};
static inline XferStatus xferPalMapWinErr(DWORD e) {
  switch (e) {
    case ERROR_SUCCESS:
      return XFER_OK;
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
      return XFER_ERR_IO_NOT_FOUND;
    case ERROR_ACCESS_DENIED:
    case ERROR_SHARING_VIOLATION:
      return XFER_ERR_IO_PERMISSION;
    case ERROR_DISK_FULL:
    case ERROR_HANDLE_DISK_FULL:
      return XFER_ERR_IO_DISK_FULL;
    case ERROR_FILE_EXISTS:
    case ERROR_ALREADY_EXISTS:
      return XFER_ERR_IO_EXISTS;
    case ERROR_NOT_ENOUGH_MEMORY:
    case ERROR_OUTOFMEMORY:
      return XFER_ERR_NOMEM;
    case ERROR_INVALID_PARAMETER:
    case ERROR_INVALID_NAME:
      return XFER_ERR_INVALID_ARG;
    case WSAEWOULDBLOCK:
      return XFER_ERR_WOULD_BLOCK;
    case WSAETIMEDOUT:
    case WAIT_TIMEOUT:
      return XFER_ERR_TIMEOUT;
    case WSAECONNRESET:
    case WSAENETRESET:
      return XFER_ERR_NET_RESET;
    case WSAECONNABORTED:
    case WSAESHUTDOWN:
    case WSAENOTCONN:
      return XFER_ERR_NET_CLOSED;
    case WSAECONNREFUSED:
    case WSAENETUNREACH:
    case WSAEHOSTUNREACH:
    case WSAENETDOWN:
    case WSAEHOSTDOWN:
      return XFER_ERR_NET_CONNECT;
    case WSAEADDRINUSE:
    case WSAEADDRNOTAVAIL:
      return XFER_ERR_NET_BIND;
    default:
      return XFER_ERR_SYS_INTERNAL;
  }
}
static inline XferStatus xferPalWinToWidePath(wchar_t **ow, const char *u8) {
  int wl;
  wchar_t *tmp, *full, *res;
  DWORD fl;
  size_t i, n;
  if (!ow || !u8 || !u8[0]) {
    return XFER_ERR_INVALID_ARG;
  }
  *ow = NULL;
  if ((wl = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, u8, -1, NULL, 0)) <= 0) {
    return XFER_ERR_PATH_UNSAFE;
  }
  if (!(tmp = malloc((size_t)wl * sizeof(wchar_t)))) {
    return XFER_ERR_NOMEM;
  }
  (void)MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, u8, -1, tmp, wl);
  for (i = 0; i < (size_t)(wl - 1); ++i) {
    if (tmp[i] == L'/') {
      tmp[i] = L'\\';
    }
  }
  if ((fl = GetFullPathNameW(tmp, 0, NULL, NULL)) == 0) {
    DWORD e = GetLastError();
    free(tmp);
    return xferPalMapWinErr(e);
  }
  if (!(full = malloc((size_t)(fl + 1) * sizeof(wchar_t)))) {
    free(tmp);
    return XFER_ERR_NOMEM;
  }
  (void)GetFullPathNameW(tmp, fl + 1, full, NULL);
  free(tmp);
  if (wcsncmp(full, L"\\\\?\\", 4) == 0) {
    *ow = full;
    return XFER_OK;
  }
  n = wcslen(full);
  if (wcsncmp(full, L"\\\\", 2) == 0) {
    if (!(res = malloc((n + 7u) * sizeof(wchar_t)))) {
      free(full);
      return XFER_ERR_NOMEM;
    }
    memcpy(res, L"\\\\?\\UNC\\", 8u * sizeof(wchar_t));
    memcpy(res + 8, full + 2, (n - 1u) * sizeof(wchar_t));
    free(full);
    *ow = res;
    return XFER_OK;
  }
  if (!(res = malloc((n + 5u) * sizeof(wchar_t)))) {
    free(full);
    return XFER_ERR_NOMEM;
  }
  memcpy(res, L"\\\\?\\", 4u * sizeof(wchar_t));
  memcpy(res + 4, full, (n + 1u) * sizeof(wchar_t));
  free(full);
  *ow = res;
  return XFER_OK;
}
#endif
