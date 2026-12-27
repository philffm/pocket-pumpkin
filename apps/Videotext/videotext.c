// Videotext: teletext on e-ink, 40 x 24 block characters. Pages from ORF, ARD, HR, NOS, SVT, SRF, CT and RTVE (live), from other
// German stations (a community scraper, a few times a day), from news feeds (BBC, ABC, RNZ, Japan Times), and pages of your own made from the weather and departures the Kindle already has.
// The helper videotext.sh writes each page to PALM/Videotext/page; tap a page number, or type three digits.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#define KMAXB 48   // the picker: every station and country
#include "../kui.h"
#include "font8x8.h"

#define CREATOR 'Kvtx'
#define BASE "/PALM/Videotext"
#define ROWS 24
#define COLS 40

enum { B_STATION = 1, B_PREV, B_HOME, B_NEXT, B_PICK = 20, B_JUMP = 60, B_LAND = 90 };
#define NJUMP 12

static const char *stName[] = { "My pages", "ORF 1", "ORF 2", "ORF III", "ORF Sport+", "ARD", "WDR", "NDR", "SWR", "SR", "HR", "BBC", "NOS", "SVT", "SRF", "CT", "RTVE", "ABC AU", "RNZ", "Japan" };
static const char *stId[] = { "me", "orf1", "orf2", "orfiii", "sportplus", "ard", "wdr", "ndr", "swr_bw", "sr", "hr", "bbc", "nos", "svt", "srf", "ct", "rtve", "abc", "rnz", "jt" };
#define NST 20   // saved as a number: new stations go at the end
// the station picker's filter chips, and the country of each station
static const char *landName[] = { "All", "DE", "AT", "CH", "NL", "SE", "UK", "CZ", "ES", "APAC", "Mine" };
static const UInt8 land[NST] = { 10, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 6, 4, 5, 3, 7, 8, 9, 9, 9 };
#define NLAND 11
static UInt16 filter;

static UInt16 vol = 0xffff;
static UInt8 ch[ROWS][COLS];
static char at[ROWS][COLS];
static Boolean have, picking, waiting;
static UInt16 station, pageNo = 100, sub = 1, prevPage, nextPage, nextSub;
static char stamp[32], note[64], typed[4];
static UInt32 seq, askedAt;
static Coord gx, gy, cw, rh;   // the grid on screen

static char *readAll(const char *path) {
  FileRef f;
  UInt32 size = 0, got = 0;
  char *p;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if (size > 8000) size = 8000;
  if ((p = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, p, &got); p[got] = 0; }
  VFSFileClose(f);
  return p;
}

static const char *number(const char *p, UInt16 *out) {
  UInt32 n = 0;
  while (*p == ' ') p++;
  while (*p >= '0' && *p <= '9') n = n * 10 + (*p++ - '0');
  *out = (UInt16)n;
  return p;
}

// the page file: "station page sub prev next nextsub stamp", then 24 times 40 characters and 40 attributes
static void load(void) {
  char *d = readAll(BASE "/page"), *p, *e;
  UInt16 r, i;
  have = false;
  if (!d) return;
  if ((e = StrChr(d, '\n')) != NULL) {
    *e = 0;
    p = StrChr(d, ' ');
    if (p) {
      *p = 0;
      for (i = 0; i < NST; i++) if (!StrCompare(d, stId[i])) station = i;
      p = (char *)number(p + 1, &pageNo);
      p = (char *)number(p, &sub);
      p = (char *)number(p, &prevPage);
      p = (char *)number(p, &nextPage);
      p = (char *)number(p, &nextSub);
      while (*p == ' ') p++;
      StrNCopy(stamp, p, sizeof(stamp) - 1); stamp[sizeof(stamp) - 1] = 0;
      p = e + 1;
      MemSet(ch, sizeof(ch), ' '); MemSet(at, sizeof(at), 't');
      for (r = 0; r < ROWS * 2 && *p; r++) {
        for (i = 0; *p && *p != '\n'; p++, i++) if (i < COLS) { if (r & 1) at[r / 2][i] = *p; else ch[r / 2][i] = (UInt8)*p; }
        if (*p) p++;
      }
      have = r == ROWS * 2;
    }
  }
  MemPtrFree(d);
}

