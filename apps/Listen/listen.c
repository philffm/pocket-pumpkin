// Listen: one app for what you hear (design "listen", boards Ls1-Ls9). The view in the popup at the top right:
//   Library   your music: Nextcloud, kept offline, favorites, up next (audio.sh's lists in PALM/Audio, as Music uses them)
//   Radio     your stations (PALM/Audio/stations, shared with Music) and a search on radio-browser.info (listen.sh)
//   Podcasts  subscriptions by feed address, episodes, where you stopped, a player, Nextcloud sync (listen.sh, PALM/Listen)
//   Speakers  the remote for MPD at home (Music's mpdview.h and mpd.sh, PALM/Music)
// Sound goes through audio.sh over Bluetooth; what plays sits in a line at the bottom. Files are Windows-1252.
// PALM/Listen: request (lines for listen.sh), status, found, found.q, podcasts, episodes, podfound, playing, acct,
// synced, sync ("on"/"off", written here), sleep, canresume, cansearch. Times in files are unix seconds, UTC (tz.h).
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#include "../tz.h"

#define LBASE "/PALM/Listen"
#define ABASE "/PALM/Audio"
#define MAXR 160
static UInt16 vol = 0xffff;
#include "../Music/mpdview.h"   // Speakers: Music's MPD remote as it is (ids 1-5 and 200-202)

enum { V_LIB, V_RADIO, V_POD, V_SPK, V_N };   // the number is saved: add new ones at the end
static const char *viewName[V_N] = { "Library", "Radio", "Podcasts", "Speakers" };
enum { L_NC, L_LOCAL, L_FAV, L_QUEUE, L_N };
static const char *libName[L_N] = { "Nextcloud", "Offline", "Favorites", "Up next" };
static const char *libReq[L_N] = { "open nc", "open local", "open fav", "open queue" };
static const char *libSrc[L_N] = { "nc", "local", "fav", "queue" };
enum { P_LIST, P_EPS, P_ADD, P_FOUND, P_PLAYER, P_SYNC };
enum { B_TRIGGER = 50, B_TAB = 60, B_ITEM = 70, B_SOUND = 78, B_SLEEPPOP, B_PREV = 80, B_NEXT, B_BACK, B_BIG, B_CHIP = 90,
       B_PLAY = 100, B_MINI, B_A1 = 110, B_A2, B_A3, B_A4, B_SKIPB = 120, B_PP, B_SKIPF, B_SLEEP = 130 };

typedef struct { char name[64], info[72], id[12]; char t; UInt8 flag; UInt32 a, b, c; } Row;
static Row rows[MAXR];
static UInt16 nrows, page, pages, perPg;
static UInt8 view, lib, psub;
static Boolean popup;
static char curPod[12], podTitle[64], path[64], lStatus[80], aStatus[80], lsig[48];
static char nState[8], nTitle[64], nArtist[48];
static UInt32 nElapsed, nDur, drawnAt;
static Coord listTop, listLeft, rowH = 48;
static UInt16 pgStack[12], pgDepth;
static Boolean waiting;   // the list on file is not yet the one asked for
static char lastPod[12];   // the episode started last from here: Play in the player starts it again where it stopped
static UInt16 lastEp;

