#ifndef XFER_INTERNAL_PAL_H
#define XFER_INTERNAL_PAL_H
#include "xfer/status.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct XferPalThread XferPalThread;
typedef struct XferPalMutex XferPalMutex;
typedef struct XferPalCond XferPalCond;
typedef struct XferPalCancel XferPalCancel;
typedef struct XferPalFile XferPalFile;
typedef struct XferPalIoCtx XferPalIoCtx;
typedef struct XferPalDirScan XferPalDirScan;
typedef struct XferPalDirCache XferPalDirCache;
typedef struct XferPalSleepToken XferPalSleepToken;
typedef int (*XferPalThreadFn)(void *arg);
typedef enum {
  XFER_OPEN_READ = (1u << 0),
  XFER_OPEN_WRITE = (1u << 1),
  XFER_OPEN_CREATE = (1u << 2),
  XFER_OPEN_TRUNC = (1u << 3),
  XFER_OPEN_CONCURRENT = (1u << 4),
  XFER_OPEN_SEQUENTIAL = (1u << 5),
  XFER_OPEN_DIRECT = (1u << 6),
  XFER_OPEN_SHARE_READ_ONLY = (1u << 7),
  XFER_OPEN_NO_FOLLOW = (1u << 8),
  XFER_OPEN_PRIVATE_MODE = (1u << 9)
} XferOpenFlags;
typedef struct {
  uint64_t file_size;
  int64_t mtime_ns;
  uint32_t sector_size;
  uint16_t mode_flags;
  bool is_dir, is_symlink, is_regular;
} XferPalFileStat;
typedef struct {
  char name[256];
  bool is_dir, is_symlink, is_regular;
  uint64_t file_size;
  int64_t mtime_ns;
} XferPalDirEntry;
XferStatus xferPalInit(void);
void xferPalShutdown(void);
uint64_t xferPalMonoNs(void);
void xferPalSleepMs(uint32_t ms);
void xferPalCpuCoreCount(uint32_t *op, uint32_t *ol);
XferStatus xferPalRandomBytes(uint8_t *ob, size_t len);
XferStatus xferPalSleepInhibitAcquire(XferPalSleepToken **ot);
void xferPalSleepInhibitRelease(XferPalSleepToken *t);
uint8_t xferPalOsKind(void);
XferStatus xferPalThreadCreate(XferPalThread **ot, XferPalThreadFn fn, void *arg, const char *nm);
XferStatus xferPalThreadJoin(XferPalThread *t, int *orc);
uint64_t xferPalCurrentThreadId(void);
XferStatus xferPalMutexCreate(XferPalMutex **om);
void xferPalMutexDestroy(XferPalMutex *m);
void xferPalMutexLock(XferPalMutex *m);
void xferPalMutexUnlock(XferPalMutex *m);
XferStatus xferPalCondCreate(XferPalCond **oc);
void xferPalCondDestroy(XferPalCond *c);
XferStatus xferPalCondWaitTimeout(XferPalCond *c, XferPalMutex *m, uint32_t ms);
void xferPalCondSignal(XferPalCond *c);
void xferPalCondBroadcast(XferPalCond *c);
XferStatus xferPalCancelCreate(XferPalCancel **oc);
void xferPalCancelDestroy(XferPalCancel *c);
void xferPalCancelTrigger(XferPalCancel *c);
void xferPalCancelReset(XferPalCancel *c);
bool xferPalCancelIsTriggered(const XferPalCancel *c);
XferStatus xferPalFileOpen(XferPalFile **of, const char *p, uint32_t fl);
XferStatus xferPalFileWrapFd(XferPalFile **of, int fd, uint32_t fl);
void xferPalFileClose(XferPalFile *f);
XferStatus xferPalIoCtxCreate(XferPalIoCtx **oc);
void xferPalIoCtxDestroy(XferPalIoCtx *c);
XferStatus xferPalFilePread(XferPalFile *f, size_t *or_, uint8_t *ob, size_t len, uint64_t off,
                            XferPalIoCtx *ic);
XferStatus xferPalFilePwrite(XferPalFile *f, size_t *ow, const uint8_t *ib, size_t len,
                             uint64_t off, XferPalIoCtx *ic);
XferStatus xferPalFileStatHandle(XferPalFile *f, XferPalFileStat *o);
XferStatus xferPalPathStat(const char *p, bool flw, XferPalFileStat *o);
XferStatus xferPalFilePrealloc(XferPalFile *f, uint64_t sz, bool sp);
XferStatus xferPalFileTruncate(XferPalFile *f, uint64_t sz);
void xferPalFileFlushRangeAsync(XferPalFile *f, uint64_t o, uint64_t l);
void xferPalFileDropCache(XferPalFile *f, uint64_t o, uint64_t l);
XferStatus xferPalFileSync(XferPalFile *f);
XferStatus xferPalFileSetMtime(XferPalFile *f, int64_t ns);
XferStatus xferPalFileRenameAtomic(const char *s, const char *d, bool wt);
XferStatus xferPalFileRemove(const char *p);
intptr_t xferPalFileNativeHandle(const XferPalFile *f);
XferStatus xferPalDirCreate(const char *p, bool priv);
XferStatus xferPalDirCreateRecursive(const char *p, bool priv);
XferStatus xferPalDirRemoveEmpty(const char *p);
XferStatus xferPalDirSync(const char *p);
XferStatus xferPalDiskFreeSpace(uint64_t *of, uint64_t *ot, const char *p);
XferStatus xferPalDirScanOpen(XferPalDirScan **os, const char *d);
XferStatus xferPalDirScanNext(XferPalDirScan *s, XferPalDirEntry *e, bool *done);
void xferPalDirScanClose(XferPalDirScan *s);
XferStatus xferPalDirCacheCreate(XferPalDirCache **oc, size_t me);
void xferPalDirCacheDestroy(XferPalDirCache *c);
XferStatus xferPalDirCacheOpenFile(XferPalDirCache *c, const char *d, const char *l, uint32_t fl,
                                   XferPalFile **of);
#endif
