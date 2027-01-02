#include "codec.h"

#include "xfer/version.h"

#include <string.h>
void xferPutLe16(uint8_t *d, uint16_t v) {
  d[0] = (uint8_t)v;
  d[1] = (uint8_t)(v >> 8);
}
void xferPutLe32(uint8_t *d, uint32_t v) {
  d[0] = (uint8_t)v;
  d[1] = (uint8_t)(v >> 8);
  d[2] = (uint8_t)(v >> 16);
  d[3] = (uint8_t)(v >> 24);
}
void xferPutLe64(uint8_t *d, uint64_t v) {
  size_t i;
  for (i = 0; i < 8; ++i) {
    d[i] = (uint8_t)(v >> (i * 8u));
  }
}
uint16_t xferGetLe16(const uint8_t *s) {
  return (uint16_t)((uint16_t)s[0] | ((uint16_t)s[1] << 8));
}
uint32_t xferGetLe32(const uint8_t *s) {
  return (uint32_t)s[0] | ((uint32_t)s[1] << 8) | ((uint32_t)s[2] << 16) | ((uint32_t)s[3] << 24);
}
uint64_t xferGetLe64(const uint8_t *s) {
  uint64_t v = 0;
  size_t i;
  for (i = 0; i < 8; ++i) {
    v |= (uint64_t)s[i] << (i * 8u);
  }
  return v;
}
uint32_t xferEffectiveSmallThreshold(uint32_t ss) {
  uint32_t q = ss / 4u;
  return q < 1048576u ? q : 1048576u;
}

