#include "xfer_linux.h"

#include <string.h>

bool qr_encode_uri(XferLinuxApp *st, const char *uri) {
  uint8_t tmp[qrcodegen_BUFFER_LEN_MAX];
  if (!st || !uri || uri[0] == '\0') {
    if (st) {
      st->qr_size = 0;
    }
    return false;
  }
  if (!qrcodegen_encodeText(uri, tmp, st->qr_buf, qrcodegen_Ecc_LOW, qrcodegen_VERSION_MIN,
                            qrcodegen_VERSION_MAX, qrcodegen_Mask_AUTO, true)) {
    st->qr_size = 0;
    return false;
  }
  st->qr_size = qrcodegen_getSize(st->qr_buf);
  return st->qr_size > 0;
}

void qr_draw_cb(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer ud) {
  const XferLinuxApp *st = (const XferLinuxApp *)ud;
  int side, quiet = 2, total, scale, ox, oy, y, x;
  (void)area;
  cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
  cairo_paint(cr);
  if (!st || st->qr_size <= 0) {
    return;
  }
  total = st->qr_size + quiet * 2;
  side = width < height ? width : height;
  scale = side / total;
  if (scale < 1) {
    scale = 1;
  }
  ox = (width - total * scale) / 2;
  oy = (height - total * scale) / 2;
  cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
  for (y = 0; y < st->qr_size; ++y) {
    for (x = 0; x < st->qr_size; ++x) {
      if (qrcodegen_getModule(st->qr_buf, x, y)) {
        cairo_rectangle(cr, (double)(ox + (x + quiet) * scale), (double)(oy + (y + quiet) * scale),
                        (double)scale, (double)scale);
      }
    }
  }
  cairo_fill(cr);
}
