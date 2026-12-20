// Music (design "Audio C", Palm style): one list, the source in the popup at the top right: Radio, Nextcloud,
// Offline, Speakers (MPD). What plays sits in a line at the bottom. audio.sh (started by run.sh) plays over
// Bluetooth; this app writes PALM/Audio/request and reads now, list, found, stations, saving and status there.
// The Speakers source is the earlier remote for MPD (mpdview.h, mpd.sh, PALM/Music).
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"

#define BASE "/PALM/Audio"
#define MAXR 190   // ids: row 100+i, the right end 300+i, the play button of a folder 500+i
static UInt16 vol = 0xffff;
#include "mpdview.h"

enum { S_RADIO, S_NC, S_LOCAL, S_MPD, S_FAV, S_QUEUE, S_N };   // the number is saved: add new ones at the end
static const char *srcName[S_N] = { "Radio", "Nextcloud", "Offline", "Speakers", "Favorites", "Up next" };
typedef struct { char t; char name[48]; char info[56]; Boolean saved; } Row;
static Row rows[MAXR];
static UInt16 nrows, page, pages, perPg;
static UInt8 source, view;                     // view: 0 the list, 1 the stations found (Radio) / your music folders (Nextcloud), 2 choosing a folder
static Boolean popup;
static char path[64], aStatus[64], saving[48], space[24], aSig[320];
static char nState[8], nTitle[48], nArtist[40];
static UInt32 nElapsed, nDur;
static Boolean nFav;          // what plays is a favorite
static UInt16 nIndex;         // its place in the queue
static Coord listTop, rowH = 48;
static UInt16 pgStack[12], pgDepth;   // the page of each folder we came from, so back lands where we were

