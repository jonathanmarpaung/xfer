#include "codec.h"
#include "manifest.h"
#include "path_safe.h"

#include <stddef.h>
#include <stdint.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  XferManifestMeta meta;
  XferManifest *m = NULL;
  if (size < 40u) {
    return 0;
  }
  if (xferCodecDecodeManifestMeta(&meta, data, 40u) != XFER_OK) {
    return 0;
  }
  if (meta.total_manifest_raw > 1048576u || meta.chunk_count > 16u || meta.dir_count > 4096u ||
      meta.file_count > 4096u) {
    return 0;
  }
  if (xferManifestBeginParse(&m, &meta, XFER_SLAB_DEFAULT_BYTES, false, 1048576u,
                             XFER_PATH_POSIX) == XFER_OK) {
    (void)xferManifestFeedChunk(m, 0u, data + 40u, size - 40u);
    (void)xferManifestFinishParse(m);
    xferManifestDestroy(m);
  }
  return 0;
}
