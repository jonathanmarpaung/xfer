#include "pal_lin_internal.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
struct XferPalIoCtx {
  uint8_t d;
};
static int toF(uint32_t fl) {
  int f = O_CLOEXEC;
  bool r = (fl & XFER_OPEN_READ) != 0, w_ = (fl & XFER_OPEN_WRITE) != 0;
  f |= (r && w_) ? O_RDWR : (w_ ? O_WRONLY : O_RDONLY);
  if (fl & XFER_OPEN_CREATE) {
    f |= O_CREAT;
  }
  if (fl & XFER_OPEN_TRUNC) {
    f |= O_TRUNC;
  }
  if (fl & XFER_OPEN_NO_FOLLOW) {
    f |= O_NOFOLLOW;
  }
  if (fl & XFER_OPEN_DIRECT) {
    f |= O_DIRECT;
  }
  return f;
}
XferStatus xferPalFileOpen(XferPalFile **of, const char *p, uint32_t fl) {
  XferPalFile *f;
  int fd;
  if (!of || !p) {
    return XFER_ERR_INVALID_ARG;
  }
  *of = NULL;
  do {
    fd = open(p, toF(fl), (fl & XFER_OPEN_PRIVATE_MODE) ? 0600 : 0644);
  } while (fd < 0 && errno == EINTR);
  if (fd < 0) {
    return xferPalMapErrno(errno);
  }
  if (fl & XFER_OPEN_SEQUENTIAL) {
    (void)posix_fadvise(fd, 0, 0, POSIX_FADV_SEQUENTIAL);
  }
  if (!(f = malloc(sizeof(*f)))) {
    (void)close(fd);
    return XFER_ERR_NOMEM;
  }
  f->fd = fd;
  *of = f;
  return XFER_OK;
}
XferStatus xferPalFileWrapFd(XferPalFile **of, int fd, uint32_t fl) {
  XferPalFile *f;
  if (!of || fd < 0) {
    return XFER_ERR_INVALID_ARG;
  }
  *of = NULL;
  if (fl & XFER_OPEN_SEQUENTIAL) {
    (void)posix_fadvise(fd, 0, 0, POSIX_FADV_SEQUENTIAL);
  }
  if (!(f = malloc(sizeof(*f)))) {
    (void)close(fd);
    return XFER_ERR_NOMEM;
  }
  f->fd = fd;
  *of = f;
  return XFER_OK;
}
void xferPalFileClose(XferPalFile *f) {
  if (f) {
    if (f->fd >= 0) {
      (void)close(f->fd);
    }
    free(f);
  }
}
XferStatus xferPalIoCtxCreate(XferPalIoCtx **oc) {
  *oc = calloc(1, 1);
  return *oc ? XFER_OK : XFER_ERR_NOMEM;
}
void xferPalIoCtxDestroy(XferPalIoCtx *c) {
  free(c);
}
XferStatus xferPalFilePread(XferPalFile *f, size_t *or_, uint8_t *ob, size_t len, uint64_t off,
                            XferPalIoCtx *ic) {
  size_t d = 0;
  (void)ic;
  if (!f || !or_ || (!ob && len)) {
    return XFER_ERR_INVALID_ARG;
  }
  while (d < len) {
    ssize_t r = pread(f->fd, ob + d, len - d, (off_t)(off + d));
    if (r < 0) {
      if (errno == EINTR) {
        continue;
      }
      *or_ = d;
      return xferPalMapErrno(errno);
    }
    if (!r) {
      break;
    }
    d += (size_t)r;
  }
  *or_ = d;
  return XFER_OK;
}
XferStatus xferPalFilePwrite(XferPalFile *f, size_t *ow, const uint8_t *ib, size_t len,
                             uint64_t off, XferPalIoCtx *ic) {
  size_t d = 0;
  (void)ic;
  if (!f || !ow || (!ib && len)) {
    return XFER_ERR_INVALID_ARG;
  }
  while (d < len) {
    ssize_t w_ = pwrite(f->fd, ib + d, len - d, (off_t)(off + d));
    if (w_ < 0) {
      if (errno == EINTR) {
        continue;
      }
      *ow = d;
      return xferPalMapErrno(errno);
    }
    d += (size_t)w_;
  }
  *ow = d;
  return XFER_OK;
}
static void fStat(XferPalFileStat *o, const struct stat *st) {
  memset(o, 0, sizeof(*o));
  o->file_size = st->st_size > 0 ? (uint64_t)st->st_size : 0u;
  o->mtime_ns = (int64_t)st->st_mtim.tv_sec * INT64_C(1000000000) + (int64_t)st->st_mtim.tv_nsec;
  o->sector_size = st->st_blksize > 0 ? (uint32_t)st->st_blksize : 4096u;
  o->mode_flags = (uint16_t)(st->st_mode & 0777u);
  o->is_dir = S_ISDIR(st->st_mode);
  o->is_symlink = S_ISLNK(st->st_mode);
  o->is_regular = S_ISREG(st->st_mode);
}
XferStatus xferPalFileStatHandle(XferPalFile *f, XferPalFileStat *o) {
  struct stat st;
  if (!f || !o || fstat(f->fd, &st) != 0) {
    return xferPalMapErrno(errno);
  }
  fStat(o, &st);
  return XFER_OK;
}
XferStatus xferPalPathStat(const char *p, bool flw, XferPalFileStat *o) {
  struct stat st;
  if (!p || !o || (flw ? stat(p, &st) : lstat(p, &st)) != 0) {
    return xferPalMapErrno(errno);
  }
  fStat(o, &st);
  return XFER_OK;
}
XferStatus xferPalFilePrealloc(XferPalFile *f, uint64_t sz, bool sp) {
  (void)sp;
  if (!f) {
    return XFER_ERR_INVALID_ARG;
  }
  if (!sz) {
    return XFER_OK;
  }
  if (fallocate(f->fd, 0, 0, (off_t)sz) != 0) {
    if (errno == EOPNOTSUPP || errno == ENOSYS || errno == EINVAL || errno == EACCES ||
        errno == EPERM) {
      return ftruncate(f->fd, (off_t)sz) == 0 ? XFER_OK : xferPalMapErrno(errno);
    }
    return xferPalMapErrno(errno);
  }
  return XFER_OK;
}
XferStatus xferPalFileTruncate(XferPalFile *f, uint64_t sz) {
  return (f && ftruncate(f->fd, (off_t)sz) == 0) ? XFER_OK : xferPalMapErrno(errno);
}
void xferPalFileFlushRangeAsync(XferPalFile *f, uint64_t o, uint64_t l) {
  if (f && l) {
    (void)sync_file_range(f->fd, (off_t)o, (off_t)l, SYNC_FILE_RANGE_WRITE);
  }
}
void xferPalFileDropCache(XferPalFile *f, uint64_t o, uint64_t l) {
  if (f && l) {
    (void)posix_fadvise(f->fd, (off_t)o, (off_t)l, POSIX_FADV_DONTNEED);
  }
}
XferStatus xferPalFileSync(XferPalFile *f) {
  if (!f) {
    return XFER_ERR_INVALID_ARG;
  }
  while (fsync(f->fd) != 0) {
    if (errno == EINTR) {
      continue;
    }
    return xferPalMapErrno(errno);
  }
  return XFER_OK;
}
XferStatus xferPalFileSetMtime(XferPalFile *f, int64_t ns) {
  struct timespec t[2] = {{0, UTIME_OMIT},
                          {(time_t)(ns / INT64_C(1000000000)), (long)(ns % INT64_C(1000000000))}};
  if (!f) {
    return XFER_ERR_INVALID_ARG;
  }
  if (t[1].tv_nsec < 0) {
    t[1].tv_nsec += 1000000000L;
    t[1].tv_sec--;
  }
  return futimens(f->fd, t) == 0 ? XFER_OK : xferPalMapErrno(errno);
}
XferStatus xferPalFileRenameAtomic(const char *s, const char *d, bool wt) {
  (void)wt;
  return (s && d && rename(s, d) == 0) ? XFER_OK : xferPalMapErrno(errno);
}
XferStatus xferPalFileRemove(const char *p) {
  return (p && unlink(p) == 0) ? XFER_OK : xferPalMapErrno(errno);
}
intptr_t xferPalFileNativeHandle(const XferPalFile *f) {
  return f ? (intptr_t)f->fd : (intptr_t)-1;
}
