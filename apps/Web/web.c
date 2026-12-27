// Web: a small browser for reading. Type an address or words to search, and the page comes as its article: headings,
// text, lists, quotes and links, black on white, turned page by page. No JavaScript, pictures or cookies. The helper
// web.sh fetches and cuts down the page (PALM/Web/page); apps/khtml.h draws it. Kept pages are in PALM/Web/bookmarks.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#define KH_MAXURL 600     // web pages have many links
#define KH_URLBUF 40000
#include "../khtml.h"

#define BASE "/PALM/Web"
#define URLMAX 600
#define PAGEMAX 64000
#define HPAGES 200
#define BACKS 16

enum { B_ADDR = 1, B_BACK, B_START, B_KEEP, B_PREV, B_NEXT };

static UInt16 vol = 0xffff;
static KHtml *kd;
static UInt16 hstart[HPAGES + 1], hpages, hpage;
static Coord laidW, laidH;
static char url[URLMAX], want[URLMAX], field[200], note[64];
static char backs[BACKS][URLMAX];
static UInt16 nbacks;
static Boolean editing, waiting, keyboardOpened, goingBack;
static UInt32 seq, askedAt;
static char linkTitle[100];

static char *readAll(const char *path, UInt32 max) {
  FileRef f;
  UInt32 size = 0, got = 0;
  char *p;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if (size > max) size = max;
  if ((p = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, p, &got); p[got] = 0; }
  VFSFileClose(f);
  return p;
}

// ------------------------------------------------------------------ the page
static Coord textTop(void) { return KTITLE + 42; }

static void layout(void) {
  UInt16 at = 0, k;
  Coord h = H - 46 - textTop();
  hpages = 0;
  if (!kd) return;
  khtmlLayout(kd, W - 20, stdFont);
  while (at < kd->nl && hpages < HPAGES) {
    hstart[hpages++] = at;
    k = khtmlFit(kd, at, h);
    at += k ? k : 1;
  }
  hstart[hpages] = at;
  if (!hpages) { hstart[0] = hstart[1] = 0; hpages = 1; }
  if (hpage >= hpages) hpage = hpages - 1;
  laidW = W; laidH = H;
}

static void show(const char *html) {
  if (kd) { khtmlFree(kd); kd = NULL; }
  hpage = 0;
  kd = khtmlNew(html, StrLen(html), false);
  layout();
}

// the start page: what you kept, and a few places to begin
static void startPage(void) {
  static const char *defaults =
    "<h3>Places to begin</h3><ul><li><a href=\"https://en.wikipedia.org/wiki/Main_Page\">Wikipedia</a></li>"
    "<li><a href=\"https://de.wikipedia.org/wiki/Wikipedia:Hauptseite\">Wikipedia, deutsch</a></li>"
    "<li><a href=\"https://news.ycombinator.com/\">Hacker News</a></li>"
    "<li><a href=\"https://lite.cnn.com/\">CNN lite</a></li>"
    "<li><a href=\"https://text.npr.org/\">NPR text</a></li></ul>"
    "<p>Tap the line above and type an address, or words to search (DuckDuckGo).</p>";
  char *kept = readAll(BASE "/bookmarks", 8000), *out = MemPtrNew(24000), *p;
  if (!out) { if (kept) MemPtrFree(kept); return; }
  out[0] = 0;
  if (kept && kept[0]) {
    StrCopy(out, "<h3>Kept</h3><ul>");
    for (p = kept; *p && StrLen(out) < 18000; ) {
      char *nl = StrChr(p, '\n'), *tab;
      if (nl) *nl = 0;
      tab = StrChr(p, '\t');
      if (tab) {
        *tab = 0;
        if (StrLen(p) < URLMAX && !StrChr(p, '"')) {
          StrCat(out, "<li><a href=\""); StrCat(out, p); StrCat(out, "\">");
          StrNCat(out, tab[1] ? tab + 1 : p, StrLen(out) + 90);
          StrCat(out, "</a></li>");
        }
      }
      if (!nl) break;
      p = nl + 1;
    }
    StrCat(out, "</ul>");
  }
  StrCat(out, defaults);
  if (kept) MemPtrFree(kept);
  url[0] = 0; linkTitle[0] = 0;
  show(out);
  MemPtrFree(out);
}

// PALM/Web/page: the title, the address, the article
static void load(void) {
  char *d = readAll(BASE "/page", PAGEMAX), *a, *b;
  if (!d) return;
  a = StrChr(d, '\n');
  b = a ? StrChr(a + 1, '\n') : NULL;
  if (b) {
    *a = 0; *b = 0;
    StrNCopy(linkTitle, d, sizeof(linkTitle) - 1); linkTitle[sizeof(linkTitle) - 1] = 0;
    StrNCopy(url, a + 1, URLMAX - 1); url[URLMAX - 1] = 0;
    show(b + 1);
  }
  MemPtrFree(d);
}

