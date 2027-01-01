#ifndef XFER_INTERNAL_CODEC_H
#define XFER_INTERNAL_CODEC_H
#include "xfer/status.h"
#include "xfer/types.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define XFER_MAGIC_FRAME 0x52454658u
#define XFER_MAGIC_DATA_BIND 0x42444658u
#define XFER_MAGIC_DATA_ACK 0x41444658u
#define XFER_MAGIC_STATE 0x54534658u
#define XFER_MAGIC_XENC 0x434E4558u
#define XFER_MAGIC_DISCOVERY 0x44534658u
#define XFER_CTRL_HDR_SIZE 16u
#define XFER_SLAB_HDR_SIZE 48u
#define XFER_DATA_BIND_SIZE 40u
#define XFER_DATA_ACK_SIZE 8u
#define XFER_AEAD_TAG_SIZE 16u
#define XFER_MAX_CTRL_PAYLOAD (16u * 1024u * 1024u)
#define XFER_MAX_DEVICE_NAME 128u
#define XFER_MAX_ERR_MSG 256u
#define XFER_SMALL_ENTRY_HDR_SIZE 8u
#define XFER_CTRL_FLAG_ENCRYPTED (1u << 0)
#define XFER_CTRL_FLAG_LZ4 (1u << 1)
#define XFER_CTRL_FLAG_MASK (XFER_CTRL_FLAG_ENCRYPTED | XFER_CTRL_FLAG_LZ4)
#define XFER_SLAB_FLAG_LZ4 (1u << 0)
#define XFER_SLAB_FLAG_ZERO_BLOCK (1u << 1)
#define XFER_SLAB_FLAG_AEAD (1u << 2)
#define XFER_SLAB_FLAG_LAST_CHUNK (1u << 3)
#define XFER_SLAB_FLAG_NO_HASH (1u << 4)
#define XFER_SLAB_FLAG_AT_REST (1u << 5)
#define XFER_SLAB_FLAG_MASK 0x3Fu
#define XFER_CAP_FLAG_LZ4 (1u << 0)
#define XFER_CAP_FLAG_RESUME (1u << 1)
#define XFER_CAP_FLAG_FAST_TCP (1u << 2)
#define XFER_CAP_FLAG_AT_REST (1u << 3)
typedef enum {
  XFER_MSG_HELLO = 0x01,
  XFER_MSG_HELLO_ACK = 0x02,
  XFER_MSG_AUTH_INIT = 0x03,
  XFER_MSG_AUTH_CONFIRM = 0x04,
  XFER_MSG_MANIFEST_META = 0x05,
  XFER_MSG_MANIFEST_CHUNK = 0x06,
  XFER_MSG_RESUME_BITMAP = 0x07,
  XFER_MSG_PAUSE = 0x08,
  XFER_MSG_RESUME = 0x09,
  XFER_MSG_CANCEL = 0x0A,
  XFER_MSG_PROGRESS_ACK = 0x0B,
  XFER_MSG_SESSION_DONE = 0x0C,
  XFER_MSG_ERROR = 0x0D,
  XFER_MSG_HEARTBEAT = 0x0E,
  XFER_MSG_FILE_SKIPPED = 0x0F,
  XFER_MSG_SENDER_DRAINED = 0x10,
  XFER_MSG_AUTH_RESP = 0x11,
  XFER_MSG_AUTH_REVEAL = 0x12,
  XFER_MSG_AT_REST_META = 0x13,
  XFER_MSG_AT_REST_RESUME = 0x14
} XferMsgType;
typedef enum { XFER_SLAB_LARGE_CHUNK = 1, XFER_SLAB_SMALL_BUNDLE = 2 } XferSlabType;
typedef struct {
  uint8_t msg_type, flags, proto_major, proto_minor;
  uint32_t payload_len, seq_no;
} XferControlHeader;
typedef struct {
  uint8_t slab_type, flags;
  uint16_t channel_id;
  uint32_t file_id, block_index, raw_size, wire_size;
  uint64_t slab_seq, raw_xxh3, file_offset;
} XferSlabHeader;
typedef struct {
  uint8_t session_id[16];
  uint32_t cap_flags, slab_size;
  uint16_t max_channels;
  uint8_t min_proto_minor, crypto_mode, bind_token[16];
  uint16_t device_name_len;
  char device_name[129];
} XferHelloPayload;
typedef struct {
  uint16_t channel_id;
  uint8_t lane, session_id[16], bind_token[16];
} XferDataBind;
typedef struct {
  uint32_t dir_count, file_count, total_large_blocks, chunk_count;
  uint64_t total_manifest_raw, total_data_bytes, manifest_xxh3;
} XferManifestMeta;
typedef struct {
  uint32_t chunk_index, raw_size, wire_size;
  uint64_t chunk_xxh3;
} XferManifestChunkHdr;
typedef struct {
  uint8_t bitmap_kind;
  uint32_t total_bits, bit_offset, data_len;
} XferResumeBitmapHdr;
typedef struct {
  uint64_t bytes_acked;
  uint32_t files_acked, large_blocks_acked;
} XferProgressAck;
typedef struct {
  int32_t status_code;
  uint32_t related_file_id, related_block_idx;
  uint16_t msg_len;
  char msg[257];
} XferErrorPayload;
typedef struct {
  uint32_t file_id;
  int32_t status_code;
} XferFileSkipped;
typedef struct {
  uint64_t total_slabs_sent;
  uint32_t large_blocks_sent, files_skipped;
} XferSenderDrained;
void xferPutLe16(uint8_t *d, uint16_t v);
void xferPutLe32(uint8_t *d, uint32_t v);
void xferPutLe64(uint8_t *d, uint64_t v);
uint16_t xferGetLe16(const uint8_t *s);
uint32_t xferGetLe32(const uint8_t *s);
uint64_t xferGetLe64(const uint8_t *s);
uint32_t xferEffectiveSmallThreshold(uint32_t slab_size);
XferStatus xferCodecEncodeControl(uint8_t *o, size_t c, const XferControlHeader *h);
XferStatus xferCodecDecodeControl(XferControlHeader *h, const uint8_t *i, size_t l);
XferStatus xferCodecValidateSlabFlags(const XferSlabHeader *h, uint32_t ns);
XferStatus xferCodecEncodeSlab(uint8_t *o, size_t c, const XferSlabHeader *h);
XferStatus xferCodecDecodeSlab(XferSlabHeader *h, const uint8_t *i, size_t l, uint32_t ns);
XferStatus xferCodecEncodeHello(uint8_t *o, size_t c, size_t *ow, const XferHelloPayload *p,
                                bool is_ack);
