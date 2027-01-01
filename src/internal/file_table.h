#ifndef XFER_INTERNAL_FILE_TABLE_H
#define XFER_INTERNAL_FILE_TABLE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "pal.h"
#include "xfer/status.h"
#define XFER_FILE_TABLE_DEFAULT_CAP 64u
typedef void (*XferFileEvictCb)(uint32_t file_id, void *user_data);
typedef struct XferOpenFileTable XferOpenFileTable;
XferStatus xferFileTableCreate(XferOpenFileTable **o, size_t cap, XferFileEvictCb cb, void *ud);
void xferFileTableDestroy(XferOpenFileTable *t);
XferStatus xferFileTableAcquire(XferOpenFileTable *t, XferPalFile **of, uint32_t fid, const char *p, uint32_t fl, uint64_t pre, bool wr, XferPalCancel *c);
void xferFileTableMarkDirty(XferOpenFileTable *t, uint32_t fid);
void xferFileTableRelease(XferOpenFileTable *t, uint32_t fid);
XferStatus xferFileTableCloseAndRemove(XferOpenFileTable *t, uint32_t fid, bool ds, bool sm, int64_t mt);
void xferFileTableSyncAllDirty(XferOpenFileTable *t, XferFileEvictCb cb, void *ud);
void xferFileTableWakeAll(XferOpenFileTable *t);
#endif
