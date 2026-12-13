// Travel: a country on one page, offline (kindle-palmos). Tap the name at the top right for another one.
// "Yours" are three lines you type, kept per country in PALM/Travel/<name>; the last country in PALM/Travel/country.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#include "countries.h"

#define NNOTE 3
#define VMAX 82
static const char *noteName[NNOTE] = { "Embassy", "Where you sleep", "Note" };
static char note[NNOTE][VMAX];
static UInt16 cur;
static Boolean picking;

enum { B_PICK = 1, B_PREV, B_NEXT, B_ABOUT, B_GUIDE, B_NOTE = 10, B_COUNTRY = 100 };

static UInt32 readFile(const char *path, char *buf, UInt32 max) {
  UInt16 v;
  UInt32 it = vfsIteratorStart, got = 0;
  FileRef f;
  buf[0] = 0;
  if (VFSVolumeEnumerate(&v, &it) != errNone || VFSFileOpen(v, path, vfsModeRead, &f) != errNone) return 0;
  VFSFileRead(f, max - 1, buf, &got);
  VFSFileClose(f);
  buf[got] = 0;
  return got;
}

static void loadNotes(void) {
  static char buf[300];
  char path[64], *p = buf, *e;
  UInt16 i;
  StrPrintF(path, "/PALM/Travel/%s", country[cur].name);
  readFile(path, buf, sizeof(buf));
  for (i = 0; i < NNOTE; i++) {
    note[i][0] = 0;
    if (!(e = StrChr(p, '\n'))) continue;
    *e = 0;
    StrNCopy(note[i], p, VMAX - 1); note[i][VMAX - 1] = 0;
    p = e + 1;
  }
}
static void saveNotes(void) {
  static char buf[300];
  char path[64];
  StrPrintF(buf, "%s\n%s\n%s\n", note[0], note[1], note[2]);
  StrPrintF(path, "/PALM/Travel/%s", country[cur].name);
  kWriteFile("/PALM/Travel", path, buf, StrLen(buf));
}
static void choose(UInt16 i) {
  cur = i;
  kWriteFile("/PALM/Travel", "/PALM/Travel/country", country[cur].name, StrLen(country[cur].name));
  loadNotes();
}

// the Wiki app (Shelf) shows the article or the travel guide: it is told what in PALM/Wiki/open
static void readMore(const char *site) {
  char s[80];
  UInt16 card;
  LocalID id;
  DmSearchStateType st;
  if (DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, 'Kwik', true, &card, &id) != errNone) {
    FrmCustomAlert(NoWikiAlert, "", "", "");
    return;
  }
  StrPrintF(s, "%s\t%s\n", site, country[cur].name);
  kWriteFile("/PALM/Wiki", "/PALM/Wiki/open", s, StrLen(s));
  SysUIAppSwitch(card, id, sysAppLaunchCmdNormalLaunch, NULL);
}

static Coord rule(Coord y) { Coord x; for (x = 8; x < W - 8; x += 4) WinDrawPixel(x, y); return y; }
static void right(const char *s, Coord y, FontID f) { kText(s, W - 12 - kTextW(s, f), y, f, false); }
static Coord fact(const char *l, const char *v, Coord y) {
  kText(l, 12, y + 3, boldFont, false);
  right(v, y + 3, stdFont);
  rule(y + 23);
  return y + 24;
}
static Coord section(const char *s, Coord y) { kText(s, 12, y + 4, boldFont, false); return y + 22; }

static void drawPicker(void) {
  UInt16 i, per = (NCOUNTRY + 1) / 2;
  Coord h = (H - KTITLE - 4) / per;
  kTitle("Travel", "where to?");
  for (i = 0; i < NCOUNTRY; i++) {
    Coord x = i < per ? 0 : W / 2, y = KTITLE + 2 + (i % per) * h;
    if (i == cur) kFill(x + 4, y, W / 2 - 8, h, true);
    kText(country[i].name, x + 12, y + (h - 16) / 2, stdFont, i == cur);
    kAdd(B_COUNTRY + i, "", x, y, W / 2, h);
  }
}