XferStatus xferCodecDecodeHello(XferHelloPayload *p, const uint8_t *i, size_t l, bool is_ack);
XferStatus xferCodecEncodeDataBind(uint8_t *o, size_t c, const XferDataBind *b);
XferStatus xferCodecDecodeDataBind(XferDataBind *b, const uint8_t *i, size_t l);
XferStatus xferCodecEncodeDataAck(uint8_t *o, size_t c, int32_t sc);
XferStatus xferCodecDecodeDataAck(int32_t *os, const uint8_t *i, size_t l);
XferStatus xferCodecEncodeManifestMeta(uint8_t *o, size_t c, const XferManifestMeta *m);
XferStatus xferCodecDecodeManifestMeta(XferManifestMeta *m, const uint8_t *i, size_t l);
XferStatus xferCodecEncodeManifestChunkHdr(uint8_t *o, size_t c, const XferManifestChunkHdr *h);
XferStatus xferCodecDecodeManifestChunkHdr(XferManifestChunkHdr *h, const uint8_t *i, size_t l,
                                           uint32_t mc);
XferStatus xferCodecEncodeResumeHdr(uint8_t *o, size_t c, const XferResumeBitmapHdr *h);
XferStatus xferCodecDecodeResumeHdr(XferResumeBitmapHdr *h, const uint8_t *i, size_t l);
XferStatus xferCodecEncodeProgressAck(uint8_t *o, size_t c, const XferProgressAck *p);
XferStatus xferCodecDecodeProgressAck(XferProgressAck *p, const uint8_t *i, size_t l);
XferStatus xferCodecEncodeError(uint8_t *o, size_t c, size_t *ow, const XferErrorPayload *e);
XferStatus xferCodecDecodeError(XferErrorPayload *e, const uint8_t *i, size_t l);
XferStatus xferCodecEncodeFileSkipped(uint8_t *o, size_t c, const XferFileSkipped *f);
XferStatus xferCodecDecodeFileSkipped(XferFileSkipped *f, const uint8_t *i, size_t l);
XferStatus xferCodecEncodeSenderDrained(uint8_t *o, size_t c, const XferSenderDrained *d);
XferStatus xferCodecDecodeSenderDrained(XferSenderDrained *d, const uint8_t *i, size_t l);
#endif
