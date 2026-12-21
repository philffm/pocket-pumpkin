// The screen shown on the panel while the display is off ("Kindle screen: Turn off", PALM/Screen/headless): a terminal
// page, white 5x7 pixel letters on black in a dotted frame, drawn into the picture buffer, so it turns with the Palm screen
// (upright or turned). It is shown once; then the panel is left alone, and the picture is put back for the browser.
static const uint8_t term_glyph[][7] = {
  /* 0 */ {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31}, {30,1,1,14,1,1,30}, {2,6,10,18,31,2,2},
  /* 5 */ {31,16,30,1,1,17,14}, {6,8,16,30,17,17,14}, {31,1,2,4,8,8,8}, {14,17,17,14,17,17,14}, {14,17,17,15,1,2,12},
  /* A */ {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30}, {14,17,16,16,16,17,14}, {30,17,17,17,17,17,30}, {31,16,16,30,16,16,31},
  /* F */ {31,16,16,30,16,16,16}, {14,17,16,23,17,17,15}, {17,17,17,31,17,17,17}, {14,4,4,4,4,4,14}, {7,2,2,2,2,18,12},
  /* K */ {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31}, {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17}, {14,17,17,17,17,17,14},
  /* P */ {30,17,17,30,16,16,16}, {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17}, {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4},
  /* U */ {17,17,17,17,17,17,14}, {17,17,17,17,17,10,4}, {17,17,17,21,21,27,17}, {17,17,10,4,10,17,17}, {17,17,10,4,4,4,4},
  /* Z */ {31,1,2,4,8,16,31},
  /* . : % - */ {0,0,0,0,0,12,12}, {0,12,12,0,12,12,0}, {25,26,2,4,8,11,19}, {0,0,0,31,0,0,0}, {1,1,2,4,8,16,16}, {0,4,4,31,4,4,0},
};
static const uint8_t *term_find(char c) {
  if (c >= '0' && c <= '9') return term_glyph[c - '0'];
  if (c >= 'a' && c <= 'z') c -= 32;
  if (c >= 'A' && c <= 'Z') return term_glyph[10 + c - 'A'];
  if (c == '.') return term_glyph[36];
  if (c == ':') return term_glyph[37];
  if (c == '%') return term_glyph[38];
  if (c == '-') return term_glyph[39];
  if (c == '/') return term_glyph[40];
  if (c == '+') return term_glyph[41];
  return NULL;
}
static void term_px(kfb_t *f, int x, int y, int s, uint8_t v) {
  int i, j;
  for (j = 0; j < s; j++) {
    if (y + j < 0 || y + j >= f->sh) continue;
    for (i = 0; i < s; i++) if (x + i >= 0 && x + i < f->sw) f->fbp[(size_t)(y + j) * f->stride + x + i] = v;
  }
}
static int term_text(kfb_t *f, int x, int y, int s, const char *str) {   // returns the x after the last letter
  for (; *str; str++, x += 6 * s) {
    const uint8_t *g = term_find(*str);
    int r, c;
    if (!g) continue;
    for (r = 0; r < 7; r++) for (c = 0; c < 5; c++) if (g[r] & (16 >> c)) term_px(f, x + c * s, y + r * s, s, 255);
  }
  return x;
}
#define TERM_LINES 16
static void term_draw(kfb_t *f, long started) {   // the widgets of the "session" surface (widgets.h), then the time and the way back
  static char lines[TERM_LINES][48];
  char ids[WD_N + 2][16], buf[160];
  int nl = 0, i, s, x, y, lineh, maxl = 17, every, nid, h, m;
  long now = (long)time(NULL);
  wd_make();
  snprintf(lines[nl++], 48, "SESSION OPEN");
  nid = wd_config("session", &every, ids, WD_N + 2);
  for (i = 0; i < nid && nl < TERM_LINES - 4; i++) {
    char path[64];
    buf[0] = 0;
    if (!strcmp(ids[i], "timer")) { long d = (now - started) / 60; snprintf(buf, sizeof(buf), "SESSION %ld H %02ld", d / 60, d % 60); }
    else { snprintf(path, sizeof(path), WD_DIR "/lines/%s", ids[i]); if (wd_read(path, buf, sizeof(buf)) < 0) buf[0] = 0; }
    buf[strcspn(buf, "\n")] = 0;
    if (buf[0]) { snprintf(lines[nl++], 48, "%s", buf); }
  }
  nl++;   // a blank line
  wd_hm(now, &h, &m);
  snprintf(lines[nl - 1], 48, "%s", "");
  snprintf(lines[nl++], 48, "AS OF %02d:%02d", h, m);
  snprintf(lines[nl++], 48, "WAKE: POWER BUTTON");
  for (i = 0; i < nl; i++) { int len = (int)strlen(lines[i]); if (len > maxl) maxl = len; }
  for (y = 0; y < f->sh; y++) xmemset(f->fbp + (size_t)y * f->stride, 0, f->sw);
  for (x = 24; x < f->sw - 24; x += 12) { term_px(f, x, 24, 3, 255); term_px(f, x, f->sh - 27, 3, 255); }
  for (y = 24; y < f->sh - 24; y += 12) { term_px(f, 24, y, 3, 255); term_px(f, f->sw - 27, y, 3, 255); }
  s = (f->sw * 84 / 100) / (6 * maxl);
  if ((f->sh * 80 / 100) / (13 * (nl + 2)) < s) s = (f->sh * 80 / 100) / (13 * (nl + 2));
  if (s < 1) s = 1;
  if (s > 8) s = 8;
  lineh = 13 * s;
  x = (f->sw - maxl * 6 * s) / 2;
  y = (f->sh - (nl + 1) * lineh) / 2;
  for (i = 0; i < nl; i++) term_text(f, x, y + i * lineh, s, lines[i]);
  for (i = 0; i < 7 * s; i++) xmemset(f->fbp + (size_t)(y + nl * lineh + i) * f->stride + x, 255, 4 * s);   // the cursor
}