static void savePrefs(void) {
  UInt16 v[2];
  v[0] = station; v[1] = pageNo >= 100 ? pageNo : 100;   // not the contents or sources page
  PrefSetAppPreferences(CREATOR, 0, 1, v, sizeof(v), true);
}

static void request(UInt16 st, UInt16 p, UInt16 s) {
  char line[48];
  station = st; typed[0] = 0; picking = false;
  seq = (seq + 1) % 100000;
  StrPrintF(line, "%s %u %u %lu\n", stId[st], p, s, seq);
  kWriteFile(BASE, BASE "/request", line, StrLen(line));
  waiting = true; askedAt = TimGetSeconds();
  if (p < 100) StrPrintF(note, "%s \x85", p ? "Sources" : "Contents");
  else StrPrintF(note, "%s %u \x85", stName[st], p);
}

// the helper's answer to the last request; true when there is something new to show
static Boolean poll(void) {
  char *s, *p, *nl;
  UInt16 n;
  Boolean changed = false;
  if (!waiting) return false;
  if ((s = readAll(BASE "/status")) != NULL) {
    if ((nl = StrChr(s, '\n')) != NULL) *nl = 0;
    p = StrChr(s, ' ');
    if (p) {
      p = (char *)number(p + 1, &n);
      if (n == (UInt16)seq) {
        if (!StrNCompare(s, "ok ", 3)) { waiting = false; note[0] = 0; load(); savePrefs(); changed = true; }
        else if (!StrNCompare(s, "error ", 6)) {
          waiting = false; changed = true;
          if (*p == ':') p++;
          while (*p == ' ') p++;
          StrNCopy(note, p, sizeof(note) - 1); note[sizeof(note) - 1] = 0;
        } else if (!StrNCompare(s, "busy ", 5) && StrNCompare(note, "Loading the station", 19)) { StrCopy(note, "Loading the station \x85"); changed = true; }
      }
    }
    MemPtrFree(s);
  }
  if (waiting && TimGetSeconds() - askedAt > 120) { waiting = false; StrCopy(note, "No answer. System > About > Reboot OS."); changed = true; }
  return changed;
}

// ------------------------------------------------------------------ jump marks
static Boolean digit(UInt16 r, Int16 c) { return c >= 0 && c < COLS && at[r][c] != 'm' && at[r][c] != 'n' && ch[r][c] >= '0' && ch[r][c] <= '9'; }
static UInt16 jump[NJUMP], njump;
static char jumpName[NJUMP][4];

static char cell(UInt16 r, Int16 c) { return c < 0 || c >= COLS || at[r][c] == 'm' || at[r][c] == 'n' ? ' ' : (char)ch[r][c]; }

// the page numbers the page points to: three digits that end a line or a column, or follow dot leaders or ">"
// (not prices, times or "500 Euro" in a sentence). Row 0 is the station's header.
static void findJumps(void) {
  UInt16 r, i, n;
  Int16 c;
  njump = 0;
  if (!have) return;
  for (r = 1; r < ROWS; r++) for (c = 0; c + 2 < COLS; c++) {
    char a = cell(r, c - 1), z = cell(r, c + 3);
    Boolean ends, led;
    if (!digit(r, c) || !digit(r, c + 1) || !digit(r, c + 2) || digit(r, c - 1) || digit(r, c + 3)) continue;
    ends = z == ' ' && cell(r, c + 4) == ' ';
    led = (a == ' ' && cell(r, c - 2) == '>') || a == '>' || (cell(r, c - 2) == '.' && (a == '.' || a == ' '));
    if (!ends && !led) continue;
    if (a == ':' || a == ',') continue;
    n = (ch[r][c] - '0') * 100 + (ch[r][c + 1] - '0') * 10 + (ch[r][c + 2] - '0');
    if (n <= 100 || n > 899 || n == pageNo || n == prevPage || n == nextPage) continue;   // those have buttons already
    for (i = 0; i < njump && jump[i] != n; i++) ;
    if (i == njump && njump < NJUMP) { jump[njump] = n; StrPrintF(jumpName[njump++], "%u", n); }
  }
}

