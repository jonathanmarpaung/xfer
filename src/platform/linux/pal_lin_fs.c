#include "mem_safe.h"
#include "pal_lin_internal.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
struct XferPalDirScan {
  DIR *dir;
  int dfd;
};
typedef struct {
  int fd;
  uint64_t st;
  char p[512];
} DS;
struct XferPalDirCache {
  DS *sl;
  size_t me;
  uint64_t tk;
};
XferStatus xferPalDirCreate(const char *p, bool priv) {
  if (!p) {
    return XFER_ERR_INVALID_ARG;
  }
  return (mkdir(p, priv ? 0700 : 0755) == 0 || errno == EEXIST) ? XFER_OK : xferPalMapErrno(errno);
}
XferStatus xferPalDirCreateRecursive(const char *p, bool priv) {
  char t[4200];
  size_t l = 0, i;
  if (!p || !p[0]) {
    return XFER_ERR_INVALID_ARG;
  }
  if (xferStrCopy(t, sizeof(t), p, &l) != XFER_OK) {
    return XFER_ERR_BUFFER_TOO_SMALL;
  }
  for (i = 1; i < l; ++i) {
    if (t[i] == '/') {
      t[i] = '\0';
      (void)xferPalDirCreate(t, priv);
      t[i] = '/';
    }
  }
  return xferPalDirCreate(t, priv);
}
XferStatus xferPalDirRemoveEmpty(const char *p) {
  return (p && rmdir(p) == 0) ? XFER_OK : xferPalMapErrno(errno);
}
XferStatus xferPalDirSync(const char *p) {
  int fd;
  XferStatus st = XFER_OK;
  if (!p) {
    return XFER_ERR_INVALID_ARG;
  }
  if ((fd = open(p, O_RDONLY | O_DIRECTORY | O_CLOEXEC)) < 0) {
    return xferPalMapErrno(errno);
  }
  while (fsync(fd) != 0) {
    if (errno == EINTR) {
      continue;
    }
    st = xferPalMapErrno(errno);
    break;
  }
  (void)close(fd);
  return st;
}
XferStatus xferPalDiskFreeSpace(uint64_t *of, uint64_t *ot, const char *p) {
  struct statvfs v;
  if (!p || statvfs(p, &v) != 0) {
    return xferPalMapErrno(errno);
  }
  if (of) {
    *of = (uint64_t)v.f_bavail * v.f_frsize;
  }
  if (ot) {
    *ot = (uint64_t)v.f_blocks * v.f_frsize;
  }
  return XFER_OK;
}
XferStatus xferPalDirScanOpen(XferPalDirScan **os, const char *d) {
  DIR *dp;
  XferPalDirScan *s;
  if (!os || !d) {
    return XFER_ERR_INVALID_ARG;
  }
  *os = NULL;
  if (!(dp = opendir(d))) {
    return xferPalMapErrno(errno);
  }
  if (!(s = malloc(sizeof(*s)))) {
    (void)closedir(dp);
    return XFER_ERR_NOMEM;
  }
  s->dir = dp;
  s->dfd = dirfd(dp);
  *os = s;
  return XFER_OK;
}
XferStatus xferPalDirScanNext(XferPalDirScan *s, XferPalDirEntry *e, bool *done) {
  struct dirent *de;
  struct stat st;
  if (!s || !e || !done) {
    return XFER_ERR_INVALID_ARG;
  }
  *done = false;
  for (;;) {
    errno = 0;
    if (!(de = readdir(s->dir))) {
      if (errno) {
        return xferPalMapErrno(errno);
      }
      *done = true;
      return XFER_OK;
    }
    if (strcmp(de->d_name, ".") != 0 && strcmp(de->d_name, "..") != 0) {
      break;
    }
  }
  memset(e, 0, sizeof(*e));
  if (xferStrCopy(e->name, sizeof(e->name), de->d_name, NULL) != XFER_OK) {
    return XFER_ERR_PATH_UNSAFE;
  }
  if (fstatat(s->dfd, de->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0) {
    return xferPalMapErrno(errno);
  }
  e->is_dir = S_ISDIR(st.st_mode);
  e->is_symlink = S_ISLNK(st.st_mode);
  e->is_regular = S_ISREG(st.st_mode);
  e->file_size = st.st_size > 0 ? (uint64_t)st.st_size : 0u;
  e->mtime_ns = (int64_t)st.st_mtim.tv_sec * INT64_C(1000000000) + (int64_t)st.st_mtim.tv_nsec;
  return XFER_OK;
}
void xferPalDirScanClose(XferPalDirScan *s) {
  if (s) {
    (void)closedir(s->dir);
    free(s);
  }
}
XferStatus xferPalDirCacheCreate(XferPalDirCache **oc, size_t me) {
  XferPalDirCache *c;
  size_t i;
  if (!oc || !me || me > 256u) {
    return XFER_ERR_INVALID_ARG;
  }
  if (!(c = calloc(1, sizeof(*c)))) {
    return XFER_ERR_NOMEM;
  }
  if (!(c->sl = calloc(me, sizeof(DS)))) {
    free(c);
    return XFER_ERR_NOMEM;
  }
  for (i = 0; i < me; ++i) {
    c->sl[i].fd = -1;
  }
  c->me = me;
  *oc = c;
  return XFER_OK;
}
void xferPalDirCacheDestroy(XferPalDirCache *c) {
  size_t i;
  if (!c) {
    return;
  }
  for (i = 0; i < c->me; ++i) {
    if (c->sl[i].fd >= 0) {
      (void)close(c->sl[i].fd);
    }
  }
  free(c->sl);
  free(c);
}
XferStatus xferPalDirCacheOpenFile(XferPalDirCache *c, const char *d, const char *l, uint32_t fl,
                                   XferPalFile **of) {
  size_t i, v = 0;
  uint64_t old = UINT64_MAX;
  int dfd = -1, fd = -1, o = O_CLOEXEC | O_NOFOLLOW;
  XferPalFile *f;
  if (!c || !d || !l || !of) {
    return XFER_ERR_INVALID_ARG;
  }
  *of = NULL;
  if (strlen(d) >= 512u) {
    char full[4096];
    int n = snprintf(full, sizeof(full), "%s/%s", d, l);
    return (n > 0 && (size_t)n < sizeof(full)) ? xferPalFileOpen(of, full, fl | XFER_OPEN_NO_FOLLOW)
                                               : XFER_ERR_BUFFER_TOO_SMALL;
  }
  c->tk++;
  for (i = 0; i < c->me; ++i) {
    if (c->sl[i].fd >= 0 && strcmp(c->sl[i].p, d) == 0) {
      c->sl[i].st = c->tk;
      dfd = c->sl[i].fd;
      break;
    }
    if (c->sl[i].fd < 0) {
      v = i;
      old = 0;
    } else if (c->sl[i].st < old) {
      old = c->sl[i].st;
      v = i;
    }
  }
  if (dfd < 0) {
    if ((dfd = open(d, O_RDONLY | O_DIRECTORY | O_CLOEXEC)) < 0) {
      return xferPalMapErrno(errno);
    }
    if (c->sl[v].fd >= 0) {
      (void)close(c->sl[v].fd);
    }
    c->sl[v].fd = dfd;
    c->sl[v].st = c->tk;
    (void)xferStrCopy(c->sl[v].p, 512u, d, NULL);
  }
  o |= ((fl & XFER_OPEN_READ) && (fl & XFER_OPEN_WRITE))
         ? O_RDWR
         : ((fl & XFER_OPEN_WRITE) ? O_WRONLY : O_RDONLY);
  if (fl & XFER_OPEN_CREATE) {
    o |= O_CREAT;
  }
  if (fl & XFER_OPEN_TRUNC) {
    o |= O_TRUNC;
  }
  do {
    fd = openat(dfd, l, o, (fl & XFER_OPEN_PRIVATE_MODE) ? 0600 : 0644);
  } while (fd < 0 && errno == EINTR);
  if (fd < 0) {
    return xferPalMapErrno(errno);
  }
  if (!(f = malloc(sizeof(*f)))) {
    (void)close(fd);
    return XFER_ERR_NOMEM;
  }
  f->fd = fd;
  *of = f;
  return XFER_OK;
}
