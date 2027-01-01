#ifndef XFER_PAL_LIN_INTERNAL_H
#define XFER_PAL_LIN_INTERNAL_H
#include "atomic.h"
#include "pal.h"

#include <errno.h>
struct XferPalCancel {
  XferAtomicU32 triggered;
  int evfd;
};
struct XferPalFile {
  int fd;
};
static inline XferStatus xferPalMapErrno(int err) {
  switch (err) {
    case 0:
      return XFER_OK;
    case ENOENT:
      return XFER_ERR_IO_NOT_FOUND;
    case EACCES:
    case EPERM:
      return XFER_ERR_IO_PERMISSION;
    case ENOSPC:
    case EDQUOT:
      return XFER_ERR_IO_DISK_FULL;
    case EEXIST:
      return XFER_ERR_IO_EXISTS;
    case ENOMEM:
      return XFER_ERR_NOMEM;
    case EINVAL:
      return XFER_ERR_INVALID_ARG;
    case EAGAIN:
      return XFER_ERR_WOULD_BLOCK;
    case ETIMEDOUT:
      return XFER_ERR_TIMEOUT;
    case ECONNRESET:
      return XFER_ERR_NET_RESET;
    case EPIPE:
    case ECONNABORTED:
      return XFER_ERR_NET_CLOSED;
    case ECONNREFUSED:
    case ENETUNREACH:
    case EHOSTUNREACH:
      return XFER_ERR_NET_CONNECT;
    case EADDRINUSE:
    case EADDRNOTAVAIL:
      return XFER_ERR_NET_BIND;
    case ELOOP:
      return XFER_ERR_PATH_UNSAFE;
    case ESPIPE:
      return XFER_ERR_NOT_SUPPORTED;
    default:
      return XFER_ERR_SYS_INTERNAL;
  }
}
#endif