// ------------------------------------------------------------------ drawing
static UInt8 plain(UInt8 c) {   // Windows-1252 punctuation the font does not have
  if (c < 128) return c;
  if (c >= 160) return c;
  if (c == 145 || c == 146 || c == 130) return '\'';
  if (c == 147 || c == 148 || c == 132) return '"';
  if (c == 150 || c == 151) return '-';
  if (c == 133) return '.';
  if (c == 128) return 'E';
  if (c == 149) return '*';
  return ' ';
}

static void drawCell(UInt16 r, UInt16 c) {
  Coord x = gx + c * cw, y = gy + r * rh;
  Boolean dark = at[r][c] == 'i' || at[r][c] == 'n';
  UInt16 i, j;
  if (dark) kFill(x, y, cw, rh, true);
  if (at[r][c] == 'm' || at[r][c] == 'n') {   // a block graphic: two by three, the edges shared with the neighbours
    UInt8 m = (ch[r][c] - '0') & 63;
    for (i = 0; i < 6; i++) if (m & (1 << i)) {
      Coord x0 = x + (cw * (i % 2)) / 2, x1 = x + (cw * (i % 2 + 1)) / 2, y0 = y + (rh * (i / 2)) / 3, y1 = y + (rh * (i / 2 + 1)) / 3;
      kFill(x0, y0, x1 - x0, y1 - y0, !dark);
    }
    return;
  }
  {
    UInt8 g = plain(ch[r][c]);
    Coord gh;
    const UInt8 *col;
    if (g <= 32) return;
    gh = rh - rh / 6;   // air between the rows (block graphics fill the whole cell)
    y += (rh - gh) / 2;
    col = font_8_8 + (g - 32) * 8;
    for (i = 0; i < 8; i++) {   // upright runs of each of the glyph's columns
      Coord x0 = x + (cw * i) / 8, x1 = x + (cw * (i + 1)) / 8;
      for (j = 0; j < 8; ) {
        UInt16 k = j;
        if (!(col[i] & (1 << j))) { j++; continue; }
        while (k < 8 && (col[i] & (1 << k))) k++;
        kFill(x0, y + (gh * j) / 8, x1 - x0, (gh * k) / 8 - (gh * j) / 8, !dark);
        j = k;
      }
    }
  }
}

static Boolean leftHanded(void) {
  FileRef f;
  if (VFSFileOpen(vol, "/PALM/lefthand", vfsModeRead, &f) != errNone) return false;
  VFSFileClose(f);
  return true;
}

static void drawUpright(void);
static void drawLying(void);

static void draw(void) {
  KButton *b;
  UInt16 i;
  char head[64];
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  if (picking) {
    kTitle("Videotext", "Station");
    for (i = 0; i < NLAND; i++) {   // countries, in two rows
      UInt16 per = (NLAND + 1) / 2;
      b = kAdd(B_LAND + i, landName[i], 4 + (i % per) * ((W - 6) / per), KTITLE + 6 + (i / per) * 36, (W - 6) / per - 3, 32);
      b->on = i == filter;
      kDrawButton(b, boldFont);
    }
    {
      UInt16 n = 0, cols = W > 2 * H ? 7 : W > H + H / 2 ? 5 : 4, step = H >= 380 ? 44 : 38;
      for (i = 0; i < NST; i++) {
        if (filter && land[i] != filter) continue;
        b = kAdd(B_PICK + i, stName[i], 10 + (n % cols) * ((W - 14) / cols), KTITLE + 84 + (n / cols) * step, (W - 14) / cols - 6, step - 6);
        b->on = i == station;
        kDrawButton(b, boldFont);
        n++;
      }
    }
    if (H >= 440) {   // room below seven rows of stations
      kText("WDR NDR SWR SR: a few hours old.", 14, H - 46, stdFont, false);
      kText("BBC ABC RNZ Japan: from news feeds.", 14, H - 24, stdFont, false);
    }
    return;
  }
  if (typed[0]) StrPrintF(head, "P%s_", typed);
  else if (pageNo < 100 && have) StrPrintF(head, "%s %s", stName[station], pageNo ? "sources" : "contents");
  else if (nextSub || sub > 1) StrPrintF(head, "P%u.%u  %s", pageNo, sub, station && stamp[0] != '-' ? stamp : "");
  else StrPrintF(head, "P%u  %s", pageNo, station && stamp[0] != '-' ? stamp : "");
  kTitle("Videotext", note[0] ? note : head);
  cw = W / COLS;
  findJumps();
  if (W > H + H / 4) drawLying();   // lying down, not just a short upright screen
  else drawUpright();
}

