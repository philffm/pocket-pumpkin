// kqr.h: a QR code on the screen (qrcodegen by Project Nayuki, MIT, kept with Mastodon). Include after kui.h.
#ifndef KQR_H
#define KQR_H
#include <stdint.h>
#include <stdbool.h>
#include "Mastodon/qrcodegen.h"
#include "Mastodon/qrcodegen.c"

// text as a code of at most side x side points, centred on cx with its top at y; the height used, 0 when it does not fit.
// dark: the screen is inverted, so the code is drawn inverted to show dark on light, as scanners expect.
static Coord kQr(const char *text, Coord cx, Coord y, Coord side, Boolean dark) {
  static uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(12)], tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(12)];
  Int16 n, px, i, j, x0;
  if (!qrcodegen_encodeText(text, tmp, qr, qrcodegen_Ecc_LOW, 1, 12, qrcodegen_Mask_AUTO, true)) return 0;
  n = qrcodegen_getSize(qr);
  px = side / (n + 8);   // four modules of quiet zone on each side
  if (px < 1) return 0;
  if (px > 8) px = 8;
  x0 = cx - n * px / 2;
  if (dark) kFill(x0 - 4 * px, y, (n + 8) * px, (n + 8) * px, true);
  for (j = 0; j < n; j++) for (i = 0; i < n; i++) if (qrcodegen_getModule(qr, i, j)) kFill(x0 + i * px, y + (4 + j) * px, px, px, !dark);
  return (n + 8) * px;
}
#endif
