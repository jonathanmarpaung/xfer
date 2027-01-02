#include "codec.h"
#include "xenc.h"

#include <stddef.h>
#include <stdint.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  XferControlHeader ch;
  XferSlabHeader sh;
  XferHelloPayload hp;
  XferDataBind db;
  XferManifestMeta mm;
  XferManifestChunkHdr mch;
  XferResumeBitmapHdr rh;
  XferErrorPayload ep;
  XferXencHeader xh;
  int32_t ack = 0;
  (void)xferCodecDecodeControl(&ch, data, size);
  (void)xferCodecDecodeSlab(&sh, data, size, XFER_SLAB_MAX_BYTES);
  (void)xferCodecDecodeHello(&hp, data, size, false);
  (void)xferCodecDecodeHello(&hp, data, size, true);
  (void)xferCodecDecodeDataBind(&db, data, size);
  (void)xferCodecDecodeDataAck(&ack, data, size);
  (void)xferCodecDecodeManifestMeta(&mm, data, size);
  (void)xferCodecDecodeManifestChunkHdr(&mch, data, size, XFER_SLAB_DEFAULT_BYTES);
  (void)xferCodecDecodeResumeHdr(&rh, data, size);
  (void)xferCodecDecodeError(&ep, data, size);
  if (size >= XFER_XENC_HDR_SIZE) {
    (void)xferXencDecodeHeader(&xh, data, 0u);
  }
  return 0;
}
