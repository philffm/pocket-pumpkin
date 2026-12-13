// The emergency pass, drawn by Lock (from the locked screen) and by Emergency (Preview). Both read only
// PALM/Emergency/locked, which holds nothing but the fields ticked "show when locked" (Emergency writes it):
// "N name", "B born", "L languages", "T blood type", "A allergies", "C conditions", "M medication", "D organ donor",
// "I insurance", up to two "P name<TAB>phone", and "O" when the first contact is also printed on the lock picture.
// Each line: the letter, a tab, the text. Include after PalmOS.h and VFSMgr.h; include "qrcodegen.h" first
// (copied next to the app from ../NCSync).
#ifndef EMERGENCY_H
#define EMERGENCY_H

#define EM_FILE "/PALM/Emergency/locked"
#define EM_MAX  1200

static Boolean emRead(char *buf) {   // the whole file, false when there is none
  UInt16 v;
  UInt32 it = vfsIteratorStart, got = 0;
  FileRef f;
  buf[0] = 0;
  if (VFSVolumeEnumerate(&v, &it) != errNone || VFSFileOpen(v, EM_FILE, vfsModeRead, &f) != errNone) return false;
  VFSFileRead(f, EM_MAX - 1, buf, &got);
  VFSFileClose(f);
  buf[got] = 0;
  return got > 0;
}
// the n-th line that starts with the letter, into out (tabs kept); false when there is none
static Boolean emGet(const char *buf, char key, UInt16 n, char *out, UInt16 max) {
  const char *p = buf;
  out[0] = 0;
  while (*p) {
    const char *e = StrChr(p, '\n');
    UInt16 len = e ? e - p : StrLen(p);
    if (len >= 2 && p[0] == key && p[1] == '\t' && n-- == 0) {
      len -= 2;
      if (len >= max) len = max - 1;
      MemMove(out, p + 2, len);
      out[len] = 0;
      return true;
    }
    if (!e) break;
    p = e + 1;
  }
  return false;
}

static void emBox(Coord x, Coord y, Coord w, Coord h, Boolean black) {
  RectangleType r;
  RctSetRectangle(&r, x, y, w, h);
  if (black) WinDrawRectangle(&r, 8); else WinDrawRectangleFrame(roundFrame, &r);
}
// text wrapped into width w, at most "lines" lines; returns the height used
static Coord emWrap(const char *s, Coord x, Coord y, Coord w, FontID font, UInt16 lines, Boolean inv) {
  Coord used = 0;
  FontID old = FntSetFont(font);
  while (*s && lines) {
    UInt16 n = FntWordWrap(s, w);
    if (!n) break;
    if (lines == 1 && s[n]) WinDrawTruncChars(s, StrLen(s), x, y + used, w);
    else {
      UInt16 m = n;
      while (m && (s[m - 1] == ' ' || s[m - 1] == '\n')) m--;
      if (inv) WinDrawInvertedChars(s, m, x, y + used); else WinDrawChars(s, m, x, y + used);
    }
    used += FntLineHeight();
    s += n;
    lines--;
  }
  FntSetFont(old);
  return used;
}
static Coord emRow(const char *buf, char key, const char *label, Coord w, Coord y) {
  char v[100];
  Coord x, h;
  if (!emGet(buf, key, 0, v, sizeof(v))) return y;
  FntSetFont(boldFont);
  WinDrawChars(label, StrLen(label), 14, y + 2);
  h = emWrap(v, 144, y + 2, w - 156, stdFont, 3, false);
  FntSetFont(stdFont);
  if (h < FntLineHeight()) h = FntLineHeight();
  y += h + 5;
  for (x = 12; x < w - 12; x += 4) WinDrawPixel(x, y - 2);
  return y;
}
// a QR code "tel:..." with 3 (double) pixels a module; returns its side, 0 when the number doesn't fit
static Coord emQR(const char *phone, Coord x, Coord y) {
  static uint8_t code[qrcodegen_BUFFER_LEN_FOR_VERSION(4)], tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(4)];
  char tel[48];
  UInt16 i = 4, n;
  int size, cx, cy;
  RectangleType r;
  StrCopy(tel, "tel:");
  for (n = 0; phone[n] && i < sizeof(tel) - 1; n++) if ((phone[n] >= '0' && phone[n] <= '9') || phone[n] == '+') tel[i++] = phone[n];
  tel[i] = 0;
  if (i < 7 || !qrcodegen_encodeText(tel, tmp, code, qrcodegen_Ecc_LOW, 1, 4, qrcodegen_Mask_AUTO, true)) return 0;
  size = qrcodegen_getSize(code);
  for (cy = 0; cy < size; cy++) for (cx = 0; cx < size; cx++)
    if (qrcodegen_getModule(code, cx, cy)) { RctSetRectangle(&r, x + cx * 3, y + cy * 3, 3, 3); WinDrawRectangle(&r, 0); }
  return size * 3;
}