static void draw(void) {
  const Country *c;
  Coord y, x, bw;
  UInt16 i;
  char s[64];
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  if (picking) { drawPicker(); return; }
  c = &country[cur];
  StrPrintF(s, "%s  >", c->name);
  kTitle("Travel", s);
  kAdd(B_PICK, "", W / 2 - 20, 0, W / 2 + 20, KTITLE);
  y = KTITLE + 4;
  // the number to call, first and big
  kFill(8, y, W - 16, 40, true);
  kText("Emergency", 16, y + 12, boldFont, true);
  { FontID f = kTextW(c->sos, largeBoldFont) < W - 130 ? largeBoldFont : stdFont;
    kText(c->sos, W - 16 - kTextW(c->sos, f), y + (f == largeBoldFont ? 9 : 13), f, true); }
  y += 46;
  bw = (W - 16 - 12) / 3;
  for (i = 0; i < 3; i++) {
    const char *l = i == 0 ? "Plug" : i == 1 ? "Volt" : "Money", *v = i == 0 ? c->plug : i == 1 ? c->volt : c->cur;
    x = 8 + i * (bw + 6);
    kFrame(x, y, bw, 60, 2);
    kText(l, x + 8, y + 2, stdFont, false);
    kText(v, x + 8, y + 22, kTextW(v, largeBoldFont) <= bw - 14 ? largeBoldFont : boldFont, false);
  }
  y += 66;
  StrPrintF(s, "%s  \xB7  %s", c->drive == 'L' ? "on the left" : "on the right", c->dial);
  y = fact("Driving, dialling", s, y);
  if (c->lang >= 0) {
    y = section("SAY IT", y);
    for (i = 0; i < NPHRASE && y < H - 62 - (NNOTE * 24 + 22); i++) {
      kText(phrase[c->lang][i][0], 12, y + 1, boldFont, false);
      right(phrase[c->lang][i][1], y + 1, stdFont);
      rule(y + 21);
      y += 22;
    }
  }
  y = section("YOURS  (tap to type)", y);
  for (i = 0; i < NNOTE; i++) {
    FontID old;
    kText(noteName[i], 12, y + 3, boldFont, false);
    old = FntSetFont(stdFont);
    if (note[i][0]) WinDrawTruncChars(note[i], StrLen(note[i]), 192, y + 3, W - 200);
    else WinDrawChars("-", 1, 192, y + 3);
    FntSetFont(old);
    kAdd(B_NOTE + i, "", 0, y, W, 24);
    rule(y + 23);
    y += 24;
  }
  kDrawButton(kAdd(B_ABOUT, "Read more", 8, H - 38, 120, 32), boldFont);
  kDrawButton(kAdd(B_GUIDE, "Travel guide", W - 148, H - 38, 140, 32), boldFont);
}

static void edit(UInt16 i) {
  FormType *frm, *old = FrmGetActiveForm();
  FieldType *fld;
  MemHandle h;
  UInt16 button, prev = WinSetCoordinateSystem(kCoordinatesStandard);
  frm = FrmInitForm(TextForm);
  FrmSetActiveForm(frm);
  FrmCopyLabel(frm, TextLabel, noteName[i]);
  fld = (FieldType *)FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, TextField));
  h = MemHandleNew(VMAX);
  StrCopy((char *)MemHandleLock(h), note[i]);
  MemHandleUnlock(h);
  FldSetTextHandle(fld, h);
  FrmSetFocus(frm, FrmGetObjectIndex(frm, TextField));
  button = FrmDoDialog(frm);
  if (button == TextOK) {
    const char *s = FldGetTextPtr(fld);
    UInt16 n = 0;
    for (; s && *s && n < VMAX - 1; s++) note[i][n++] = *s == '\n' ? ' ' : *s;
    note[i][n] = 0;
    saveNotes();
  }
  FrmDeleteForm(frm);
  FrmSetActiveForm(old);
  WinSetCoordinateSystem(prev);
  draw();
}

static Boolean handler(EventType *e) {
  switch (e->eType) {
    case frmOpenEvent: FrmDrawForm(FrmGetActiveForm()); draw(); return true;
    case frmUpdateEvent: case winDisplayChangedEvent: draw(); return true;
    case penDownEvent: {
      KButton *b = kHit(e->screenX, e->screenY);
      if (!b) return false;
      if (b->id == B_PICK) picking = true;
      else if (b->id == B_ABOUT) { readMore("wikipedia"); return true; }
      else if (b->id == B_GUIDE) { readMore("wikivoyage"); return true; }
      else if (b->id >= B_COUNTRY) { choose(b->id - B_COUNTRY); picking = false; }
      else { edit(b->id - B_NOTE); return true; }
      draw();
      return true;
    }
    default: return false;
  }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 err, i;
  char name[40];
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  readFile("/PALM/Travel/country", name, sizeof(name));
  picking = true;                       // the first time: choose one
  for (i = 0; i < NCOUNTRY; i++) if (!StrCompare(name, country[i].name)) { cur = i; picking = false; }
  loadNotes();
  FrmGotoForm(MainForm);
  do {
    kGetEvent(&e, evtWaitForever);
    if (kMenuOpen()) { if (SysHandleEvent(&e) || kMenu(&e)) continue; }
    else {
      if (SysHandleEvent(&e)) continue;
      if (e.eType == menuEvent) { if (e.data.menu.itemID == aboutCmd) { kAlert(AboutAlert); draw(); } continue; }
      if (MenuHandleEvent(NULL, &e, &err)) continue;
    }
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetActiveForm(frm);
      FrmSetEventHandler(frm, handler);
      continue;
    }
    FrmDispatchEvent(&e);
  } while (e.eType != appStopEvent);
  FrmCloseAllForms();
  return 0;
}
