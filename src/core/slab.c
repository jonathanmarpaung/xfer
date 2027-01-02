#include "slab.h"

#include "compress.h"
#include "hash.h"
#include "math_safe.h"
#include "mem_safe.h"

#include <string.h>
XferStatus xferSlabPrepareSend(XferSlabHeader *oh, uint8_t **owp, const XferSlabDesc *d,
                               uint8_t *rb, uint8_t *sb, size_t sc, const XferSlabPrepOpts *o) {
  uint8_t fl = 0u;
  uint64_t hv = 0u;
  uint32_t ws = 0u;
  uint8_t *wp = rb;
  if (!oh || !owp || !d || !rb || !d->raw_size || !o) {
    return XFER_ERR_INVALID_ARG;
  }
  memset(oh, 0, sizeof(*oh));
  if (d->is_last_chunk) {
    fl |= XFER_SLAB_FLAG_LAST_CHUNK;
  }
  if (d->slab_type == 1 && o->allow_zero_block && xferMemIsAllZero(rb, d->raw_size)) {
    fl |= XFER_SLAB_FLAG_ZERO_BLOCK;
    ws = 0u;
    wp = NULL;
  } else {
    ws = d->raw_size;
    if (o->skip_hash) {
      fl |= XFER_SLAB_FLAG_NO_HASH;
    } else {
      hv = xferHash64(rb, d->raw_size);
    }
    if (o->enable_lz4 && (!o->skip_hash || o->aead_protected) && sb && sc &&
        xferMathShouldCompress(rb, d->raw_size, o->entropy_threshold)) {
      size_t cl = 0u;
      if (xferCompressTryLz4(&cl, sb, sc, rb, d->raw_size, XFER_COMPRESS_MIN_GAIN_PCT) == XFER_OK &&
          cl && cl < d->raw_size) {
        fl |= XFER_SLAB_FLAG_LZ4;
        ws = (uint32_t)cl;
        wp = sb;
      }
    }
  }
  oh->slab_type = d->slab_type;
  oh->flags = fl;
  oh->channel_id = d->channel_id;
  oh->file_id = d->file_id;
  oh->block_index = d->block_index;
  oh->raw_size = d->raw_size;
  oh->wire_size = ws;
  oh->slab_seq = d->slab_seq;
  oh->raw_xxh3 = hv;
  oh->file_offset = d->file_offset;
  *owp = wp;
  return XFER_OK;
}
XferStatus xferSlabVerifyAndDecode(const XferSlabHeader *h, uint8_t *orb, size_t rc,
                                   const uint8_t *iwb, size_t wl) {
  if (!h || rc < h->raw_size) {
    return XFER_ERR_INVALID_ARG;
  }
  if (h->flags & XFER_SLAB_FLAG_ZERO_BLOCK) {
    return wl == 0u ? XFER_OK : XFER_ERR_PROTO_MALFORMED;
  }
  if (!orb || !iwb || wl != h->wire_size) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  if (h->flags & XFER_SLAB_FLAG_LZ4) {
    XferStatus st = xferDecompressLz4(orb, h->raw_size, iwb, wl);
    if (st != XFER_OK) {
      return st;
    }
  } else if (orb != iwb) {
    memcpy(orb, iwb, wl);
  }

  return (!(h->flags & XFER_SLAB_FLAG_NO_HASH) && xferHash64(orb, h->raw_size) != h->raw_xxh3)
           ? XFER_ERR_PROTO_CHECKSUM
           : XFER_OK;
}
void xferBundlePackInit(XferBundlePacker *p, uint8_t *b, uint32_t c) {
  if (p) {
    memset(p, 0, sizeof(*p));
    p->buf = b;
    p->capacity = c;
  }
}
XferStatus xferBundlePackReserve(XferBundlePacker *p, uint8_t **op, uint32_t fid, uint32_t fsz) {
  uint32_t nd = 0u;
  if (!p || !op || !p->buf || p->has_pending || !fid || !fsz) {
    return XFER_ERR_INVALID_ARG;
  }
  if (xferSafeAddU32(&nd, 8u, fsz) != XFER_OK) {
    return XFER_ERR_OVERFLOW;
  }
  if (nd > p->capacity - p->cursor) {
    return XFER_ERR_BUFFER_TOO_SMALL;
  }
  xferPutLe32(p->buf + p->cursor, fid);
  xferPutLe32(p->buf + p->cursor + 4, fsz);
  p->pending_off = p->cursor;
  p->pending_size = nd;
  p->has_pending = true;
  *op = p->buf + p->cursor + 8u;
  return XFER_OK;
}
void xferBundlePackCommit(XferBundlePacker *p) {
  if (p && p->has_pending) {
    p->cursor += p->pending_size;
    p->entry_count++;
    p->has_pending = false;
    p->pending_size = 0u;
  }
}
void xferBundlePackAbort(XferBundlePacker *p) {
  if (p && p->has_pending) {
    p->cursor = p->pending_off;
    p->has_pending = false;
    p->pending_size = 0u;
  }
}
void xferBundleReadInit(XferBundleReader *r, const uint8_t *b, uint32_t rs, uint32_t ec) {
  if (r) {
    r->buf = b;
    r->raw_size = rs;
    r->cursor = 0u;
    r->expected_count = ec;
    r->read_count = 0u;
  }
}
XferStatus xferBundleReadNext(XferBundleReader *r, uint32_t *ofid, const uint8_t **od,
                              uint32_t *ofsz) {
  uint32_t fid, fsz, nd = 0u;
  if (!r || !ofid || !od || !ofsz) {
    return XFER_ERR_INVALID_ARG;
  }
  if (r->read_count == r->expected_count) {
    return r->cursor == r->raw_size ? XFER_ERR_WOULD_BLOCK : XFER_ERR_PROTO_MALFORMED;
  }
  if (!r->buf || r->raw_size - r->cursor < 8u) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  fid = xferGetLe32(r->buf + r->cursor);
  fsz = xferGetLe32(r->buf + r->cursor + 4);
  if (!fid || !fsz || xferSafeAddU32(&nd, 8u, fsz) != XFER_OK || nd > r->raw_size - r->cursor) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  *ofid = fid;
  *od = r->buf + r->cursor + 8u;
  *ofsz = fsz;
  r->cursor += nd;
  r->read_count++;
  return XFER_OK;
}
