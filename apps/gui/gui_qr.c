#include "gui_qr.h"

#include <qrcodegen.h>
#include <stdio.h>
bool guiQrToSvg(const char *t, char *o, size_t c) {
  uint8_t qr[qrcodegen_BUFFER_LEN_MAX], tmp[qrcodegen_BUFFER_LEN_MAX];
  int sz, vb, y, x, n;
  size_t pos;
  if (!t || !o || c < 256 ||
      !qrcodegen_encodeText(t, tmp, qr, qrcodegen_Ecc_LOW, qrcodegen_VERSION_MIN,
                            qrcodegen_VERSION_MAX, qrcodegen_Mask_AUTO, true)) {
    return false;
  }
  sz = qrcodegen_getSize(qr);
  vb = sz + 8;
  n = snprintf(o, c,
               "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 %d %d\" "
               "shape-rendering=\"crispEdges\"><rect width=\"100%%\" height=\"100%%\" "
               "fill=\"#ffffff\"/><path d=\"",
               vb, vb);
  if (n < 0 || (size_t)n >= c) {
    return false;
  }
  pos = (size_t)n;
  for (y = 0; y < sz; ++y) {
    for (x = 0; x < sz; ++x) {
      if (qrcodegen_getModule(qr, x, y)) {
        n = snprintf(o + pos, c - pos, "M%d,%dh1v1h-1z", x + 4, y + 4);
        if (n < 0 || (size_t)n >= c - pos) {
          return false;
        }
        pos += (size_t)n;
      }
    }
  }
  n = snprintf(o + pos, c - pos, "\" fill=\"#000000\"/></svg>");
  return n > 0 && (size_t)n < c - pos;
}