XferStatus xferCodecEncodeControl(uint8_t *o, size_t c, const XferControlHeader *h) {
  if (!o || !h || c < 16u || (h->flags & (~XFER_CTRL_FLAG_MASK & 0xFFu)) ||
      h->payload_len > XFER_MAX_CTRL_PAYLOAD) {
    return XFER_ERR_INVALID_ARG;
  }
  xferPutLe32(o, XFER_MAGIC_FRAME);
  o[4] = h->msg_type;
  o[5] = h->flags;
  o[6] = h->proto_major;
  o[7] = h->proto_minor;
  xferPutLe32(o + 8, h->payload_len);
  xferPutLe32(o + 12, h->seq_no);
  return XFER_OK;
}
XferStatus xferCodecDecodeControl(XferControlHeader *h, const uint8_t *i, size_t l) {
  if (!h || !i || l < 16u) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  if (xferGetLe32(i) != XFER_MAGIC_FRAME) {
    return XFER_ERR_PROTO_BAD_MAGIC;
  }
  h->msg_type = i[4];
  h->flags = i[5];
  h->proto_major = i[6];
  h->proto_minor = i[7];
  h->payload_len = xferGetLe32(i + 8);
  h->seq_no = xferGetLe32(i + 12);
  if (h->proto_major != XFER_PROTO_MAJOR) {
    return XFER_ERR_PROTO_VERSION_MISMATCH;
  }
  if (h->flags & (~XFER_CTRL_FLAG_MASK & 0xFFu)) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  return h->payload_len > XFER_MAX_CTRL_PAYLOAD ? XFER_ERR_PROTO_TOO_LARGE : XFER_OK;
}
XferStatus xferCodecValidateSlabFlags(const XferSlabHeader *h, uint32_t ns) {
  bool lz, zr, ae, nh, ar;
  if (!h) {
    return XFER_ERR_INVALID_ARG;
  }
  if ((h->slab_type != 1 && h->slab_type != 2) || (h->flags & (~XFER_SLAB_FLAG_MASK & 0xFFu))) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  lz = (h->flags & XFER_SLAB_FLAG_LZ4) != 0;
  zr = (h->flags & XFER_SLAB_FLAG_ZERO_BLOCK) != 0;
  ae = (h->flags & XFER_SLAB_FLAG_AEAD) != 0;
  nh = (h->flags & XFER_SLAB_FLAG_NO_HASH) != 0;
  ar = (h->flags & XFER_SLAB_FLAG_AT_REST) != 0;
  if (!h->raw_size || h->raw_size > ns || h->wire_size > ns || !h->channel_id ||
      h->channel_id > XFER_MAX_DATA_CHANNELS || !h->slab_seq) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  if (zr && (lz || ar || h->slab_type == 2 || h->wire_size || h->raw_xxh3)) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  if (!zr && !lz && h->wire_size != h->raw_size) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  if (nh && ((!ae && lz) || h->raw_xxh3)) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  if (ar && (lz || h->slab_type != 1)) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  if (h->slab_type == 2 && (h->file_id || h->file_offset)) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  return XFER_OK;
}
XferStatus xferCodecEncodeSlab(uint8_t *o, size_t c, const XferSlabHeader *h) {
  if (!o || !h || c < 48u) {
    return XFER_ERR_INVALID_ARG;
  }
  xferPutLe32(o, XFER_MAGIC_FRAME);
  o[4] = h->slab_type;
  o[5] = h->flags;
  xferPutLe16(o + 6, h->channel_id);
  xferPutLe32(o + 8, h->file_id);
  xferPutLe32(o + 12, h->block_index);
  xferPutLe32(o + 16, h->raw_size);
  xferPutLe32(o + 20, h->wire_size);
  xferPutLe64(o + 24, h->slab_seq);
  xferPutLe64(o + 32, h->raw_xxh3);
  xferPutLe64(o + 40, h->file_offset);
  return XFER_OK;
}
XferStatus xferCodecDecodeSlab(XferSlabHeader *h, const uint8_t *i, size_t l, uint32_t ns) {
  if (!h || !i || l < 48u) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  if (xferGetLe32(i) != XFER_MAGIC_FRAME) {
    return XFER_ERR_PROTO_BAD_MAGIC;
  }
  h->slab_type = i[4];
  h->flags = i[5];
  h->channel_id = xferGetLe16(i + 6);
  h->file_id = xferGetLe32(i + 8);
  h->block_index = xferGetLe32(i + 12);
  h->raw_size = xferGetLe32(i + 16);
  h->wire_size = xferGetLe32(i + 20);
  h->slab_seq = xferGetLe64(i + 24);
  h->raw_xxh3 = xferGetLe64(i + 32);
  h->file_offset = xferGetLe64(i + 40);
  return xferCodecValidateSlabFlags(h, ns);
}
XferStatus xferCodecEncodeHello(uint8_t *o, size_t c, size_t *ow, const XferHelloPayload *p,
                                bool ack) {
  size_t fx = ack ? 48u : 32u;
  if (!o || !p || p->device_name_len > 128u) {
    return XFER_ERR_INVALID_ARG;
  }
  if (c < fx + p->device_name_len) {
    return XFER_ERR_BUFFER_TOO_SMALL;
  }
  memset(o, 0, fx);
  memcpy(o, p->session_id, 16u);
  xferPutLe32(o + 16, p->cap_flags);
  xferPutLe32(o + 20, p->slab_size);
  xferPutLe16(o + 24, p->max_channels);
  o[26] = p->min_proto_minor;
  o[27] = p->crypto_mode;
  xferPutLe16(o + 30, p->device_name_len);
  if (ack) {
    memcpy(o + 32, p->bind_token, 16u);
  }
  if (p->device_name_len) {
    memcpy(o + fx, p->device_name, p->device_name_len);
  }
  if (ow) {
    *ow = fx + p->device_name_len;
  }
  return XFER_OK;
}
XferStatus xferCodecDecodeHello(XferHelloPayload *p, const uint8_t *i, size_t l, bool ack) {
  size_t fx = ack ? 48u : 32u;
  if (!p || !i || l < fx) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  memset(p, 0, sizeof(*p));
  memcpy(p->session_id, i, 16u);
  p->cap_flags = xferGetLe32(i + 16);
  p->slab_size = xferGetLe32(i + 20);
  p->max_channels = xferGetLe16(i + 24);
  p->min_proto_minor = i[26];
  p->crypto_mode = i[27];
  if (xferGetLe16(i + 28)) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  p->device_name_len = xferGetLe16(i + 30);
  if (p->device_name_len > 128u || l != fx + p->device_name_len) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  if (ack) {
    memcpy(p->bind_token, i + 32, 16u);
  }
  if (p->device_name_len) {
    memcpy(p->device_name, i + fx, p->device_name_len);
  }
  return XFER_OK;
}
XferStatus xferCodecEncodeDataBind(uint8_t *o, size_t c, const XferDataBind *b) {
  if (!o || !b || c < 40u) {
    return XFER_ERR_INVALID_ARG;
  }
  xferPutLe32(o, XFER_MAGIC_DATA_BIND);
  xferPutLe16(o + 4, b->channel_id);
  o[6] = b->lane;
  o[7] = 0u;
  memcpy(o + 8, b->session_id, 16u);
  memcpy(o + 24, b->bind_token, 16u);
  return XFER_OK;
}
XferStatus xferCodecDecodeDataBind(XferDataBind *b, const uint8_t *i, size_t l) {
  if (!b || !i || l < 40u) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  if (xferGetLe32(i) != XFER_MAGIC_DATA_BIND) {
    return XFER_ERR_PROTO_BAD_MAGIC;
  }
  b->channel_id = xferGetLe16(i + 4);
  b->lane = i[6];
  if (i[7] || !b->channel_id || b->channel_id > 8u || (b->lane != 1u && b->lane != 2u)) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  memcpy(b->session_id, i + 8, 16u);
  memcpy(b->bind_token, i + 24, 16u);
  return XFER_OK;
}
XferStatus xferCodecEncodeDataAck(uint8_t *o, size_t c, int32_t sc) {
  if (!o || c < 8u) {
    return XFER_ERR_INVALID_ARG;
  }
  xferPutLe32(o, XFER_MAGIC_DATA_ACK);
  xferPutLe32(o + 4, (uint32_t)sc);
  return XFER_OK;
}
XferStatus xferCodecDecodeDataAck(int32_t *os, const uint8_t *i, size_t l) {
  if (!os || !i || l < 8u) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  if (xferGetLe32(i) != XFER_MAGIC_DATA_ACK) {
    return XFER_ERR_PROTO_BAD_MAGIC;
  }
  *os = (int32_t)xferGetLe32(i + 4);
  return XFER_OK;
}
XferStatus xferCodecEncodeManifestMeta(uint8_t *o, size_t c, const XferManifestMeta *m) {
  if (!o || !m || c < 40u) {
    return XFER_ERR_INVALID_ARG;
  }
  xferPutLe32(o, m->dir_count);
  xferPutLe32(o + 4, m->file_count);
  xferPutLe32(o + 8, m->total_large_blocks);
  xferPutLe32(o + 12, m->chunk_count);
  xferPutLe64(o + 16, m->total_manifest_raw);
  xferPutLe64(o + 24, m->total_data_bytes);
  xferPutLe64(o + 32, m->manifest_xxh3);
  return XFER_OK;
}
XferStatus xferCodecDecodeManifestMeta(XferManifestMeta *m, const uint8_t *i, size_t l) {
  if (!m || !i || l != 40u) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  m->dir_count = xferGetLe32(i);
  m->file_count = xferGetLe32(i + 4);
  m->total_large_blocks = xferGetLe32(i + 8);
  m->chunk_count = xferGetLe32(i + 12);
  m->total_manifest_raw = xferGetLe64(i + 16);
  m->total_data_bytes = xferGetLe64(i + 24);
  m->manifest_xxh3 = xferGetLe64(i + 32);
  return m->total_manifest_raw > XFER_MANIFEST_HARD_MAX_BYTES ? XFER_ERR_PROTO_TOO_LARGE : XFER_OK;
}
XferStatus xferCodecEncodeManifestChunkHdr(uint8_t *o, size_t c, const XferManifestChunkHdr *h) {
  if (!o || !h || c < 20u) {
    return XFER_ERR_INVALID_ARG;
  }
  xferPutLe32(o, h->chunk_index);
  xferPutLe32(o + 4, h->raw_size);
  xferPutLe32(o + 8, h->wire_size);
  xferPutLe64(o + 12, h->chunk_xxh3);
  return XFER_OK;
}
XferStatus xferCodecDecodeManifestChunkHdr(XferManifestChunkHdr *h, const uint8_t *i, size_t l,
                                           uint32_t mc) {
  if (!h || !i || l < 20u) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  h->chunk_index = xferGetLe32(i);
  h->raw_size = xferGetLe32(i + 4);
  h->wire_size = xferGetLe32(i + 8);
  h->chunk_xxh3 = xferGetLe64(i + 12);
  return (!h->raw_size || h->raw_size > mc || h->wire_size > mc || l != 20u + (size_t)h->wire_size)
           ? XFER_ERR_PROTO_MALFORMED
           : XFER_OK;
}
XferStatus xferCodecEncodeResumeHdr(uint8_t *o, size_t c, const XferResumeBitmapHdr *h) {
  if (!o || !h || c < 16u || (h->bit_offset & 7u)) {
    return XFER_ERR_INVALID_ARG;
  }
  o[0] = h->bitmap_kind;
  o[1] = o[2] = o[3] = 0u;
  xferPutLe32(o + 4, h->total_bits);
  xferPutLe32(o + 8, h->bit_offset);
  xferPutLe32(o + 12, h->data_len);
  return XFER_OK;
}
XferStatus xferCodecDecodeResumeHdr(XferResumeBitmapHdr *h, const uint8_t *i, size_t l) {
  if (!h || !i || l < 16u || i[1] || i[2] || i[3]) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  h->bitmap_kind = i[0];
  h->total_bits = xferGetLe32(i + 4);
  h->bit_offset = xferGetLe32(i + 8);
  h->data_len = xferGetLe32(i + 12);
  return ((h->bitmap_kind != 1 && h->bitmap_kind != 2) || (h->bit_offset & 7u) ||
          l != 16u + (size_t)h->data_len)
           ? XFER_ERR_PROTO_MALFORMED
           : XFER_OK;
}
XferStatus xferCodecEncodeProgressAck(uint8_t *o, size_t c, const XferProgressAck *p) {
  if (!o || !p || c < 16u) {
    return XFER_ERR_INVALID_ARG;
  }
  xferPutLe64(o, p->bytes_acked);
  xferPutLe32(o + 8, p->files_acked);
  xferPutLe32(o + 12, p->large_blocks_acked);
  return XFER_OK;
}
XferStatus xferCodecDecodeProgressAck(XferProgressAck *p, const uint8_t *i, size_t l) {
  if (!p || !i || l != 16u) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  p->bytes_acked = xferGetLe64(i);
  p->files_acked = xferGetLe32(i + 8);
  p->large_blocks_acked = xferGetLe32(i + 12);
  return XFER_OK;
}
XferStatus xferCodecEncodeError(uint8_t *o, size_t c, size_t *ow, const XferErrorPayload *e) {
  if (!o || !e || e->msg_len > 256u) {
    return XFER_ERR_INVALID_ARG;
  }
  if (c < 16u + e->msg_len) {
    return XFER_ERR_BUFFER_TOO_SMALL;
  }
  xferPutLe32(o, (uint32_t)e->status_code);
  xferPutLe32(o + 4, e->related_file_id);
  xferPutLe32(o + 8, e->related_block_idx);
  xferPutLe16(o + 12, e->msg_len);
  xferPutLe16(o + 14, 0u);
  if (e->msg_len) {
    memcpy(o + 16, e->msg, e->msg_len);
  }
  if (ow) {
    *ow = 16u + e->msg_len;
  }
  return XFER_OK;
}
XferStatus xferCodecDecodeError(XferErrorPayload *e, const uint8_t *i, size_t l) {
  if (!e || !i || l < 16u) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  memset(e, 0, sizeof(*e));
  e->status_code = (int32_t)xferGetLe32(i);
  e->related_file_id = xferGetLe32(i + 4);
  e->related_block_idx = xferGetLe32(i + 8);
  e->msg_len = xferGetLe16(i + 12);
  if (xferGetLe16(i + 14) || e->msg_len > 256u || l != 16u + e->msg_len) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  if (e->msg_len) {
    memcpy(e->msg, i + 16, e->msg_len);
  }
  return XFER_OK;
}
XferStatus xferCodecEncodeFileSkipped(uint8_t *o, size_t c, const XferFileSkipped *f) {
  if (!o || !f || c < 12u) {
    return XFER_ERR_INVALID_ARG;
  }
  xferPutLe32(o, f->file_id);
  xferPutLe32(o + 4, (uint32_t)f->status_code);
  xferPutLe32(o + 8, 0u);
  return XFER_OK;
}
XferStatus xferCodecDecodeFileSkipped(XferFileSkipped *f, const uint8_t *i, size_t l) {
  if (!f || !i || l != 12u || xferGetLe32(i + 8)) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  f->file_id = xferGetLe32(i);
  f->status_code = (int32_t)xferGetLe32(i + 4);
  return XFER_OK;
}
XferStatus xferCodecEncodeSenderDrained(uint8_t *o, size_t c, const XferSenderDrained *d) {
  if (!o || !d || c < 16u) {
    return XFER_ERR_INVALID_ARG;
  }
  xferPutLe64(o, d->total_slabs_sent);
  xferPutLe32(o + 8, d->large_blocks_sent);
  xferPutLe32(o + 12, d->files_skipped);
  return XFER_OK;
}
XferStatus xferCodecDecodeSenderDrained(XferSenderDrained *d, const uint8_t *i, size_t l) {
  if (!d || !i || l != 16u) {
    return XFER_ERR_PROTO_MALFORMED;
  }
  d->total_slabs_sent = xferGetLe64(i);
  d->large_blocks_sent = xferGetLe32(i + 8);
  d->files_skipped = xferGetLe32(i + 12);
  return XFER_OK;
}