static void grid(void) {
  UInt16 r, c;
  if (have) for (r = 0; r < ROWS; r++) for (c = 0; c < COLS; c++) drawCell(r, c);
  else if (!waiting) kText("No page yet. Tap 100.", gx + 10, gy + 14, boldFont, false);
}

static void button(UInt16 id, const char *label, Coord x, Coord y, Coord w, Coord h, Boolean off) {
  KButton *b = kAdd(id, label, x, y, w, h);
  b->off = off;
  kDrawButton(b, boldFont);
}

static void drawUpright(void) {
  UInt16 i, lines = njump ? (njump > 6 && H >= 440 ? 2 : 1) : 0;   // rows of jump marks above the buttons
  Coord x0 = leftHanded() ? 6 : W - 190;   // the page buttons in the corner of your hand (PALM/lefthand: System > Dock)
  if (lines && njump > lines * 6) njump = lines * 6;
  if (lines && (H - KTITLE - 6 - 44 - lines * 40) / ROWS < 8) lines = njump = 0;   // too short (keyboard open): the page first
  cw = W / COLS;
  rh = (H - KTITLE - 6 - 44 - lines * 40) / ROWS;
  if (rh > cw * 3 / 2) rh = cw * 3 / 2;
  gx = (W - cw * COLS) / 2;
  gy = KTITLE + 6;
  grid();
  for (i = 0; i < njump; i++) button(B_JUMP + i, jumpName[i], 6 + (i % 6) * ((W - 8) / 6), H - 38 - (lines - i / 6) * 40, (W - 8) / 6 - 4, 34, false);
  button(B_STATION, stName[station], leftHanded() ? W - 126 : 6, H - 38, 120, 34, false);
  button(B_PREV, "<", x0, H - 38, 56, 34, !prevPage);
  button(B_HOME, "100", x0 + 62, H - 38, 60, 34, false);
  button(B_NEXT, ">", x0 + 128, H - 38, 56, 34, !nextPage && !nextSub);
}

#define SIDE 128
static void drawLying(void) {
  Boolean left = leftHanded();
  Coord x = left ? 4 : W - SIDE + 4, w = SIDE - 8, y = KTITLE + 6, bottom = H - 4;
  UInt16 i, rows;
  cw = (W - SIDE) / COLS;
  rh = (H - KTITLE - 8) / ROWS;
  if (rh > cw * 3 / 2) rh = cw * 3 / 2;
  gx = (left ? SIDE : 0) + (W - SIDE - cw * COLS) / 2;
  gy = y;
  grid();
  button(B_STATION, stName[station], x, y, w, 30, false);
  button(B_HOME, "100", x, bottom - 64, w, 30, false);
  button(B_PREV, "<", x, bottom - 30, w / 2 - 2, 30, !prevPage);
  button(B_NEXT, ">", x + w / 2 + 2, bottom - 30, w / 2 - 2, 30, !nextPage && !nextSub);
  rows = bottom - 68 - (y + 36) > 0 ? (bottom - 68 - (y + 36)) / 34 : 0;
  if (njump > rows * 2) njump = rows * 2;
  for (i = 0; i < njump; i++) button(B_JUMP + i, jumpName[i], x + (i % 2) * (w / 2 + 1), y + 36 + (i / 2) * 34, w / 2 - 2, 30, false);
}

// ------------------------------------------------------------------ input
static void next(void) { if (nextSub) request(station, pageNo, nextSub); else if (nextPage) request(station, nextPage, 1); }
static void prev(void) { if (prevPage) request(station, prevPage, 1); }