// the pass, in double coordinates on a w x h screen; the bottom 52 are left to the caller (Done)
static void emDraw(const char *buf, Coord w, Coord h) {
  char v[100], u[100];
  RectangleType r;
  Coord y, x, half;
  UInt16 i;
  RctSetRectangle(&r, 0, 0, w, h);
  WinEraseRectangle(&r, 0);
  FntSetFont(largeBoldFont);
  RctSetRectangle(&r, 0, 0, FntCharsWidth("Emergency pass", 14) + 24, 30);
  WinDrawRectangle(&r, 0);
  WinDrawInvertedChars("Emergency pass", 14, 12, 4);
  RctSetRectangle(&r, 0, 30, w, 4);
  WinDrawRectangle(&r, 0);
  y = 40;
  if (emGet(buf, 'N', 0, v, sizeof(v))) y += emWrap(v, 14, y, w - 28, largeBoldFont, 2, false);
  u[0] = 0;
  if (emGet(buf, 'B', 0, v, sizeof(v))) StrPrintF(u, "Born %s", v);
  if (emGet(buf, 'L', 0, v, sizeof(v))) { if (u[0]) StrCat(u, "  \xB7  "); StrCat(u, "speaks "); StrNCat(u, v, sizeof(u) - 1); }
  if (u[0]) y += emWrap(u, 14, y, w - 28, stdFont, 2, false);
  y += 6;
  // blood type and allergies: what matters first
  half = 0;
  if (emGet(buf, 'T', 0, v, sizeof(v))) {
    emBox(14, y, 110, 60, false);
    FntSetFont(stdFont); WinDrawChars("Blood type", 10, 22, y + 3);
    emWrap(v, 22, y + 24, 96, largeBoldFont, 1, false);
    half = 118;
  }
  if (emGet(buf, 'A', 0, v, sizeof(v))) {
    emBox(14 + half, y, w - 28 - half, 60, true);
    FntSetFont(stdFont); WinDrawInvertedChars("Allergies", 9, 22 + half, y + 3);
    FntSetFont(boldFont);
    if (FntCharsWidth(v, StrLen(v)) <= w - 44 - half) WinDrawInvertedChars(v, StrLen(v), 22 + half, y + 26);
    else emWrap(v, 22 + half, y + 19, w - 44 - half, stdFont, 2, true);
    half = 1;
  }
  if (half) y += 68;
  y = emRow(buf, 'C', "Conditions", w, y);
  y = emRow(buf, 'M', "Medication", w, y);
  y = emRow(buf, 'D', "Organ donor", w, y);
  y = emRow(buf, 'I', "Insurance", w, y);
  if (emGet(buf, 'P', 0, v, sizeof(v))) {
    y += 4;
    FntSetFont(boldFont);
    WinDrawChars("CALL  \xB7  a phone can scan the code", 34, 14, y);
    y += FntLineHeight() + 4;
  }
  for (i = 0; i < 2 && y < h - 120 && emGet(buf, 'P', i, v, sizeof(v)); i++) {
    char *tab = StrChr(v, '\t');
    Coord q, th;
    if (tab) *tab = 0;
    q = tab ? emQR(tab + 1, 14, y) : 0;
    x = 14 + (q ? q + 14 : 0);
    th = emWrap(v, x, y, w - x - 10, boldFont, 2, false);
    if (tab) th += emWrap(tab + 1, x, y + th + 2, w - x - 10, largeBoldFont, 1, false);
    y += (q > th ? q : th) + 10;
  }
  FntSetFont(boldFont);
  WinDrawChars("Emergency number: 112", 21, 14, h - 52 - FntLineHeight());
}
#endif