static void closeKeyboard(void) {
  if (keyboardOpened) { PINSetInputAreaState(pinInputAreaClosed); keyboardOpened = false; }
}

static void go(const char *to, Boolean back) {
  char *line = MemPtrNew(URLMAX + 16);
  UInt16 i;
  if (!line || !to[0]) { if (line) MemPtrFree(line); return; }
  StrNCopy(want, to, URLMAX - 1); want[URLMAX - 1] = 0;
  for (i = 0; want[i]; i++) if (want[i] == '\t' || want[i] == '\n' || want[i] == '\r') want[i] = ' ';
  seq = (seq + 1) % 100000;
  StrPrintF(line, "%lu\t", seq);
  StrCat(line, want); StrCat(line, "\n");
  kWriteFile(BASE, BASE "/request", line, StrLen(line));
  MemPtrFree(line);
  editing = false; closeKeyboard();
  waiting = true; goingBack = back; askedAt = TimGetSeconds();
  StrCopy(note, "Loading \x85");
}

static void remember(void) {   // the page being left, for Back
  if (nbacks == BACKS) { MemMove(backs[0], backs[1], (BACKS - 1) * URLMAX); nbacks--; }
  StrCopy(backs[nbacks++], url);   // "" is the start page
}

static char leaving[URLMAX];

static Boolean poll(void) {
  char *s, *p, *nl;
  UInt32 n = 0;
  Boolean changed = false;
  if (!waiting) return false;
  if ((s = readAll(BASE "/status", 200)) != NULL) {
    if ((nl = StrChr(s, '\n')) != NULL) *nl = 0;
    p = StrChr(s, ' ');
    if (p) {
      for (p++; *p >= '0' && *p <= '9'; p++) n = n * 10 + (*p - '0');
      if (n == seq) {
        if (!StrNCompare(s, "ok ", 3)) {
          waiting = false; note[0] = 0; changed = true;
          if (!goingBack) { StrCopy(url, leaving); remember(); }
          load();
        } else if (!StrNCompare(s, "error ", 6)) {
          waiting = false; changed = true;
          if (*p == ':') p++;
          while (*p == ' ') p++;
          StrNCopy(note, p, sizeof(note) - 1); note[sizeof(note) - 1] = 0;
        }
      }
    }
    MemPtrFree(s);
  }
  if (waiting && TimGetSeconds() - askedAt > 75) { waiting = false; StrCopy(note, "No answer. System > About > Reboot OS."); changed = true; }
  return changed;
}

static void follow(const char *to) { StrCopy(leaving, url); go(to, false); }

static void back(void) {
  if (!nbacks) return;
  nbacks--;
  if (backs[nbacks][0]) go(backs[nbacks], true);
  else { waiting = false; note[0] = 0; startPage(); }
}

static void keep(void) {
  char *old, *out, *p;
  UInt32 n;
  if (!url[0]) return;
  old = readAll(BASE "/bookmarks", 8000);
  if (old && (p = StrStr(old, url)) != NULL && p[StrLen(url)] == '\t') { StrCopy(note, "Already kept."); MemPtrFree(old); return; }
  out = MemPtrNew(8000 + URLMAX + 128);
  if (out) {
    StrPrintF(out, "%s\t%s\n", url, linkTitle);   // the newest first
    n = StrLen(out);
    if (old && n + StrLen(old) < 8000) StrCat(out, old);
    kWriteFile(BASE, BASE "/bookmarks", out, StrLen(out));
    MemPtrFree(out);
    StrCopy(note, "Kept: it is on the start page.");
  }
  if (old) MemPtrFree(old);
}

// ------------------------------------------------------------------ drawing
static Boolean leftHanded(void) {
  FileRef f;
  if (VFSFileOpen(vol, "/PALM/lefthand", vfsModeRead, &f) != errNone) return false;
  VFSFileClose(f);
  return true;
}