// the three digits under the pen (or right beside it) are a page number
static UInt16 pageAt(Coord x, Coord y) {
  Int16 c, r, s, e, d;
  if (!have || cw <= 0 || rh <= 0 || y < gy || x < gx) return 0;
  r = (y - gy) / rh; c = (x - gx) / cw;
  if (r >= ROWS || c >= COLS) return 0;
  for (d = 0; d <= 2; d++) {
    Int16 t = digit(r, c - d) ? c - d : digit(r, c + d) ? c + d : -1;
    if (t < 0) continue;
    for (s = t; digit(r, s - 1); s--) ;
    for (e = t; digit(r, e + 1); e++) ;
    if (e - s == 2) {
      UInt16 n = (ch[r][s] - '0') * 100 + (ch[r][s + 1] - '0') * 10 + (ch[r][e] - '0');
      if (n >= 100 && n <= 899) return n;
    }
  }
  return 0;
}

static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  UInt16 n;
  if (!b) {
    if (!picking && (n = pageAt(x, y)) != 0) request(station, n, 1);
    else return;
  } else if (b->id >= B_LAND) filter = b->id - B_LAND;
  else if (b->id >= B_JUMP) request(station, jump[b->id - B_JUMP], 1);
  else if (b->id >= B_PICK) request(b->id - B_PICK, 100, 1);
  else if (b->id == B_STATION) picking = true;
  else if (b->id == B_PREV) prev();
  else if (b->id == B_NEXT) next();
  else if (b->id == B_HOME) request(station, 100, 1);
  draw();
}

static void key(UInt16 c) {
  UInt16 n = StrLen(typed);
  if (c == vchrPageDown) next();
  else if (c == vchrPageUp) prev();
  else if (c >= '0' && c <= '9') {
    typed[n] = c; typed[n + 1] = 0;
    if (n == 2) {
      UInt16 p = StrAToI(typed);
      if (p >= 100 && p <= 899) request(station, p, 1);
      typed[0] = 0;
    }
  } else if (c == chrBackspace && n) typed[n - 1] = 0;
  else return;
  draw();
}

static void app(void) {
  EventType e;
  Err err;
  draw();
  for (;;) {
    kGetEvent(&e, waiting ? SysTicksPerSecond() / 2 : evtWaitForever);
    if (e.eType == appStopEvent) break;
    if (e.eType == nilEvent) { if (poll()) draw(); continue; }
    if (e.eType == keyDownEvent && e.data.keyDown.chr == vchrLaunch) { SysHandleEvent(&e); continue; }
    if (SysHandleEvent(&e)) continue;
    if (MenuHandleEvent(NULL, &e, &err)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) { kAlert(AboutAlert); draw(); }
      else if (e.data.menu.itemID == refreshCmd) { request(station, pageNo, sub); draw(); }
      else if (e.data.menu.itemID == contentsCmd) { request(station, 0, 1); draw(); }
      else if (e.data.menu.itemID == sourcesCmd) { request(station, 1, 1); draw(); }
      continue;
    }
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (e.eType == keyDownEvent) { key(e.data.keyDown.chr); continue; }
    if (e.eType == winDisplayChangedEvent) { draw(); continue; }
    FrmDispatchEvent(&e);
  }
}

static Boolean handler(EventType *e) {
  if (e->eType == frmOpenEvent || e->eType == frmUpdateEvent) return true;
  return false;
}

UInt32 PilotMain(UInt16 cmd, void *cmdPBP, UInt16 launchFlags) {
  UInt16 v[2], size = sizeof(v);
  UInt32 it = vfsIteratorStart;
  FormType *frm;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  if (PrefGetAppPreferences(CREATOR, 0, v, &size, true) != noPreferenceFound && v[0] < NST && v[1] >= 100 && v[1] <= 899) { station = v[0]; pageNo = v[1]; }
  frm = FrmInitForm(MainForm);
  FrmSetActiveForm(frm);
  FrmSetEventHandler(frm, handler);
  FrmDrawForm(frm);
  FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
  PINSetInputAreaState(pinInputAreaClosed);   // the whole screen for the page; the dock opens the keyboard
  seq = TimGetSeconds() % 100000;
  load();                              // the last page at once
  request(station, pageNo, 1);         // and a fresh one
  if (!have) StrCopy(note, "Loading \x85");
  app();
  FrmEraseForm(frm);
  FrmDeleteForm(frm);
  return 0;
}