// ------------------------------------------------------------------ files
static char *readAll(const char *p) {
  FileRef f;
  UInt32 size = 0, got = 0;
  char *b;
  if (VFSFileOpen(vol, p, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if ((b = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, b, &got); b[got] = 0; }
  VFSFileClose(f);
  return b;
}
static void firstLine(const char *p, char *out, UInt16 max) {
  char *b = readAll(p), *nl;
  out[0] = 0;
  if (!b) return;
  if ((nl = StrChr(b, '\n')) != NULL) *nl = 0;
  StrNCopy(out, b, max - 1); out[max - 1] = 0;
  MemPtrFree(b);
}
static void request(const char *line) {
  FileRef f;
  UInt32 size = 0;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  if (VFSFileOpen(vol, BASE "/request", vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, BASE "/request") != errNone || VFSFileOpen(vol, BASE "/request", vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileWrite(f, 1, "\n", NULL);
  VFSFileClose(f);
}
static void copyField(char **p, char *out, UInt16 max, char sep) {
  UInt16 i = 0;
  while (**p && **p != sep && **p != '\n') { if (i < max - 1) out[i++] = **p; (*p)++; }
  out[i] = 0;
  if (**p == sep) (*p)++;
}
static void val(const char *data, const char *key, char *out, UInt16 max) {   // "key: value"
  const char *p;
  UInt16 n = StrLen(key), i = 0;
  out[0] = 0;
  for (p = data; p && *p; ) {
    if (!StrNCompare(p, key, n) && p[n] == ':' && p[n + 1] == ' ') { p += n + 2; while (*p && *p != '\n' && i < max - 1) out[i++] = *p++; out[i] = 0; return; }
    while (*p && *p != '\n') p++;
    if (*p) p++;
  }
}

#include "visuals.h"

// the rows: stations (url|name|info), found (same) or the list (#src, #path, then t|name|saved)
static void loadRows(void) {
  char *b, *p;
  nrows = 0; path[0] = 0;
  if (source == S_RADIO) b = readAll(view ? BASE "/found" : BASE "/stations");
  else b = readAll(BASE "/list");
  if (!b) return;
  if (source != S_RADIO) {   // only when the list is the one asked for
    char want[16];
    StrPrintF(want, "#src %s ", source == S_LOCAL ? "local" : source == S_FAV ? "fav" : source == S_QUEUE ? "queue" : view == 1 ? "folders" : view == 2 ? "pick" : "nc");
    want[StrLen(want) - 1] = '\n';
    if (StrNCompare(b, want, StrLen(want))) { MemPtrFree(b); return; }
  }
  for (p = b; *p && nrows < MAXR; ) {
    Row *r = &rows[nrows];
    if (*p == '#') {
      if (!StrNCompare(p, "#path ", 6)) { p += 6; copyField(&p, path, sizeof(path), '\n'); continue; }
      while (*p && *p != '\n') p++;
      if (*p) p++;
      continue;
    }
    if (source == S_RADIO) {
      char url[4];
      copyField(&p, url, sizeof(url), '|');   // the address stays in the file; the row is found again by its number
      r->t = 's';
      copyField(&p, r->name, sizeof(r->name), '|');
      copyField(&p, r->info, sizeof(r->info), '|');
      r->saved = false;
    } else {
      char t[4], sv[4];
      copyField(&p, t, sizeof(t), '|');
      copyField(&p, r->name, sizeof(r->name), '|');
      copyField(&p, sv, sizeof(sv), '|');
      r->t = t[0]; r->saved = sv[0] == '1'; r->info[0] = 0;
    }
    while (*p && *p != '\n') p++;
    if (*p) p++;
    if (r->name[0]) nrows++;
  }
  MemPtrFree(b);
}
static Boolean loadAll(void) {   // true when something on screen changed
  char *n = readAll(BASE "/now"), s[320], v[16];
  firstLine(BASE "/status", aStatus, sizeof(aStatus));
  firstLine(BASE "/saving", saving, sizeof(saving));
  firstLine(BASE "/space", space, sizeof(space));
  val(n, "state", nState, sizeof(nState));
  val(n, "title", nTitle, sizeof(nTitle));
  val(n, "artist", nArtist, sizeof(nArtist));
  val(n, "elapsed", v, sizeof(v)); nElapsed = (UInt32)StrAToI(v);
  val(n, "duration", v, sizeof(v)); nDur = (UInt32)StrAToI(v);
  val(n, "fav", v, sizeof(v)); nFav = v[0] == '1';
  val(n, "index", v, sizeof(v)); nIndex = (UInt16)StrAToI(v);
  if (n) MemPtrFree(n);
  { char *l = readAll(source == S_RADIO ? (view ? BASE "/found" : BASE "/stations") : BASE "/list");
    StrPrintF(s, "%s|%s|%s|%s|%s|%lu|%d|%d", aStatus, saving, nState, nTitle, nArtist, l ? (UInt32)StrLen(l) : 0UL, source, view);
    if (nFav) StrCat(s, "|fav");
    if (l) { UInt16 k, h = 0; for (k = 0; l[k]; k++) h = h * 31 + (UInt8)l[k]; StrPrintF(v, "|%u", h); StrCat(s, v); MemPtrFree(l); } }
  if (!StrCompare(s, aSig)) return false;
  StrCopy(aSig, s);
  loadRows();
  return true;
}

// stations: remove one (by its number), or add one found
static void editStations(Int16 removeAt, Int16 addFound) {
  char *b = readAll(BASE "/stations"), *f = NULL, *out, *p;
  UInt32 n = b ? StrLen(b) : 0, k = 0;
  Int16 i = 0;
  if (addFound >= 0) f = readAll(BASE "/found");
  out = MemPtrNew(n + (f ? StrLen(f) : 0) + 4);
  if (!out) { if (b) MemPtrFree(b); if (f) MemPtrFree(f); return; }
  for (p = b; p && *p; i++) {
    char *e = StrChr(p, '\n');
    UInt32 len = e ? (UInt32)(e - p + 1) : StrLen(p);
    if (i != removeAt) { MemMove(out + k, p, len); k += len; if (!e) out[k++] = '\n'; }
    p += len;
  }
  if (f) {
    for (p = f, i = 0; *p; i++) {
      char *e = StrChr(p, '\n');
      UInt32 len = e ? (UInt32)(e - p + 1) : StrLen(p);
      if (i == addFound) { MemMove(out + k, p, len); k += len; if (!e) out[k++] = '\n'; }
      p += len;
    }
  }
  kWriteFile(BASE, BASE "/stations", out, k);
  MemPtrFree(out);
  if (b) MemPtrFree(b);
  if (f) MemPtrFree(f);
}
static void playStation(UInt16 i) {   // the station's line: url|name|info
  char *b = readAll(view ? BASE "/found" : BASE "/stations"), *p, line[300];
  UInt16 k = 0;
  if (!b) return;
  for (p = b; *p && k < i; p++) if (*p == '\n') k++;
  if (*p) {
    char url[220], name[48];
    copyField(&p, url, sizeof(url), '|');
    copyField(&p, name, sizeof(name), '|');
    StrPrintF(line, "radio %s %s", url, name);
    request(line);
    StrCopy(nState, "play"); StrCopy(nTitle, name); StrCopy(nArtist, "Radio");
  }
  MemPtrFree(b);
}

// ------------------------------------------------------------------ text input
static Boolean askText(const char *label, char *out, UInt16 max) {
  UInt16 prev = WinSetCoordinateSystem(kCoordinatesStandard), area = PINGetInputAreaState(), r;
  FormType *frm = FrmInitForm(TextForm);
  FieldType *fld = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, TextField));
  FrmCopyLabel(frm, TextLabel, label);
  FrmSetFocus(frm, FrmGetObjectIndex(frm, TextField));
  r = FrmDoDialog(frm);
  out[0] = 0;
  if (r == TextOK) { const char *s = FldGetTextPtr(fld); StrNCopy(out, s ? s : "", max - 1); out[max - 1] = 0; }
  FrmDeleteForm(frm);
  WinSetCoordinateSystem(prev);
  PINSetInputAreaState(area);
  return r == TextOK && out[0];
}

// ------------------------------------------------------------------ drawing
static void dotted(Coord y) { Coord x; for (x = 8; x < W - 8; x += 6) WinDrawPixel(x, y); }
static void savedMark(Coord x, Coord y) {   // a small arrow down onto a line: kept offline
  kFill(x + 5, y, 3, 9, true);
  kFill(x + 1, y + 6, 11, 2, true); kFill(x + 3, y + 8, 7, 2, true); kFill(x + 5, y + 10, 3, 2, true);
  kFill(x, y + 14, 13, 2, true);
}
static void folderMark(Coord x, Coord y) { kFrame(x, y + 3, 18, 13, 2); kFill(x, y, 8, 4, true); }

static void heart(Coord x, Coord y, Boolean full) {
  static const char *h[9] = { " ###   ### ", "##### #####", "###########", "###########", " ######### ", "  #######  ", "   #####   ", "    ###    ", "     #     " };
  Int16 r, c;
  for (r = 0; r < 9; r++)
    for (c = 0; c < 11; c++) {
      Boolean on = h[r][c] == '#';
      if (on && !full) on = r == 0 || r == 8 || c == 0 || c == 10 || h[r - 1][c] != '#' || h[r + 1][c] != '#' || h[r][c - 1] != '#' || h[r][c + 1] != '#';
      if (on) kFill(x + c * 2, y + r * 2, 2, 2, true);
    }
}
static void drawMini(Coord y) {   // what plays: title, artist, |< play/pause >|
  KButton *k;
  char t[24];
  Boolean playing = !StrCompare(nState, "play");
  kFill(0, y, W, 3, true);
  if (!vis && (!nTitle[0] || !StrCompare(nState, "stop"))) {
    kText(StrNCompare(aStatus, "error", 5) ? "Nothing playing." : kStatusText(aStatus), 10, y + 14, stdFont, false);
    return;
  }
  { Coord cy = y + 27, dy;   // a record: tap it or the title for the picture, again for the list
    for (dy = -9; dy <= 9; dy++) { Int16 dx = isqrt(81 - (Int32)dy * dy); kFill(13 - dx, cy + dy, 2 * dx + 1, 1, true); }
    kFill(vis ? 9 : 10, cy - (vis ? 4 : 3), vis ? 9 : 7, vis ? 9 : 7, false); kFill(12, cy - 1, 3, 3, true); }
  FntSetFont(boldFont); fitted(nTitle, 26, y + 8, W - 258, false);
  if (nDur) { char a[12], b2[12]; mmss(nElapsed, a); mmss(nDur, b2); StrPrintF(t, "%s / %s", a, b2); }
  else { mmss(nElapsed, t); }
  { char tail[32]; Coord tw; StrPrintF(tail, " \x95 %s", t); FntSetFont(stdFont); tw = FntCharsWidth(tail, StrLen(tail));
    if (nDur && FntCharsWidth(nArtist, StrLen(nArtist)) + tw > W - 258) {   // no room for both times: the length
      char len[12]; mmss(nDur, len); StrPrintF(tail, " \x95 %s", len); tw = FntCharsWidth(tail, StrLen(tail)); }
    fitted(nArtist, 26, y + 28, W - 258 - tw, false);
    { Coord aw = FntCharsWidth(nArtist, StrLen(nArtist)); if (aw > W - 258 - tw) aw = W - 258 - tw; WinDrawChars(tail, StrLen(tail), 26 + aw, y + 28); } }
  kAdd(64, "", 0, y + 4, W - 232, 46);   // the record and title: the picture, and back
  heart(W - 218, y + 18, nFav);
  kAdd(63, "", W - 228, y + 4, 40, 46);
  k = kAdd(60, "|<", W - 184, y + 8, 50, 38); kDrawButton(k, boldFont);
  k = kAdd(61, playing ? "Pause" : "Play", W - 128, y + 8, 72, 38); k->inv = true; kDrawButton(k, boldFont);
  k = kAdd(62, ">|", W - 50, y + 8, 44, 38); kDrawButton(k, boldFont);
}

static void draw(void);
// The sound window: presets and three bands (audio.sh applies them; PALM/Audio/eq holds a preset's name or
// "custom BASS MID TREBLE", each -6..6)
static const char *kEqKey[] = { "flat", "bass", "treble", "voice" }, *kEqName[] = { "Flat", "Bass", "Treble", "Voice" };
static const Int16 kEqBands[4][3] = { { 0, 0, 0 }, { 6, 0, 0 }, { 0, 0, 6 }, { 0, 4, 0 } };
static Boolean eqOpen;
static Int16 eqVal[3], eqPreset;   // -1: your own
static void eqLoad(void) {
  char t[32], *p;
  UInt16 i, k;
  firstLine(BASE "/eq", t, sizeof(t));
  eqPreset = 0;
  for (i = 1; i < 4; i++) if (!StrCompare(t, kEqKey[i])) eqPreset = i;
  for (k = 0; k < 3; k++) eqVal[k] = kEqBands[eqPreset][k];
  if (!StrNCompare(t, "custom ", 7)) {
    eqPreset = -1;
    for (k = 0, p = t + 7; k < 3; k++) {
      eqVal[k] = (Int16)StrAToI(p);
      if (eqVal[k] < -6 || eqVal[k] > 6) eqVal[k] = 0;
      while (*p && *p != ' ') p++;
      while (*p == ' ') p++;
    }
  }
}
static void eqSave(void) {
  char line[32];
  if (eqPreset >= 0) StrPrintF(line, "%s\n", kEqKey[eqPreset]);
  else StrPrintF(line, "custom %d %d %d\n", eqVal[0], eqVal[1], eqVal[2]);
  kWriteFile(BASE, BASE "/eq", line, StrLen(line));
  request("eq");
}
#define EQX 12
#define EQY (KTITLE + 8)
#define EQW (W - 2 * EQX)
#define EQP (EQY + 40)          // the presets
#define EQC (EQY + 108)         // the columns: seven cells each, +6 at the top
#define EQCELL 24
#define EQD (EQC + 7 * EQCELL + 36)   // Done
#define EQH (EQD + 46 - EQY)
static void drawEq(void) {
  static const char *band[3] = { "Bass", "Mid", "Treble" };
  Coord pw = (EQW - 20) / 4, cw = EQW / 3;
  UInt16 i, k;
  char t[8];
  kFill(EQX - 3, EQY - 3, EQW + 6, EQH + 6, true);
  kFill(EQX, EQY, EQW, EQH, false);
  kFill(EQX, EQY, EQW, 30, true);
  kText("Sound", EQX + 10, EQY + 6, boldFont, true);
  for (i = 0; i < 4; i++) {
    Coord x = EQX + 4 + i * (pw + 4);
    Boolean on = eqPreset == (Int16)i;
    kFrame(x, EQP, pw, 32, 2);
    if (on) kFill(x + 2, EQP + 2, pw - 4, 28, true);
    kText(kEqName[i], x + (pw - kTextW(kEqName[i], boldFont)) / 2, EQP + 7, boldFont, on);
  }
  for (k = 0; k < 3; k++) {
    Coord cx = EQX + k * cw + cw / 2;
    kText(band[k], cx - kTextW(band[k], stdFont) / 2, EQC - 24, stdFont, false);
    for (i = 0; i < 7; i++) {
      Int16 level = 6 - 2 * (Int16)i;
      Coord y = EQC + i * EQCELL;
      Boolean full = level <= eqVal[k];
      if (level == 0) kFill(cx - 34, y + EQCELL / 2 - 1, 68, 3, true);   // the middle line
      if (full) kFill(cx - 24, y + 2, 48, EQCELL - 4, true); else kFrame(cx - 24, y + 2, 48, EQCELL - 4, 1);
    }
    StrPrintF(t, eqVal[k] > 0 ? "+%d" : "%d", eqVal[k]);
    kText(t, cx - kTextW(t, boldFont) / 2, EQC + 7 * EQCELL + 6, boldFont, false);
  }
  kFrame(EQX + EQW / 2 - 50, EQD, 100, 34, 2);
  kText("Done", EQX + EQW / 2 - kTextW("Done", boldFont) / 2, EQD + 8, boldFont, false);
}
// a tap while the window is open: false when it closed
static Boolean eqTap(Coord x, Coord y) {
  Coord pw = (EQW - 20) / 4, cw = EQW / 3;
  if (x < EQX || x >= EQX + EQW || y < EQY || y >= EQY + EQH || y >= EQD) return false;
  if (y >= EQP && y < EQP + 32) {
    UInt16 i = (x - EQX - 4) / (pw + 4), k;
    if (i < 4) { eqPreset = i; for (k = 0; k < 3; k++) eqVal[k] = kEqBands[i][k]; eqSave(); }
  } else if (y >= EQC && y < EQC + 7 * EQCELL) {
    UInt16 k = (x - EQX) / cw;
    if (k < 3) { eqVal[k] = 6 - 2 * (Int16)((y - EQC) / EQCELL); eqPreset = -1; eqSave(); }
  }
  return true;
}
static const char *tvName[4] = { "TV visuals", "TV: bars", "TV: scope", "TV: waterfall" };
static UInt8 tvStyle(void) {   // PALM/Audio/visuals: the style the screen page shows (1..3), no file: none
  FileRef f;
  UInt32 got = 0;
  char c = 0;
  if (VFSFileOpen(vol, BASE "/visuals", vfsModeRead, &f) != errNone) return 0;
  VFSFileRead(f, 1, &c, &got);
  VFSFileClose(f);
  return got == 1 && c >= '1' && c <= '3' ? (UInt8)(c - '0') : 0;
}
static void tvNext(void) {
  FileRef f;
  char c = (char)('0' + (tvStyle() + 1) % 4);
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  VFSFileDelete(vol, BASE "/visuals");
  if (c == '0' || VFSFileCreate(vol, BASE "/visuals") != errNone || VFSFileOpen(vol, BASE "/visuals", vfsModeReadWrite, &f) != errNone) return;
  VFSFileWrite(f, 1, &c, NULL);
  VFSFileClose(f);
}
static void drawPopup(void) {   // the source popup under the title
  UInt8 i;
  Coord x = W - 170, y = KTITLE, w = 164, h = 40;
  Coord tall = S_N * h + 2 * h + 3;
  kFill(x - 2, y - 2, w + 4, tall + 4, true);
  kFill(x, y, w, tall, false);
  kFill(x, y + S_N * h, w, 3, true);   // volume and output are behind the adjust icon in the dock
  kText("Sound\x85", x + 14, y + S_N * h + 13, boldFont, false);
  { UInt8 tv = tvStyle();   // on the screen page or the television that shows Palm OS
    if (tv) kFill(x + 2, y + (S_N + 1) * h + 5, w - 4, h - 4, true);
    kText(tvName[tv], x + 14, y + (S_N + 1) * h + 13, boldFont, tv != 0); }
  for (i = 0; i < S_N; i++) {
    KButton *k = kAdd((UInt16)(70 + i), srcName[i], x, y + i * h, w, h);
    (void)k;
    if (i == source) kFill(x + 2, y + i * h + 2, w - 4, h - 4, true);
    kText(srcName[i], x + 14, y + i * h + 10, boldFont, i == source);
  }
}

static void drawBody(void) {
  char t[64];
  KButton *k;
  Coord y, by, miniY;
  UInt16 i;
  kScreen();
  by = H - 42;
  kFill(0, 0, W, H, false);
  kClear();
  // title with the source as a popup trigger at the right
  kTitle("Music", NULL);
  StrPrintF(t, "\x80 %s", srcName[source]);   // drawn arrow below
  { Coord tw = kTextW(srcName[source], boldFont) + 34, x = W - tw - 6;
    kFill(x, 3, tw, 26, true); kFill(x + 2, 5, tw - 4, 22, false);
    kFill(x + 8, 12, 11, 2, true); kFill(x + 10, 14, 7, 2, true); kFill(x + 12, 16, 3, 2, true);
    kText(srcName[source], x + 24, 7, boldFont, false);
    kAdd(50, "", x, 0, tw, KTITLE); }
  y = KTITLE + 4;
  miniY = by - 56;
  if (source == S_MPD) {
    mDrawAll();
    if (popup) drawPopup();
    return;
  }
  if (vis) {   // the picture instead of the list: tap it for the next one
    visDraw(y, miniY - 2, nIndex);
    drawMini(miniY);
    kAdd(65, "", 0, y, W, miniY - 2 - y);
    kText(vStyle == V_JUKE ? "Jukebox" : vStyle == V_VINYL ? "Vinyl" : vStyle == V_NIGHT ? "Night" : "Spin", 10, by + 8, boldFont, false);
    if (popup) drawPopup();
    return;
  }
  // a header line: where we are, and pages
  perPg = (UInt16)((miniY - y - 34) / rowH);
  pages = nrows ? (nrows + perPg - 1) / perPg : 1;
  if (page >= pages) page = pages - 1;
  if (source == S_RADIO) StrCopy(t, view ? "Stations found" : "Your stations");
  else if (source == S_NC && view == 1) StrCopy(t, "Your music folders");
  else if (source == S_NC && view == 2) { if (path[0]) StrPrintF(t, "< %s", path); else StrCopy(t, "Choose a folder"); }
  else if (path[0]) StrCopy(t, path);
  else StrCopy(t, source == S_QUEUE ? "Up next" : source == S_FAV ? "Your favorites" : source == S_NC ? "Your music folders" : "Kept on the Kindle");
  FntSetFont(boldFont);
  if (source != S_RADIO && path[0] && view != 1) {   // a Back button, and the path from its end: ... > Jazz > Album
    Coord hx = 54, hw = (pages > 1 ? W - 130 : W - 12) - hx;
    UInt16 n = StrLen(t), cut = 0;
    k = kAdd(51, "\x8B Back", 4, y - 2, 48, 36); kDrawButton(k, boldFont);
    while (cut < n && FntCharsWidth(t + cut, n - cut) + (cut ? FntCharsWidth("\x85", 1) : 0) > hw) cut++;
    if (cut) { WinDrawChars("\x85", 1, hx, y + 6); WinDrawChars(t + cut, n - cut, hx + FntCharsWidth("\x85", 1), y + 6); }
    else WinDrawChars(t, n, hx, y + 6);
  } else WinDrawTruncChars(t, StrLen(t), 10, y + 6, W - 140);
  if (view && source == S_RADIO) kAdd(52, "", 0, y, W - 130, 30);
  if (pages > 1) {
    k = kAdd(53, "<", W - 120, y, 34, 30); kDrawButton(k, boldFont);
    StrPrintF(t, "%u/%u", page + 1, pages); kText(t, W - 80, y + 6, boldFont, false);
    k = kAdd(54, ">", W - 40, y, 34, 30); kDrawButton(k, boldFont);
  } else if (source == S_NC && !view) {
    kText("= offline", W - 78, y + 6, stdFont, false); savedMark(W - 96, y + 5);
  }
  y += 34;
  kFill(0, y - 3, W, 2, true);
  listTop = y;
  if (!nrows) {
    const char *msg = !StrNCompare(aStatus, "busy", 4) ? "Loading\x85" :
      !StrNCompare(aStatus, "setup", 5) ? kStatusText(aStatus) :
      !StrNCompare(aStatus, "error", 5) ? kStatusText(aStatus) :
      source == S_RADIO ? (view ? "Nothing found." : "No stations yet: Find one.") :
      source == S_QUEUE ? "Nothing queued: play a song, a folder or a station." :
      source == S_FAV ? "No favorites yet: tap the heart while something plays." :
      source == S_LOCAL ? "Nothing kept yet. In Nextcloud, tap the arrow next to an album." : "This folder is empty.";
    Coord yy = y + 10;
    UInt16 len = StrLen(msg);
    FntSetFont(stdFont);
    while (len) { UInt16 kk = FntWordWrap(msg, W - 28); if (!kk || kk > len) kk = len; WinDrawChars(msg, kk, 14, yy); msg += kk; len -= kk; yy += 22; }
  }
  for (i = page * perPg; i < nrows && i < (page + 1) * perPg; i++) {
    Row *r = &rows[i];
    Coord x = 12;
    if (r->t == 'd') { folderMark(12, y + 12); x = 40; }
    if (r->t == 'p') { kFill(12, y + 13, 16, 2, true); kFill(12, y + 19, 16, 2, true); kFill(12, y + 25, 10, 2, true); kFill(24, y + 22, 2, 10, true); kFill(20, y + 29, 6, 4, true); x = 40; }
    FntSetFont(r->t == 'd' || (source == S_QUEUE && !i) ? boldFont : stdFont);   // the queue starts with what plays
    { UInt16 n = StrLen(r->name);   // a playlist without its .m3u
      if (r->t == 'p') { if (n > 5 && !StrCaselessCompare(r->name + n - 5, ".m3u8")) n -= 5; else if (n > 4 && !StrCaselessCompare(r->name + n - 4, ".m3u")) n -= 4; }
      WinDrawTruncChars(r->name, n, x, y + (r->info[0] ? 4 : 13), W - x - (r->t == 'd' ? 120 : 64)); }
    if (r->info[0]) { FntSetFont(stdFont); WinDrawTruncChars(r->info, StrLen(r->info), x, y + 24, W - x - 60); }
    if (source == S_RADIO) {   // the star: in your stations, or add one found
      Coord sx = W - 40, sy = y + 12;
      if (!view) { static const char *star[11] = { "    ##    ", "    ##    ", "   ####   ", "##########", " ######## ", "  ######  ", "  ######  ", " ###  ### ", " ##    ## ", "##      ##", "          " };
                   UInt8 r2, c; for (r2 = 0; r2 < 10; r2++) for (c = 0; c < 10; c++) if (star[r2][c] == '#') kFill(sx + c * 2, sy + r2 * 2, 2, 2, true); }
      else { kFrame(sx, sy, 22, 22, 2); kFill(sx + 10, sy + 5, 2, 12, true); kFill(sx + 5, sy + 10, 12, 2, true); }
      kAdd((UInt16)(300 + i), "", W - 54, y, 54, rowH);
    } else if (source == S_NC && view == 1) {
      kText("Remove", W - 62, y + 12, stdFont, false);
      kAdd((UInt16)(300 + i), "", W - 70, y, 70, rowH);
    } else if (source == S_NC && view == 2) {
    } else if (source == S_NC) {   // keep offline: the arrow when kept, a small Save otherwise
      if (r->saved) savedMark(W - 34, y + 14);
      else { kFrame(W - 54, y + 10, 48, 24, 2); kText("Save", W - 30 - kTextW("Save", stdFont) / 2, y + 13, stdFont, false); }
      kAdd((UInt16)(300 + i), "", W - 54, y, 54, rowH);
    } else if (source == S_LOCAL || source == S_FAV) {
      kText("Remove", W - 62, y + 12, stdFont, false);
      kAdd((UInt16)(300 + i), "", W - 70, y, 70, rowH);
    }
    if (r->t == 'd' && (source == S_NC || source == S_LOCAL) && !view) {   // play this folder: a triangle left of Save
      Coord px = W - 112;
      kFill(px + 18, y + 12, 3, 24, true); kFill(px + 21, y + 14, 3, 20, true); kFill(px + 24, y + 16, 3, 16, true); kFill(px + 27, y + 18, 3, 12, true); kFill(px + 30, y + 21, 3, 6, true);
      kAdd((UInt16)(500 + i), "", px, y, 54, rowH);
    }
    kAdd((UInt16)(100 + i), "", 0, y, source != S_RADIO && r->t == 'd' && (source == S_NC || source == S_LOCAL) && !view ? W - 112 : W - 56, rowH);
    dotted(y + rowH - 2);
    y += rowH;
  }
  if (saving[0]) { StrPrintF(t, "Saving %s", saving); FntSetFont(stdFont); WinDrawTruncChars(t, StrLen(t), 10, miniY - 22, W - 20); }
  else if (source != S_RADIO && source != S_FAV && source != S_QUEUE && space[0]) {
    UInt16 used = (UInt16)StrAToI(space);
    char *sp = StrChr(space, ' ');
    char fr[12], kp[8]; UInt16 k = 0;
    if (sp) { sp++; while (*sp && *sp != ' ' && k < 11) fr[k++] = *sp++; } fr[k] = 0;
    StrCopy(kp, sp && *sp ? sp + 1 : "0");
    StrPrintF(t, "Offline: %u MB, %s kept \x95 %s MB free", used, kp, fr);
    kText(t, 10, miniY - 22, stdFont, false);
  }
  drawMini(miniY);
  // the buttons
  if (source == S_RADIO) {
    k = kAdd(80, "Find\x85", 6, by, 80, 34); kDrawButton(k, boldFont);
    if (view) { k = kAdd(81, "Your stations", 92, by, 130, 34); kDrawButton(k, boldFont); }
  } else if (source == S_NC && view == 1) {
    k = kAdd(86, "Add folder\x85", 6, by, 120, 34); k->inv = true; kDrawButton(k, boldFont);
    k = kAdd(87, "Done", 132, by, 70, 34); kDrawButton(k, boldFont);
  } else if (source == S_NC && view == 2) {
    k = kAdd(88, "Use this folder", 6, by, 150, 34); k->inv = path[0] != 0; kDrawButton(k, boldFont);
    k = kAdd(89, "Cancel", 162, by, 80, 34); kDrawButton(k, boldFont);
  } else if (source == S_FAV) {
    if (nrows) { k = kAdd(91, "Play all", 6, by, 90, 34); kDrawButton(k, boldFont); }
  } else if (source == S_NC || source == S_LOCAL) {
    k = kAdd(82, "Play all", 6, by, 90, 34); kDrawButton(k, boldFont);
    if (source == S_NC) { k = kAdd(83, "Folders\x85", 102, by, 96, 34); kDrawButton(k, boldFont); }
    else { k = kAdd(90, "Sync now", 102, by, 100, 34); kDrawButton(k, boldFont); }
  }
  if (popup) drawPopup();
}

static void draw(void) {
  drawBody();
  if (eqOpen) drawEq();
}

// ------------------------------------------------------------------ taps
static void openSource(UInt8 s) {
  source = s; view = 0; page = 0; pgDepth = 0; popup = false; nrows = 0; aSig[0] = 0; vis = false; lightBack();
  if (s == S_NC) request("open nc");
  if (s == S_LOCAL) request("open local");
  if (s == S_FAV) request("open fav");
  if (s == S_QUEUE) request("open queue");
  if (s == S_MPD) { mActive(true); mLoad(); } else mActive(false);
  loadAll();
}
static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  char line[80];
  if (eqOpen) {
    eqOpen = eqTap(x, y);
    aSig[0] = 0; loadAll(); draw();
    return;
  }
  if (popup) {   // the popup lies over the list: look at it first
    Coord px = W - 170;
    popup = false;
    if (x >= px && x < px + 164 && y >= KTITLE && y < KTITLE + S_N * 40) openSource((UInt8)((y - KTITLE) / 40));
    else if (x >= px && x < px + 164 && y >= KTITLE + S_N * 40 && y < KTITLE + S_N * 40 + 43) { eqLoad(); eqOpen = true; }
    else if (x >= px && x < px + 164 && y >= KTITLE + S_N * 40 + 43 && y < KTITLE + S_N * 40 + 83) {
      tvNext();
      popup = true;   // stays open: tap again for the next style
    }
    aSig[0] = 0; loadAll(); draw();
    return;
  }
  if (source == S_MPD && b && b->id != 50 && !(b->id >= 70 && b->id < 70 + S_N)) { mTap(x, y); return; }
  if (!b) { if (source == S_MPD) mTap(x, y); return; }
  switch (b->id) {
    case 50: popup = !popup; break;
    case 51: request("up"); page = pgDepth ? pgStack[--pgDepth] : 0; break;   // also while choosing a folder
    case 52: view = 0; page = 0; aSig[0] = 0; loadAll(); break;
    case 53: if (page) page--; break;
    case 54: if (page + 1 < pages) page++; break;
    case 60: request("prev"); break;
    case 61: request(!StrCompare(nState, "play") ? "pause" : "resume"); StrCopy(nState, !StrCompare(nState, "play") ? "pause" : "play"); break;
    case 62: request("next"); break;
    case 63: request("fav"); nFav = !nFav; break;
    case 91: request("play 0"); break;
    case 64: vis = !vis; vShown[0] = 0; if (!vis) lightBack(); break;
    case 65: vStyle = (UInt8)((vStyle + 1) % V_N); vShown[0] = 0; break;
    case 80: if (askText("Find a station (name):", line, 60)) { char r[80]; StrPrintF(r, "find %s", line); request(r); view = 1; page = 0; nrows = 0; StrCopy(aStatus, "busy"); } break;
    case 81: view = 0; page = 0; aSig[0] = 0; loadAll(); break;
    case 82: request("playall"); break;   // this folder and every folder inside it
    case 83: view = 1; page = 0; nrows = 0; request("folders"); break;
    case 86: view = 2; page = 0; nrows = 0; request("pick"); break;
    case 87: view = 0; page = 0; nrows = 0; request("open nc"); break;
    case 88: if (path[0]) { view = 1; page = 0; nrows = 0; request("use"); } break;
    case 89: view = 1; page = 0; nrows = 0; request("folders"); break;
    case 90: request("sync"); StrCopy(saving, "starting"); break;
    default:
      if (b->id >= 70 && b->id < 70 + S_N) { openSource((UInt8)(b->id - 70)); break; }
      if (b->id >= 100 && b->id < 100 + MAXR) {   // a row
        UInt16 i = b->id - 100;
        if (source == S_RADIO) playStation(i);
        else if (source == S_NC && view == 1) { }
        else if (source == S_NC && view == 2) { StrPrintF(line, "pick %u", i); page = 0; request(line); }
        else { StrPrintF(line, rows[i].t == 'd' ? "open %s %u" : "play %u", source == S_NC ? "nc" : "local", i);
               if (rows[i].t != 'd') StrPrintF(line, "play %u", i); else { if (pgDepth < 12) pgStack[pgDepth++] = page; page = 0; }
               request(line); }
      } else if (b->id >= 500 && b->id < 500 + MAXR) {   // play this folder
        StrPrintF(line, "playdir %s %u", source == S_NC ? "nc" : "local", b->id - 500); request(line);
      } else if (b->id >= 300 && b->id < 300 + MAXR) {   // the right end of a row
        UInt16 i = b->id - 300;
        if (source == S_RADIO) { if (view) { editStations(-1, (Int16)i); StrPrintF(line, "Added %s.", rows[i].name); StrCopy(aStatus, "ok"); }
                                 else if (kCustomAlert(RemoveAlert, rows[i].name, NULL, NULL) == 0) editStations((Int16)i, -1); }
        else if (source == S_NC && view == 1) { if (kCustomAlert(FolderAlert, rows[i].name, NULL, NULL) == 0) { StrPrintF(line, "rmfolder %u", i); request(line); } }
        else if (source == S_NC && view == 2) { }
        else if (source == S_FAV) { StrPrintF(line, "unfav %u", i); request(line); }
        else if (source == S_NC && !rows[i].saved) { StrPrintF(line, "save %u", i); request(line); StrCopy(saving, "starting"); }
        else if (kCustomAlert(UnsaveAlert, rows[i].name, NULL, NULL) == 0) { StrPrintF(line, "unsave %u", i); request(line); }
      }
  }
  aSig[0] = 0;
  loadAll();
  draw();
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev, size = sizeof(source);
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  if (PrefGetAppPreferences('Kmpd', 0, &source, &size, false) == noPreferenceFound || source >= S_N) source = S_RADIO;
  { UInt8 v[2]; UInt16 n = sizeof(v);
    if (PrefGetAppPreferences('Kmpd', 1, v, &n, false) != noPreferenceFound && v[0] < V_N) { vStyle = v[0]; vPulse = v[1]; } }
  VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, BASE); VFSFileCreate(vol, BASE "/active");
  openSource(source);
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, !vis ? 3 * SysTicksPerSecond() : SysTicksPerSecond());
    if (kMenuOpen() && kMenu(&e)) continue;
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent || e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) { draw(); continue; }
    if (e.eType == nilEvent) {
      if (source == S_MPD) { if (mLoad()) draw(); else if (!eqOpen && !showQueue && progY >= 0 && !StrCompare(state, "play") && TimGetSeconds() - progAt >= 15) drawProgress(); }
      else if (kMenuOpen()) continue;   // nothing is drawn over an open menu
      else if (loadAll()) draw();
      else if (vis && !popup && !eqOpen) visTick();
      continue;
    }
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      switch (e.data.menu.itemID) {
        case aboutCmd: kAlert(AboutAlert); break;
        case setupCmd: kAlert(SetupAlert); break;
        case stopCmd: request("stop"); break;
        case pulseOnCmd: vPulse = 1; break;
        case pulseOffCmd: vPulse = 0; lightBack(); break;
      }
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  lightBack();
  { UInt8 v[2]; v[0] = vStyle; v[1] = vPulse; PrefSetAppPreferences('Kmpd', 1, 1, v, sizeof(v), false); }
  VFSFileDelete(vol, BASE "/active");
  mActive(false);
  PrefSetAppPreferences('Kmpd', 0, 1, &source, sizeof(source), false);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