// ------------------------------------------------------------------ files
static char *readAll(const char *p) {
  FileRef f;
  UInt32 size = 0, got = 0;
  char *b;
  if (VFSFileOpen(vol, p, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if (size > 200000) size = 200000;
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
static Boolean exists(const char *p) { FileRef f; if (VFSFileOpen(vol, p, vfsModeRead, &f) != errNone) return false; VFSFileClose(f); return true; }
static void append(const char *dir, const char *p, const char *line) {
  FileRef f;
  UInt32 size = 0;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, dir);
  if (VFSFileOpen(vol, p, vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, p) != errNone || VFSFileOpen(vol, p, vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileWrite(f, 1, "\n", NULL);
  VFSFileClose(f);
}
static void lreq(const char *line) { append(LBASE, LBASE "/request", line); }   // listen.sh
static void areq(const char *line) { append(ABASE, ABASE "/request", line); }   // audio.sh
static void copyField(char **p, char *out, UInt16 max, char sep) {
  UInt16 i = 0;
  while (**p && **p != sep && **p != '\n') { if (i < max - 1) out[i++] = **p; (*p)++; }
  out[i] = 0;
  if (**p == sep) (*p)++;
}
static UInt32 numField(char **p) { char t[16]; copyField(p, t, sizeof(t), '|'); return (UInt32)StrAToI(t); }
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
static UInt16 hashOf(const char *p, UInt16 h) {   // a file's text, the line "elapsed:" left out (it ticks)
  char *b = readAll(p), *q;
  if (!b) return h * 31 + 7;
  for (q = b; *q; q++) {
    if ((q == b || q[-1] == '\n') && !StrNCompare(q, "elapsed:", 8)) { while (*q && *q != '\n') q++; if (!*q) break; }
    h = h * 31 + (UInt8)*q;
  }
  MemPtrFree(b);
  return h;
}

// ------------------------------------------------------------------ time (UTC in the files, local on screen)
static void civil(Int32 days, Int16 *y, Int16 *m, Int16 *d) {
  Int32 z = days + 719468, era = (z >= 0 ? z : z - 146096) / 146097, doe = z - era * 146097;
  Int32 yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
  *d = (Int16)(doy - (153 * mp + 2) / 5 + 1); *m = (Int16)(mp < 10 ? mp + 3 : mp - 9); *y = (Int16)(yoe + era * 400 + (*m <= 2));
}
static void dayText(UInt32 unixUtc, char *out) {   // "12 Dec", or "12 Dec 2025" in another year
  Int16 y, m, d, ny, nm, nd;
  Int32 off = ktzOffset();
  if (!unixUtc) { out[0] = 0; return; }
  civil(((Int32)unixUtc + off) / 86400, &y, &m, &d);
  civil(((Int32)ktzUtc() + off) / 86400, &ny, &nm, &nd);
  if (y == ny) StrPrintF(out, "%d %s", d, kMon[m]); else StrPrintF(out, "%d %s %d", d, kMon[m], y);
}
static void hmText(UInt32 unixUtc, char *out) {   // local "08:12", with the day when not today
  Int32 t = (Int32)unixUtc + ktzOffset(), now = (Int32)ktzUtc() + ktzOffset();
  if (t / 86400 == now / 86400) StrPrintF(out, "today %02ld:%02ld", (t % 86400) / 3600, (t % 3600) / 60);
  else { dayText(unixUtc, out); StrPrintF(out + StrLen(out), " %02ld:%02ld", (t % 86400) / 3600, (t % 3600) / 60); }
}
static void hms(UInt32 s, char *out) {   // 41:05 or 1:02:03
  if (s >= 3600) StrPrintF(out, "%lu:%02lu:%02lu", s / 3600, (s / 60) % 60, s % 60); else StrPrintF(out, "%lu:%02lu", s / 60, s % 60);
}

// ------------------------------------------------------------------ the rows of each view
static Boolean podPlaying(char *key, char *id, UInt32 *secs, char *title) {   // PALM/Listen/playing: key id secs start since title
  char *b = readAll(LBASE "/playing"), *p, t[16];
  if (!b) return false;
  p = b;
  copyField(&p, key ? key : t, 12, '\t');
  copyField(&p, id ? id : t, 12, '\t');
  copyField(&p, t, sizeof(t), '\t'); if (secs) *secs = (UInt32)StrAToI(t);
  copyField(&p, t, sizeof(t), '\t'); copyField(&p, t, sizeof(t), '\t');
  if (title) copyField(&p, title, 64, '\n');
  MemPtrFree(b);
  return true;
}
static void loadRows(void) {
  char *b = NULL, *p;
  nrows = 0; path[0] = 0; waiting = false;
  if (view == V_LIB) b = readAll(ABASE "/list");
  else if (view == V_RADIO) b = readAll(psub ? LBASE "/found" : ABASE "/stations");
  else if (view == V_POD) {
    if (psub == P_LIST) b = readAll(LBASE "/podcasts");
    else if (psub == P_EPS) b = readAll(LBASE "/episodes");
    else if (psub == P_FOUND) b = readAll(LBASE "/podfound");
  }
  if (!b) { waiting = view == V_LIB || (view == V_POD && psub == P_EPS); return; }   // not written yet
  if (view == V_LIB) {   // only the list that was asked for
    char want[16];
    StrPrintF(want, "#src %s\n", libSrc[lib]);
    if (StrNCompare(b, want, StrLen(want))) { MemPtrFree(b); waiting = true; return; }
  }
  if (view == V_POD && psub == P_EPS) {
    char want[24];
    StrPrintF(want, "#pod %s\n", curPod);
    if (StrNCompare(b, want, StrLen(want))) { MemPtrFree(b); waiting = true; return; }
  }
  for (p = b; *p && nrows < MAXR; ) {
    Row *r = &rows[nrows];
    MemSet(r, sizeof(Row), 0);
    if (*p == '#') {
      if (!StrNCompare(p, "#path ", 6)) { p += 6; copyField(&p, path, sizeof(path), '\n'); continue; }
      if (!StrNCompare(p, "#title ", 7)) { p += 7; copyField(&p, podTitle, sizeof(podTitle), '\n'); continue; }
      while (*p && *p != '\n') p++;
      if (*p) p++;
      continue;
    }
    if (view == V_LIB) {   // t|name|saved
      char t[4], sv[4];
      copyField(&p, t, sizeof(t), '|'); copyField(&p, r->name, sizeof(r->name), '|'); copyField(&p, sv, sizeof(sv), '|');
      r->t = t[0]; r->flag = sv[0] == '1';
    } else if (view == V_RADIO) {   // url|name|info|uuid
      char u[4];
      copyField(&p, u, sizeof(u), '|'); copyField(&p, r->name, sizeof(r->name), '|'); copyField(&p, r->info, sizeof(r->info), '|');
    } else if (psub == P_LIST) {   // id|new|unplayed|count|newest|fetched|title
      copyField(&p, r->id, sizeof(r->id), '|'); r->a = numField(&p); r->b = numField(&p); r->c = numField(&p);
      numField(&p); numField(&p); copyField(&p, r->name, sizeof(r->name), '|');
    } else if (psub == P_EPS) {   // pub|secs|pos|played|new|title
      UInt32 pub = numField(&p), secs = numField(&p), pos = numField(&p), played = numField(&p), isNew = numField(&p);
      char d[20], m[24];
      copyField(&p, r->name, sizeof(r->name), '|');
      r->a = secs; r->b = pos; r->flag = (UInt8)(played ? 1 : 0); r->t = isNew ? 'n' : 0;
      dayText(pub, d);
      StrCopy(r->info, d);
      if (secs) { StrPrintF(m, "%s%lu min", d[0] ? " \x95 " : "", (secs + 30) / 60); StrCat(r->info, m); }
      if (played) StrCat(r->info, " \x95 played");
      else if (pos && secs > pos) { StrPrintF(m, " \x95 %lu min left", (secs - pos + 30) / 60); StrCat(r->info, m); }
      else if (pos) { char c[12]; hms(pos, c); StrPrintF(m, " \x95 at %s", c); StrCat(r->info, m); }
      else if (isNew) StrCat(r->info, " \x95 new");
    } else {   // podfound: title|info
      copyField(&p, r->name, sizeof(r->name), '|'); copyField(&p, r->info, sizeof(r->info), '|');
    }
    while (*p && *p != '\n') p++;
    if (*p) p++;
    if (r->name[0]) nrows++;
  }
  MemPtrFree(b);
}
// true when what is on screen changed
static Boolean loadAll(void) {
  char *n = readAll(ABASE "/now"), s[48], v[16];
  UInt16 h = 0;
  firstLine(LBASE "/status", lStatus, sizeof(lStatus));
  firstLine(ABASE "/status", aStatus, sizeof(aStatus));
  val(n, "state", nState, sizeof(nState));
  val(n, "title", nTitle, sizeof(nTitle));
  val(n, "artist", nArtist, sizeof(nArtist));
  val(n, "elapsed", v, sizeof(v)); nElapsed = (UInt32)StrAToI(v);
  val(n, "duration", v, sizeof(v)); nDur = (UInt32)StrAToI(v);
  if (n) MemPtrFree(n);
  h = hashOf(ABASE "/now", h); h = hashOf(LBASE "/status", h); h = hashOf(ABASE "/status", h); h = hashOf(LBASE "/playing", h);
  if (view == V_LIB) h = hashOf(ABASE "/list", h);
  if (view == V_RADIO) h = hashOf(psub ? LBASE "/found" : ABASE "/stations", h);
  if (view == V_POD) { h = hashOf(LBASE "/podcasts", h); h = hashOf(LBASE "/episodes", h); h = hashOf(LBASE "/podfound", h);
                       h = hashOf(LBASE "/synced", h); h = hashOf(LBASE "/acct", h); h = hashOf(LBASE "/sleep", h); }
  StrPrintF(s, "%u|%u|%u|%u|%u", h, view, lib, psub, page);
  if (!StrCompare(s, lsig)) return false;
  StrCopy(lsig, s);
  loadRows();
  return true;
}

// ------------------------------------------------------------------ text input
static Boolean askText(const char *label, const char *ok, const char *pre, char *out, UInt16 max) {   // the shared dialog, pre-filled
  UInt16 prev = WinSetCoordinateSystem(kCoordinatesStandard), area = PINGetInputAreaState(), r;
  FormType *frm = FrmInitForm(TextForm);
  FieldType *fld = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, TextField));
  FrmCopyLabel(frm, TextLabel, label);
  FldSetMaxChars(fld, max - 1);
  if (pre && pre[0]) {
    MemHandle h = MemHandleNew(StrLen(pre) + 1);
    if (h) { StrCopy(MemHandleLock(h), pre); MemHandleUnlock(h); FldSetTextHandle(fld, h); }
  }
  CtlSetLabel(FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, TextOK)), ok);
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
static void fit(const char *t, Coord x, Coord y, Coord w) {   // as much as fits, then an ellipsis (current font)
  UInt16 n = StrLen(t);
  if (FntCharsWidth(t, n) <= w) { WinDrawChars(t, n, x, y); return; }
  while (n && FntCharsWidth(t, n) + FntCharsWidth("\x85", 1) > w) n--;
  WinDrawChars(t, n, x, y);
  WinDrawChars("\x85", 1, x + FntCharsWidth(t, n), y);
}
static void dotted(Coord y) { Coord x; for (x = 8; x < W - 8; x += 6) WinDrawPixel(x, y); }
static void wrapText(const char *msg, Coord x, Coord y, Coord w) {
  UInt16 len = StrLen(msg);
  FntSetFont(stdFont);
  while (len) { UInt16 k = FntWordWrap(msg, w); if (!k || k > len) k = len; WinDrawChars(msg, k, x, y); msg += k; len -= k; y += 22; }
}
static void star(Coord sx, Coord sy) {
  static const char *s[10] = { "    ##    ", "    ##    ", "   ####   ", "##########", " ######## ", "  ######  ", "  ######  ", " ###  ### ", " ##    ## ", "##      ##" };
  UInt8 r, c;
  for (r = 0; r < 10; r++) for (c = 0; c < 10; c++) if (s[r][c] == '#') kFill(sx + c * 2, sy + r * 2, 2, 2, true);
}
static void plusBox(Coord sx, Coord sy) { kFrame(sx, sy, 22, 22, 2); kFill(sx + 10, sy + 5, 2, 12, true); kFill(sx + 5, sy + 10, 12, 2, true); }
static void checkBox(Coord x, Coord y, Boolean on) {
  kFrame(x, y, 22, 22, 2);
  if (on) { Coord i; for (i = 0; i < 5; i++) kFill(x + 4 + i, y + 10 + i, 2, 2, true); for (i = 0; i < 9; i++) kFill(x + 8 + i, y + 14 - i, 2, 2, true); }
}
static void folderMark(Coord x, Coord y) { kFrame(x, y + 3, 18, 13, 2); kFill(x, y, 8, 4, true); }
static void savedDot(Coord x, Coord y) { kFill(x + 2, y, 8, 12, true); kFill(x, y + 2, 12, 8, true); }   // ● = kept offline
static void triangle(Coord x, Coord y) { Coord i; for (i = 0; i < 5; i++) kFill(x + i * 3, y + i * 2, 3, 24 - i * 4, true); }
static void speaker(Coord x, Coord y) {   // the little speaker of "Sound to"
  kFill(x, y + 6, 5, 8, true); kFill(x + 5, y + 4, 2, 12, true); kFill(x + 7, y + 2, 2, 16, true); kFill(x + 9, y, 2, 20, true);
  kFill(x + 14, y + 6, 2, 8, true); kFill(x + 18, y + 3, 2, 14, true);
}

// the section head under the title (Back and the pager are in the bar, see bottom())
static Coord header(Coord y, const char *t) {
  pages = nrows && perPg ? (nrows + perPg - 1) / perPg : 1;
  if (page >= pages) page = pages - 1;
  FntSetFont(boldFont);
  fit(t, 12, y + 4, W - 24);
  y += 28;
  kFill(0, y - 3, W, 2, true);
  return y;
}
#define KBAR 56
static Coord miniY(void) { return H - KBAR - 52; }
static void drawMini(void) {   // what plays: title, artist, Play/Pause (Stop for an episode that can't pause yet)
  KButton *k;
  Coord y = miniY();
  Boolean playing = !StrCompare(nState, "play"), ours = exists(LBASE "/playing"), stopOnly = ours && !exists(LBASE "/canresume");
  kFill(0, y, W, 2, true);
  if (!nTitle[0] || !StrCompare(nState, "stop")) {
    kText(!StrNCompare(aStatus, "error", 5) ? kStatusText(aStatus) : "Nothing playing.", 12, y + 16, stdFont, false);
    return;
  }
  FntSetFont(boldFont); fit(nTitle, 12, y + 6, W - 132);
  { char t[80], c[12];
    hms(nElapsed, c);
    StrPrintF(t, "%s \x95 %s", nArtist, c);
    FntSetFont(stdFont); fit(t, 12, y + 27, W - 132); }
  if (ours) kAdd(B_MINI, "", 0, y + 2, W - 120, 48);
  k = kAdd(B_PLAY, stopOnly ? "Stop" : playing ? "Pause" : "Play", W - 110, y + 6, 98, 40); k->inv = true; kDrawButton(k, boldFont);
}
// the bar: Back at the left, up to two buttons, the pager at the right
static void bottom(Boolean back, const char *a1, const char *a2) {
  KButton *k;
  Coord x = 12, y = H - KBAR + 8;
  kFill(0, H - KBAR, W, 2, true);
  if (back) { k = kAdd(B_BACK, "Back", x, y, 70, 40); kDrawButton(k, boldFont); x += 70 + KGAP; }
  if (a1) { Coord w = kTextW(a1, boldFont) + KBTNPAD; k = kAdd(B_A1, a1, x, y, w, 40); kDrawButton(k, boldFont); x += w + KGAP; }
  if (a2) { Coord w = kTextW(a2, boldFont) + KBTNPAD; k = kAdd(B_A2, a2, x, y, w, 40); kDrawButton(k, boldFont); }
  if (pages > 1) {
    char pg[12];
    k = kAdd(B_PREV, "\x8B", W - 150, y, 48, 40); k->off = page == 0; kDrawButton(k, boldFont);
    StrPrintF(pg, "%u / %u", page + 1, pages); kText(pg, W - 77 - kTextW(pg, boldFont) / 2, y + 10, boldFont, false);
    k = kAdd(B_NEXT, "\x9B", W - 60, y, 48, 40); k->off = page + 1 >= pages; kDrawButton(k, boldFont);
  }
}
static void emptyNote(Coord y, const char *msg) { wrapText(msg, 14, y + 10, W - 28); }
static const char *busyOr(const char *st, const char *other) {
  if (!StrNCompare(st, "error", 5) || !StrNCompare(st, "setup", 5)) return kStatusText(st);   // before "waiting": the list may never come
  if (waiting || !StrNCompare(st, "busy", 4)) return "Loading\x85";
  return other;
}
static void statusLine(const char *st) {   // a short line above the player for errors and work in progress
  if (!StrNCompare(st, "busy", 4) || !StrNCompare(st, "error", 5) || !StrNCompare(st, "setup", 5)) {
    char t[90];
    StrPrintF(t, "%s", !StrNCompare(st, "busy", 4) ? st + 5 : kStatusText(st));
    if (!StrNCompare(st, "busy", 4)) StrCat(t, "\x85");
    FntSetFont(stdFont); WinDrawTruncChars(t, StrLen(t), 10, miniY() - 22, W - 20);
  }
}
// the rows: name over info, a right end (drawn by the caller)
static void drawRows(Coord y, Boolean rightEnd) {
  UInt16 i;
  listTop = y; listLeft = 0;
  for (i = page * perPg; i < nrows && i < (page + 1) * perPg; i++) {
    Row *r = &rows[i];
    Coord x = 12;
    if (view == V_LIB && r->t == 'd') { folderMark(12, y + 14); x = 40; }
    if (view == V_LIB && r->t == 'p') { kFill(12, y + 15, 16, 2, true); kFill(12, y + 21, 16, 2, true); kFill(12, y + 27, 10, 2, true); x = 40; }
    if (view == V_POD && psub == P_EPS) {   // a dot for new, a ring for begun, a check for played
      if (r->flag) checkBox(10, y + 13, true);
      else if (r->b) { kFrame(12, y + 16, 16, 16, 2); kFill(16, y + 20, 4, 8, true); }
      else if (r->t == 'n') kFill(14, y + 19, 12, 12, true);
      x = 40;
    }
    FntSetFont(view == V_LIB && r->t == 'd' ? boldFont : (r->info[0] ? boldFont : stdFont));
    fit(r->name, x, y + (r->info[0] ? 4 : 13), W - x - (rightEnd ? 70 : 16));
    if (r->info[0]) { FntSetFont(stdFont); fit(r->info, x, y + 25, W - x - (rightEnd ? 70 : 16)); }
    dotted(y + rowH - 2);
    y += rowH;
  }
}

static void drawLib(Coord y) {
  UInt16 i;
  char t[72];
  perPg = (UInt16)((miniY() - y - 28 - 24) / rowH);
  if (path[0]) StrCopy(t, path); else StrCopy(t, lib == L_NC ? "Your music folders" : lib == L_LOCAL ? "Kept on the Kindle" : lib == L_FAV ? "Your favorites" : "Up next");
  y = header(y, t);
  if (!nrows) emptyNote(y, busyOr(aStatus, lib == L_QUEUE ? "Nothing queued: play a song, a folder or a station." :
                                         lib == L_FAV ? "No favorites yet: tap the heart in Music while something plays." :
                                         lib == L_LOCAL ? "Nothing kept yet: in Nextcloud, tap Save next to an album." : "This folder is empty."));
  drawRows(y, true);
  for (i = page * perPg; i < nrows && i < (page + 1) * perPg; i++) {   // right ends
    Coord ry = y + (i - page * perPg) * rowH;
    Row *r = &rows[i];
    if (lib == L_NC) { if (r->flag) savedDot(W - 30, ry + 16); else { kFrame(W - 58, ry + 10, 52, 26, 2); kText("Save", W - 32 - kTextW("Save", stdFont) / 2, ry + 13, stdFont, false); } }
    if (lib == L_FAV) kText("Remove", W - 62, ry + 13, stdFont, false);
    if (r->t == 'd' && (lib == L_NC || lib == L_LOCAL)) triangle(W - (lib == L_NC ? 92 : 40), ry + 12);
  }
  bottom((lib == L_NC || lib == L_LOCAL) && path[0], lib == L_NC || lib == L_LOCAL || (lib == L_FAV && nrows) ? "Play all" : NULL, NULL);
}

static void drawRadio(Coord y) {
  KButton *k;
  UInt16 i;
  char t[80];
  k = kAdd(B_BIG, "Search radio-browser.info\x85", 6, y, W - 12, 38); kDrawButton(k, boldFont);
  y += 46;
  if (psub) {   // the field to search in: name, country, language, tag
    static const char *by[4] = { "Name", "Country", "Language", "Tag" }, *key[4] = { "name", "country", "language", "tag" };
    char q[72], *p = q, field[12];
    Coord cw = (W - 12) / 4;
    firstLine(LBASE "/found.q", q, sizeof(q));
    copyField(&p, field, sizeof(field), '|');
    for (i = 0; i < 4; i++) {
      k = kAdd((UInt16)(B_CHIP + i), by[i], 6 + i * cw, y, cw - 4, 30); k->on = !StrCompare(field, key[i]); kDrawButton(k, stdFont);
    }
    y += 38;
    StrPrintF(t, "\"%s\" \x95 %u found", p, nrows);
  } else StrPrintF(t, "Your stations \x95 %u", nrows);
  perPg = (UInt16)((miniY() - y - 28 - 24) / rowH);
  y = header(y, t);
  if (!nrows) emptyNote(y, busyOr(lStatus, psub ? "Nothing found: try another word, or search by tag." : "No stations yet: search for one, then tap + to keep it."));
  drawRows(y, true);
  for (i = page * perPg; i < nrows && i < (page + 1) * perPg; i++) {
    Coord ry = y + (i - page * perPg) * rowH;
    if (psub) plusBox(W - 40, ry + 12); else star(W - 40, ry + 13);
  }
  statusLine(lStatus);
  bottom(psub != 0, NULL, NULL);
}

static Coord pbY = -1;    // where the player's bar is, for its own small update
static UInt32 pbSecs;
static void drawPlayerBar(UInt32 el) {
  char a[12], b[12], t[16];
  Coord y = pbY, bw = W - 24;
  if (y < 0) return;
  kFill(12, y, bw, 42, false);
  kFrame(12, y, bw, 14, 2);
  if (pbSecs) kFill(14, y + 2, (Coord)((UInt32)(bw - 4) * (el > pbSecs ? pbSecs : el) / pbSecs), 10, true);
  hms(el, a); kText(a, 12, y + 20, boldFont, false);
  if (pbSecs) { hms(pbSecs > el ? pbSecs - el : 0, b); StrPrintF(t, "-%s", b); kText(t, W - 12 - kTextW(t, boldFont), y + 20, boldFont, false); }
  drawnAt = TimGetSeconds();
}
static void drawPlayer(Coord y) {
  KButton *k;
  char key[12], id[12], title[64], t[80], a[12], b[12];
  UInt32 secs = 0, el = 0;
  Boolean ours = podPlaying(key, id, &secs, title), resume = exists(LBASE "/canresume"), playing = !StrCompare(nState, "play");
  Coord bw;
  if (!ours) { StrCopy(title, nTitle); }
  if (ours && !StrCompare(nTitle, title)) el = nElapsed;
  if (!secs) secs = nDur;
  y += 10;
  FntSetFont(largeBoldFont); fit(title[0] ? title : "Nothing playing", 12, y, W - 24);
  y += 30;
  { char pn[64]; pn[0] = 0;
    if (ours) {   // the podcast's name, from the list
      char *f = readAll(LBASE "/podcasts"), *p, rid[12];
      if (f) { for (p = f; *p; ) { copyField(&p, rid, sizeof(rid), '|'); if (!StrCompare(rid, id)) { UInt16 k; for (k = 0; k < 5; k++) { char z[16]; copyField(&p, z, sizeof(z), '|'); } copyField(&p, pn, sizeof(pn), '|'); break; } while (*p && *p != '\n') p++; if (*p) p++; } MemPtrFree(f); }
    }
    FntSetFont(stdFont); fit(pn[0] ? pn : nArtist, 12, y, W - 24); }
  y += 34;
  bw = W - 24; (void)bw; (void)a; (void)b;
  pbY = y; pbSecs = secs;
  drawPlayerBar(el);
  y += 52;
  { Coord cx = W / 2;
    k = kAdd(B_SKIPB, "<< 30", cx - 186, y, 110, 48); k->off = !resume || !ours; kDrawButton(k, boldFont);
    k = kAdd(B_PP, resume || !ours ? (playing ? "Pause" : "Play") : (playing ? "Stop" : "Play"), cx - 60, y, 120, 48); k->inv = true; kDrawButton(k, boldFont);
    k = kAdd(B_SKIPF, "30 >>", cx + 76, y, 110, 48); k->off = !resume || !ours; kDrawButton(k, boldFont); }
  y += 62;
  { static const char *sl[4] = { "Off", "15 min", "30 min", "60 min" };
    char e[16];
    UInt32 end = 0;
    UInt16 i;
    Coord x = 130, cw = (W - 136) / 4;
    firstLine(LBASE "/sleep", e, sizeof(e)); end = (UInt32)StrAToI(e);
    kText("Sleep timer", 12, y + 7, boldFont, false);
    for (i = 0; i < 4; i++) {
      k = kAdd((UInt16)(B_SLEEP + i), sl[i], x + i * cw, y, cw - 4, 32);
      k->on = i == 0 ? end == 0 : false; kDrawButton(k, stdFont);
    }
    y += 38;
    if (end > ktzUtc()) { StrPrintF(t, "Stops in %lu min", (end - ktzUtc() + 59) / 60); kText(t, 130, y, stdFont, false); }
    y += 26; }
  { char bt[64], *p, dev[48];
    char *f = readAll(ABASE "/bt");
    dev[0] = 0;
    if (f) { for (p = f; *p; ) { if (!StrNCompare(p, "connected ", 10)) { p += 10; copyField(&p, dev, sizeof(dev), '\n'); break; } while (*p && *p != '\n') p++; if (*p) p++; } MemPtrFree(f); }
    speaker(12, y + 2);
    StrPrintF(bt, "Sound to: %s", dev[0] ? dev : "no speaker connected");
    FntSetFont(stdFont); WinDrawTruncChars(bt, StrLen(bt), 42, y + 2, W - 54);
    kText("Change it in System > Bluetooth.", 42, y + 24, stdFont, false); }
  if (!resume && ours) wrapText("This Kindle can't pause an episode or jump in it yet: Stop keeps where you are, and it starts from the beginning.", 12, y + 56, W - 24);
  pages = 1; bottom(true, "Stop", NULL);
}

static void drawSync(Coord y) {
  KButton *k;
  char acct[80], name[40], *p, host[48], s[64], t[128], when[24];
  Boolean on;
  firstLine(LBASE "/sync", s, sizeof(s)); on = !StrCompare(s, "on");
  y += 10;
  kText("Sync with Nextcloud", 12, y + 8, boldFont, false);
  k = kAdd(B_BIG, on ? "On" : "Off", W - 96, y, 84, 36); k->inv = on; kDrawButton(k, boldFont);
  y += 50;
  wrapText("The same subscriptions on every device, and every device continues where you stopped (GPodderSync on your Nextcloud, as AntennaPod uses it).", 12, y, W - 24);
  y += 92;
  firstLine(LBASE "/acct", acct, sizeof(acct));
  if (acct[0]) { p = acct; copyField(&p, name, sizeof(name), '|'); copyField(&p, host, sizeof(host), '|'); StrPrintF(t, "Account: %s (%s)", name, host); }
  else StrCopy(t, on ? "Account: none yet." : "Account: chosen in Accounts.");
  FntSetFont(boldFont); WinDrawTruncChars(t, StrLen(t), 12, y, W - 24);
  y += 28;
  if (!acct[0]) { wrapText("In Accounts, add your Nextcloud with an app password and switch on Podcasts.", 12, y, W - 24); y += 48; }
  firstLine(LBASE "/synced", s, sizeof(s));
  if (s[0]) { p = s; hmText(numField(&p), when); StrPrintF(t, "Last sync %s \x95 %s", when, p); }
  else StrCopy(t, "Not synced yet.");
  kText(t, 12, y, stdFont, false);
  y += 26;
  if (!StrNCompare(lStatus, "error", 5) || !StrNCompare(lStatus, "setup", 5) || !StrNCompare(lStatus, "busy", 4)) wrapText(busyOr(lStatus, ""), 12, y, W - 24);
  pages = 1; bottom(true, on ? "Sync now" : NULL, NULL);
}

static void drawPod(Coord y) {
  KButton *k;
  UInt16 i;
  char t[80];
  if (psub == P_PLAYER) { drawPlayer(y); return; }
  if (psub == P_SYNC) { drawSync(y); return; }
  if (psub == P_ADD) {
    k = kAdd(B_BIG, "Add by RSS address\x85", 6, y + 6, W - 12, 40); k->inv = true; kDrawButton(k, boldFont);
    if (exists(LBASE "/cansearch")) { k = kAdd(B_CHIP, "Search the gpodder.net directory\x85", 6, y + 56, W - 12, 40); kDrawButton(k, boldFont); }
    wrapText("Most podcasts show their RSS address on their web page (\"RSS\", \"Feed\" or \"Subscribe\"). Type it in full, with https://.", 12, y + 112, W - 24);
    statusLine(lStatus);
    pages = 1; bottom(true, NULL, NULL);
    return;
  }
  if (psub == P_LIST) { k = kAdd(B_BIG, "Add podcast\x85", 6, y, W - 12, 38); kDrawButton(k, boldFont); y += 46; }
  perPg = (UInt16)((miniY() - y - 28 - 24) / rowH);
  if (psub == P_LIST) StrPrintF(t, "Subscriptions \x95 %u", nrows);
  else if (psub == P_EPS) StrCopy(t, podTitle);
  else StrCopy(t, "Found");
  y = header(y, t);
  if (!nrows) emptyNote(y, busyOr(lStatus, psub == P_LIST ? "No podcasts yet: Add podcast\x85 with its RSS address." : psub == P_FOUND ? "Nothing found." : "No episodes."));
  if (psub == P_LIST) for (i = 0; i < nrows; i++) {
    Row *r = &rows[i];
    if (r->a) StrPrintF(r->info, "%lu new \x95 %lu episodes", r->a, r->c);
    else if (!r->b && r->c) StrPrintF(r->info, "all played \x95 %lu episodes", r->c);
    else StrPrintF(r->info, "%lu unplayed \x95 %lu episodes", r->b, r->c);
  }
  drawRows(y, psub != P_LIST);
  for (i = page * perPg; i < nrows && i < (page + 1) * perPg; i++) {
    Coord ry = y + (i - page * perPg) * rowH;
    if (psub == P_EPS) checkBox(W - 40, ry + 12, rows[i].flag);
    if (psub == P_FOUND) plusBox(W - 40, ry + 12);
  }
  statusLine(lStatus);
  if (psub == P_LIST) bottom(false, "Refresh", "Sync\x85");
  else bottom(true, psub == P_EPS ? "All played" : NULL, NULL);
}

static void drawPopup(void) {   // the views, then the sound line
  UInt8 i;
  Coord x = W - 196, y = KTITLE, w = 190, h = 42;
  UInt8 n = view == V_LIB ? L_N : 0;   // the lists of the library; the views are tabs
  Coord tall = n * h + (n ? 3 : 0) + h;
  char dev[48], *f = readAll(ABASE "/bt"), *p;
  dev[0] = 0;
  if (f) { for (p = f; *p; ) { if (!StrNCompare(p, "connected ", 10)) { p += 10; copyField(&p, dev, sizeof(dev), '\n'); break; } while (*p && *p != '\n') p++; if (*p) p++; } MemPtrFree(f); }
  kFill(x - 2, y - 2, w + 4, tall + 4, true);
  kFill(x, y, w, tall, false);
  for (i = 0; i < n; i++) {
    kAdd((UInt16)(B_ITEM + i), libName[i], x, y + i * h, w, h);
    if (i == lib) kFill(x + 2, y + i * h + 2, w - 4, h - 4, true);
    kText(libName[i], x + 14, y + i * h + 11, boldFont, i == lib);
  }
  if (n) kFill(x, y + n * h, w, 3, true);
  kAdd(B_SOUND, "", x, y + n * h + (n ? 3 : 0), w, h);
  { char t[64]; StrPrintF(t, "Sound: %s", dev[0] ? dev : "no speaker");
    FntSetFont(boldFont); WinDrawTruncChars(t, StrLen(t), x + 14, y + n * h + (n ? 3 : 0) + 11, w - 20); }
}

static void draw(void) {
  Coord y;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  pbY = -1;
  kTitle("Listen", NULL);
  { const char *lab = view == V_LIB ? libName[lib] : "Sound";
    Coord tw = kTextW(lab, boldFont) + 34, x = W - tw - 6;
    kFill(x, 3, tw, 26, true); kFill(x + 2, 5, tw - 4, 22, false);
    kFill(x + 8, 12, 11, 2, true); kFill(x + 10, 14, 7, 2, true); kFill(x + 12, 16, 3, 2, true);
    kText(lab, x + 24, 7, boldFont, false);
    kAdd(B_TRIGGER, "", x, 0, tw, KTITLE); }
  y = KTITLE + 6;
  { UInt8 i; Coord tw = W / V_N;   // the four views, as tabs
    for (i = 0; i < V_N; i++) {
      KButton *k = kAdd((UInt16)(B_TAB + i), viewName[i], 4 + i * tw, y, tw - 4, 34);
      k->on = i == view; kDrawButton(k, stdFont);
    }
    y += 42; mOff = 42; }
  perPg = 1;
  if (view == V_SPK) mDrawAll();
  else {
    if (view == V_LIB) drawLib(y);
    else if (view == V_RADIO) drawRadio(y);
    else drawPod(y);
    if (!(view == V_POD && psub == P_PLAYER)) drawMini();
  }
  if (popup) { kClear(); drawPopup(); }   // only the list can be hit while it is open
  drawnAt = TimGetSeconds();
}

// ------------------------------------------------------------------ taps
static void openView(UInt8 v) {
  view = v; page = 0; pgDepth = 0; popup = false; lsig[0] = 0;
  if (v == V_SPK) { mActive(true); mLoad(); } else mActive(false);
  if (v == V_LIB) areq(libReq[lib]);
  if (v == V_POD && (psub == P_EPS || psub == P_FOUND)) psub = P_LIST;
  loadAll();
}
static Int16 rowAt(Coord x, Coord y) {   // the row under a tap, -1: none
  UInt16 i;
  if (y < listTop || y >= listTop + (Coord)perPg * rowH || y >= miniY()) return -1;
  i = page * perPg + (UInt16)((y - listTop) / rowH);
  (void)x;
  return i < nrows ? (Int16)i : -1;
}
static void tapRow(UInt16 i, Boolean rightEnd, Coord x) {
  char line[96];
  Row *r = &rows[i];
  if (view == V_LIB) {
    Boolean folder = r->t == 'd';
    if (folder && (lib == L_NC || lib == L_LOCAL) && x >= W - (lib == L_NC ? 104 : 56) && x < W - (lib == L_NC ? 60 : 0)) {
      StrPrintF(line, "playdir %s %u", libSrc[lib], i); areq(line); return; }
    if (rightEnd && lib == L_NC) {
      if (!r->flag) { StrPrintF(line, "save %u", i); areq(line); }
      else if (kCustomAlert(UnsaveAlert, r->name, NULL, NULL) == 0) { StrPrintF(line, "unsave %u", i); areq(line); }
      return;
    }
    if (rightEnd && lib == L_FAV) { StrPrintF(line, "unfav %u", i); areq(line); return; }
    if (folder) { StrPrintF(line, "open %s %u", libSrc[lib], i); if (pgDepth < 12) pgStack[pgDepth++] = page; page = 0; }
    else StrPrintF(line, "play %u", i);
    areq(line);
  } else if (view == V_RADIO) {
    if (rightEnd && psub) {   // keep it in your stations (the line as it is: url|name|info|uuid)
      char *f = readAll(LBASE "/found"), *p, *e;
      UInt16 k = 0;
      if (!f) return;
      for (p = f; *p && k < i; p++) if (*p == '\n') k++;
      if (*p) { e = StrChr(p, '\n'); if (e) *e = 0; append(ABASE, ABASE "/stations", p); StrPrintF(line, "Kept %s in your stations.", r->name); kCustomAlert(InfoAlert, line, NULL, NULL); }
      MemPtrFree(f);
    } else if (rightEnd) {   // out of your stations
      if (kCustomAlert(RemoveAlert, r->name, NULL, NULL) == 0) {
        char *f = readAll(ABASE "/stations"), *out, *p;
        UInt32 k = 0;
        UInt16 n = 0;
        if (!f) return;
        if ((out = MemPtrNew(StrLen(f) + 2)) != NULL) {
          for (p = f; *p; n++) {
            char *e = StrChr(p, '\n');
            UInt32 len = e ? (UInt32)(e - p + 1) : StrLen(p);
            if (n != i) { MemMove(out + k, p, len); k += len; if (!e) out[k++] = '\n'; }
            p += len;
          }
          kWriteFile(ABASE, ABASE "/stations", out, k);
          MemPtrFree(out);
        }
        MemPtrFree(f);
      }
    } else { StrPrintF(line, "rplay %s %u", psub ? "found" : "fav", i); lreq(line); StrCopy(nState, "play"); StrCopy(nTitle, r->name); StrCopy(nArtist, "Radio"); }
  } else if (view == V_POD) {
    if (psub == P_LIST) { StrCopy(curPod, r->id); StrCopy(podTitle, r->name); StrPrintF(line, "open %s", r->id); lreq(line); psub = P_EPS; page = 0; nrows = 0; }
    else if (psub == P_EPS && rightEnd) { StrPrintF(line, "%s %s %u", r->flag ? "unplayed" : "played", curPod, i); lreq(line); r->flag = !r->flag; }
    else if (psub == P_EPS) { StrPrintF(line, "play %s %u", curPod, i); lreq(line); StrCopy(lastPod, curPod); lastEp = i; psub = P_PLAYER; StrCopy(nTitle, r->name); StrCopy(nArtist, podTitle); StrCopy(nState, "play"); nElapsed = r->flag ? 0 : r->b; }
    else if (psub == P_FOUND && rightEnd) { StrPrintF(line, "sub %u", i); lreq(line); StrCopy(lStatus, "busy subscribing"); }
  }
}
static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  char line[300], words[256];
  if (popup) {
    popup = false;
    if (b && b->id >= B_ITEM && b->id < B_ITEM + L_N && view == V_LIB) { lib = (UInt8)(b->id - B_ITEM); page = 0; pgDepth = 0; areq(libReq[lib]); nrows = 0; }
    else if (b && b->id == B_SOUND) {
      char dev[48], msg[200], *f = readAll(ABASE "/bt"), *p;
      dev[0] = 0;
      if (f) { for (p = f; *p; ) { if (!StrNCompare(p, "connected ", 10)) { p += 10; copyField(&p, dev, sizeof(dev), '\n'); break; } while (*p && *p != '\n') p++; if (*p) p++; } MemPtrFree(f); }
      StrPrintF(msg, "Sound goes to: %s.\n\nPair or change the speaker in System > Bluetooth. Volume and sound presets are behind the sun in the dock.", dev[0] ? dev : "no Bluetooth speaker connected");
      kCustomAlert(InfoAlert, msg, NULL, NULL);
    }
    lsig[0] = 0; loadAll(); draw();
    return;
  }
  if (view == V_SPK && !(b && (b->id == B_TRIGGER || (b->id >= B_TAB && b->id < B_TAB + V_N)))) { mTap(x, y); return; }
  if (!b) {
    Int16 i = rowAt(x, y);
    if (i >= 0) { tapRow((UInt16)i, x >= W - 64, x); lsig[0] = 0; loadAll(); draw(); }
    return;
  }
  switch (b->id) {
    case B_TRIGGER: popup = true; draw(); return;
    case B_TAB: case B_TAB + 1: case B_TAB + 2: case B_TAB + 3: if (b->id - B_TAB != view) openView((UInt8)(b->id - B_TAB)); break;
    case B_PREV: if (page) page--; break;
    case B_NEXT: if (page + 1 < pages) page++; break;
    case B_PLAY: case B_PP:
      if (b->id == B_PP && !StrCompare(nState, "stop") && psub == P_PLAYER) {   // play again what was last played
        if (lastPod[0]) { lreq("again"); StrCopy(nState, "play"); }
        else areq("resume");
        break;
      }
      if (exists(LBASE "/playing") && !exists(LBASE "/canresume")) { lreq("stop"); StrCopy(nState, "stop"); }
      else { areq(!StrCompare(nState, "play") ? "pause" : "resume"); StrCopy(nState, !StrCompare(nState, "play") ? "pause" : "play"); }
      break;
    case B_MINI: view = V_POD; psub = P_PLAYER; break;
    case B_SKIPB: lreq("skip -30"); break;
    case B_SKIPF: lreq("skip +30"); break;
    case B_BACK:
      if (view == V_LIB) { areq("up"); page = pgDepth ? pgStack[--pgDepth] : 0; }
      else if (view == V_RADIO) { psub = 0; page = 0; }
      else if (view == V_POD) { psub = psub == P_FOUND ? P_ADD : P_LIST; page = 0; }
      break;
    case B_BIG:
      if (view == V_RADIO) {
        char q[72], *p = q, field[12];
        firstLine(LBASE "/found.q", q, sizeof(q)); copyField(&p, field, sizeof(field), '|');
        if (askText("Find a station:", "Search", p, words, 60)) {
          StrPrintF(line, "find %s %s", psub && field[0] ? field : "name", words); lreq(line);
          psub = 1; page = 0; nrows = 0; StrCopy(lStatus, "busy looking");
        }
      } else if (view == V_POD && psub == P_LIST) { psub = P_ADD; }
      else if (view == V_POD && psub == P_ADD) {
        if (askText("RSS address of the podcast:", "Add", "https://", words, sizeof(words))) {
          if (StrCompare(words, "https://") && StrCompare(words, "http://")) { StrPrintF(line, "add %s", words); lreq(line); psub = P_LIST; StrCopy(lStatus, "busy reading the feed"); } }
      } else if (view == V_POD && psub == P_SYNC) {
        char s[8];
        firstLine(LBASE "/sync", s, sizeof(s));
        if (!StrCompare(s, "on")) kWriteFile(LBASE, LBASE "/sync", "off\n", 4);
        else { kWriteFile(LBASE, LBASE "/sync", "on\n", 3); lreq("sync"); StrCopy(lStatus, "busy syncing"); }
      }
      break;
    case B_A1:
      if (view == V_LIB) areq(lib == L_FAV ? "play 0" : "playall");
      else if (view == V_POD && psub == P_LIST) { lreq("refresh"); StrCopy(lStatus, "busy refreshing"); }
      else if (view == V_POD && psub == P_EPS) { StrPrintF(line, "allplayed %s", curPod); lreq(line); }
      else if (view == V_POD && psub == P_PLAYER) { lreq("stop"); StrCopy(nState, "stop"); }
      else if (view == V_POD && psub == P_SYNC) { lreq("sync"); StrCopy(lStatus, "busy syncing"); }
      break;
    case B_A2:
      if (view == V_POD && psub == P_LIST) psub = P_SYNC;
      break;
    default:
      if (b->id >= B_CHIP && b->id < B_CHIP + 4) {
        UInt16 c = b->id - B_CHIP;
        if (view == V_LIB) { lib = (UInt8)c; page = 0; pgDepth = 0; areq(libReq[lib]); nrows = 0; }
        else if (view == V_RADIO) {   // the same words, another field
          static const char *key[4] = { "name", "country", "language", "tag" };
          char q[72], *p = q, field[12];
          firstLine(LBASE "/found.q", q, sizeof(q)); copyField(&p, field, sizeof(field), '|');
          if (*p) { StrPrintF(line, "find %s %s", key[c], p); lreq(line); page = 0; nrows = 0; StrCopy(lStatus, "busy looking"); }
        } else if (view == V_POD && psub == P_ADD) {
          if (askText("Words to look for:", "Search", NULL, words, 60)) { StrPrintF(line, "search %s", words); lreq(line); psub = P_FOUND; page = 0; nrows = 0; StrCopy(lStatus, "busy looking"); }
        }
      } else if (b->id >= B_SLEEP && b->id < B_SLEEP + 4) {
        static const char *m[4] = { "sleep off", "sleep 15", "sleep 30", "sleep 60" };
        lreq(m[b->id - B_SLEEP]);
      }
  }
  lsig[0] = 0;
  loadAll();
  draw();
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev, size;
  UInt32 it = vfsIteratorStart;
  UInt8 saved[3];
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  size = sizeof(saved);
  if (PrefGetAppPreferences('Klis', 0, saved, &size, false) != noPreferenceFound && size == sizeof(saved) && saved[0] < V_N && saved[1] < L_N) {
    view = saved[0]; lib = saved[1]; psub = saved[2] == P_SYNC ? P_SYNC : P_LIST;
  } else { view = V_RADIO; lib = L_NC; psub = P_LIST; }
  { char lp[16]; UInt16 n = sizeof(lp);
    if (PrefGetAppPreferences('Klis', 1, lp, &n, false) != noPreferenceFound && n == sizeof(lp)) {
      lp[12] = 0; StrCopy(lastPod, lp); lastEp = (UInt16)((UInt8)lp[13] | ((UInt8)lp[14] << 8)); } }
  VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, LBASE); VFSDirCreate(vol, ABASE);
  VFSFileCreate(vol, ABASE "/active");   // audio.sh looks at Bluetooth more often while an app shows it
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, 2 * SysTicksPerSecond());
    if (kMenuOpen() && kMenu(&e)) continue;
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent) { openView(view); draw(); continue; }
    if (e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) { draw(); continue; }
    if (e.eType == nilEvent) {
      if (kMenuOpen() || popup) continue;   // nothing is drawn over an open menu or the popup
      if (view == V_SPK) { if (mLoad()) draw(); else if (!showQueue && progY >= 0 && !StrCompare(state, "play") && TimGetSeconds() - progAt >= 15) drawProgress(); }
      else if (loadAll()) draw();
      else if (view == V_POD && psub == P_PLAYER && !StrCompare(nState, "play") && TimGetSeconds() - drawnAt >= 10) {
        char title[64];
        if (podPlaying(NULL, NULL, NULL, title) && !StrCompare(title, nTitle)) drawPlayerBar(nElapsed);   // only the bar and the times
      }
      continue;
    }
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      switch (e.data.menu.itemID) {
        case aboutCmd: kAlert(AboutAlert); break;
        case stopCmd: if (exists(LBASE "/playing")) lreq("stop"); else areq("stop"); break;
        case refreshCmd: lreq("refresh"); StrCopy(lStatus, "busy refreshing"); break;
        case syncCmd: view = V_POD; psub = P_SYNC; break;
        case speakersCmd: kAlert(SetupAlert); break;
        case syncMusicCmd: areq("sync"); break;
        case unsubCmd:
          if (view == V_POD && psub == P_EPS) {
            char line[40];
            if (kCustomAlert(UnsubAlert, podTitle, NULL, NULL) == 0) { StrPrintF(line, "unsub %s", curPod); lreq(line); psub = P_LIST; page = 0; }
          } else kCustomAlert(InfoAlert, "Open a podcast first, then Unsubscribe.", NULL, NULL);
          break;
      }
      lsig[0] = 0; loadAll(); draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  saved[0] = view; saved[1] = lib; saved[2] = psub;
  PrefSetAppPreferences('Klis', 0, 1, saved, sizeof(saved), false);
  { char lp[16]; MemSet(lp, sizeof(lp), 0); StrCopy(lp, lastPod); lp[13] = (char)(lastEp & 0xff); lp[14] = (char)(lastEp >> 8);
    PrefSetAppPreferences('Klis', 1, 1, lp, sizeof(lp), false); }
  VFSFileDelete(vol, ABASE "/active");
  mActive(false);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
