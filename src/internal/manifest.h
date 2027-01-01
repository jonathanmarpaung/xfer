#ifndef XFER_INTERNAL_MANIFEST_H
#define XFER_INTERNAL_MANIFEST_H
#include "codec.h"

#include "xfer/status.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define XFER_MANIFEST_DIR_HDR_SIZE 10u
#define XFER_MANIFEST_FILE_HDR_SIZE 36u
typedef struct {
  uint32_t dir_id, parent_dir_id;
  uint16_t name_len;
  uint8_t depth;
  char *name;
} XferDirEntry;
typedef struct {
  uint32_t file_id, parent_dir_id;
  uint64_t file_size;
  int64_t mtime_ns;
  uint16_t mode_flags, name_len;
  uint32_t first_block_idx, block_count;
  char *name;
} XferFileEntry;
typedef struct XferManifest XferManifest;
XferStatus xferManifestCreate(XferManifest **om, uint32_t ss, bool ar, size_t mm);
void xferManifestDestroy(XferManifest *m);
XferStatus xferManifestAddDir(XferManifest *m, uint32_t *odid, uint32_t pid, const char *nm,
                              uint16_t nl);
XferStatus xferManifestAddFile(XferManifest *m, uint32_t *ofid, uint32_t pid, const char *nm,
                               uint16_t nl, uint64_t fsz, int64_t mt, uint16_t mf);
XferStatus xferManifestFinalize(XferManifest *m, XferManifestMeta *om);
XferStatus xferManifestWriteNextChunk(XferManifest *m, uint8_t *cb, size_t cc, size_t *orl,
                                      uint32_t *oci, bool *od);
XferStatus xferManifestBeginParse(XferManifest **om, const XferManifestMeta *meta, uint32_t ss,
                                  bool ar, size_t mm, uint32_t osf);
XferStatus xferManifestFeedChunk(XferManifest *m, uint32_t ci, const uint8_t *rb, size_t rl);
XferStatus xferManifestFinishParse(XferManifest *m);
uint32_t xferManifestDirCount(const XferManifest *m);
uint32_t xferManifestFileCount(const XferManifest *m);
uint32_t xferManifestTotalLargeBlocks(const XferManifest *m);
uint64_t xferManifestTotalDataBytes(const XferManifest *m);
uint64_t xferManifestHash64(const XferManifest *m);
uint32_t xferManifestSmallThreshold(const XferManifest *m);
const XferDirEntry *xferManifestGetDir(const XferManifest *m, uint32_t id);
const XferFileEntry *xferManifestGetFile(const XferManifest *m, uint32_t id);
XferStatus xferManifestBuildRelPath(const XferManifest *m, uint32_t pid, const char *leaf, char *ob,
                                    size_t oc, size_t *ol);
#endif