static void draw(void) {
  KButton *b;
  char t[24];
  const char *addr = editing ? field : url[0] ? url : "Address or search";
  Coord x0, y = KTITLE + 4;
  kScreen();
  if (kd && (W != laidW || H != laidH)) layout();
  kFill(0, 0, W, H, false);
  kClear();
  StrPrintF(t, "%u/%u", hpage + 1, hpages);
  kTitle("Web", note[0] ? note : t);
  b = kAdd(B_ADDR, "", 6, y, W - 12, 32);
  kFrame(6, y, W - 12, 32, editing ? 3 : 1);
  FntSetFont(editing ? boldFont : stdFont);
  if (editing) {   // the end of what you type stays in sight
    const char *s = field;
    while (*s && FntCharsWidth(s, StrLen(s)) > W - 44) s++;
    WinDrawChars(s, StrLen(s), 14, y + 5);
    kFill(14 + FntCharsWidth(s, StrLen(s)) + 2, y + 7, 3, 18, true);
  } else WinDrawTruncChars(addr, StrLen(addr), 14, y + 5, W - 28);
  FntSetFont(stdFont);
  if (kd) khtmlDraw(kd, hstart[hpage], hstart[hpage + 1] - hstart[hpage], 10, textTop());
  x0 = leftHanded() ? 6 : W - 122;
  b = kAdd(B_PREV, "<", x0, H - 40, 54, 34); b->off = hpage == 0; kDrawButton(b, boldFont);
  b = kAdd(B_NEXT, ">", x0 + 62, H - 40, 54, 34); b->off = hpage + 1 >= hpages; kDrawButton(b, boldFont);
  x0 = leftHanded() ? W - 250 : 6;
  b = kAdd(B_BACK, "Back", x0, H - 40, 76, 34); b->off = !nbacks; kDrawButton(b, boldFont);
  b = kAdd(B_START, "Start", x0 + 82, H - 40, 76, 34); kDrawButton(b, boldFont);
  b = kAdd(B_KEEP, "Keep", x0 + 164, H - 40, 76, 34); b->off = !url[0]; kDrawButton(b, boldFont);
}

// ------------------------------------------------------------------ input
static void turn(Int16 d) {
  if (d > 0 && hpage + 1 < hpages) hpage++;
  else if (d < 0 && hpage) hpage--;
}

static void edit(void) {
  if (editing) return;
  editing = true; field[0] = 0; note[0] = 0;
  if (PINGetInputAreaState() == pinInputAreaClosed) { PINSetInputAreaState(pinInputAreaOpen); keyboardOpened = true; }
}

static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  if (b) {
    switch (b->id) {
      case B_ADDR: edit(); break;
      case B_BACK: editing = false; closeKeyboard(); back(); break;
      case B_START: editing = false; closeKeyboard(); if (url[0]) { remember(); } waiting = false; note[0] = 0; startPage(); break;
      case B_KEEP: keep(); break;
      case B_PREV: turn(-1); break;
      case B_NEXT: turn(1); break;
    }
  } else if (editing) { editing = false; closeKeyboard(); }
  else {
    const char *u = kd ? khtmlLinkAt(kd, x, y) : NULL;
    if (u && !StrNCaselessCompare(u, "http", 4)) follow(u);
    else if (y > textTop()) turn(x > W / 2 ? 1 : -1);   // a tap on the right or left half turns the page
    else return;
  }
  draw();
}

static void key(UInt16 c) {
  UInt16 n = StrLen(field);
  if (c == vchrPageDown) turn(1);
  else if (c == vchrPageUp) turn(-1);
  else if (c == chrLineFeed || c == chrCarriageReturn) { if (!editing || !field[0]) return; follow(field); }
  else if (c == chrBackspace) { if (!editing) back(); else if (n) field[n - 1] = 0; }
  else if (c == chrEscape && editing) { editing = false; closeKeyboard(); }
  else if (c >= 32 && c < 256) {
    if (!editing) edit();
    n = StrLen(field);
    if (n < sizeof(field) - 1) { field[n] = c; field[n + 1] = 0; }
  } else return;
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
      else if (e.data.menu.itemID == refreshCmd && url[0]) { StrCopy(leaving, url); go(url, true); draw(); }
      continue;
    }
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (e.eType == keyDownEvent && !(e.data.keyDown.modifiers & commandKeyMask)) { key(e.data.keyDown.chr); continue; }
    if (e.eType == winDisplayChangedEvent) { draw(); continue; }
    FrmDispatchEvent(&e);
  }
}

static Boolean handler(EventType *e) {
  if (e->eType == frmOpenEvent || e->eType == frmUpdateEvent) return true;
  return false;
}

UInt32 PilotMain(UInt16 cmd, void *cmdPBP, UInt16 launchFlags) {
  UInt32 it = vfsIteratorStart;
  FormType *frm;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  frm = FrmInitForm(MainForm);
  FrmSetActiveForm(frm);
  FrmSetEventHandler(frm, handler);
  FrmDrawForm(frm);
  seq = TimGetSeconds() % 100000;
  kScreen();
  startPage();
  app();
  closeKeyboard();
  if (kd) khtmlFree(kd);
  FrmEraseForm(frm);
  FrmDeleteForm(frm);
  return 0;
}
