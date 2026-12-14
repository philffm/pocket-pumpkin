// Travel: a country on one page, offline (kindle-palmos). Tap the name at the top right for another one.
// "Yours" are three lines you type, kept per country in PALM/Travel/<name>; the last country in PALM/Travel/country.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#include "countries.h"
#include "zh.h"

#define NNOTE 3
#define VMAX 82
static const char *noteName[NNOTE] = { "Embassy", "Where you sleep", "Note" };
static char note[NNOTE][VMAX];
static UInt16 cur;
static Boolean picking;
static UInt8 china;     // 0 the country page, 1 the phrases, 2 one phrase full screen, 3 good to know
static UInt16 shown;    // which phrase

enum { B_PICK = 1, B_PREV, B_NEXT, B_ABOUT, B_GUIDE, B_PHRASES, B_KNOW, B_DONE, B_NOTE = 10, B_PHRASE = 20, B_COUNTRY = 100 };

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

// ------------------------------------------------------------------ China: phrases to show, and good to know
static void glyph(Int16 g, Coord x0, Coord y0) {
  const unsigned char *d = zhGlyph + (UInt32)g * (ZH_SIZE * ZH_SIZE / 8);
  Int16 x, y, from;
  for (y = 0; y < ZH_SIZE; y++) {
    for (x = 0, from = -1; x <= ZH_SIZE; x++) {
      Boolean on = x < ZH_SIZE && (d[(y * ZH_SIZE + x) >> 3] & (0x80 >> ((y * ZH_SIZE + x) & 7)));
      if (on && from < 0) from = x;
      if (!on && from >= 0) { kFill(x0 + from, y0 + y, x - from, 1, true); from = -1; }
    }
  }
}
static void done(void) { kDrawButton(kAdd(B_DONE, "Done", 8, H - 38, 90, 32), boldFont); }
static void drawPhrases(void) {
  UInt16 i;
  Coord y = KTITLE + 2;
  kTitle("China", "tap to show");
  for (i = 0; i < ZH_N; i++) {
    kText(zhEnglish[i], 12, y + 2, boldFont, false);
    kText(zhSay[i], 12, y + 20, stdFont, false);
    rule(y + 40);
    kAdd(B_PHRASE + i, "", 0, y, W, 41);
    y += 41;
  }
  done();
}
static void drawShow(void) {
  const Int8 *t = zhText[shown];
  Int16 i, n = 0, lines = 1, at = 0;
  Coord y;
  for (i = 0; t[i] != -2; i++) if (t[i] == -1) lines++;
  kTitle("China", NULL);
  y = KTITLE + 40 + (2 - lines) * ZH_SIZE / 2;
  for (i = 0;; i++) {
    if (t[i] >= 0) { n++; continue; }
    { Coord x = (W - n * (ZH_SIZE - 2)) / 2;
      Int16 k;
      for (k = at; k < i; k++, x += ZH_SIZE - 2) glyph(t[k], x, y); }
    if (t[i] == -2) break;
    at = i + 1; n = 0; y += ZH_SIZE + 6;
  }
  y = KTITLE + 40 + 2 * ZH_SIZE + 34;
  kTextC(zhSay[shown], W / 2, y, largeBoldFont);
  kTextC(zhEnglish[shown], W / 2, y + 30, stdFont);
  done();
  kDrawButton(kAdd(B_PREV, "<", W - 116, H - 38, 50, 32), boldFont);
  kDrawButton(kAdd(B_NEXT, ">", W - 58, H - 38, 50, 32), boldFont);
}
static void drawKnow(void) {
  static const char *know[][3] = {
    { "Paying", "Phones pay for almost all: add your card to", "Alipay before you go. Keep some cash." },
    { "Internet", "Google, WhatsApp and Wikipedia are blocked.", "Save the Wiki pages you want beforehand." },
    { "Passport", "Keep it with you: train tickets are tied to it,", "and hotels ask for it." },
    { "Water", "Boil tap water or buy bottled.", "" },
  };
  UInt16 i;
  Coord y = KTITLE + 8;
  kTitle("China", "good to know");
  for (i = 0; i < 4; i++) {
    kText(know[i][0], 12, y, boldFont, false);
    kText(know[i][1], 12, y + 22, stdFont, false);
    kText(know[i][2], 12, y + 40, stdFont, false);
    rule(y + 66);
    y += 76;
  }
  kText("As of December 2026; rules change.", 12, y, stdFont, false);
  done();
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
  if (china == 1) { drawPhrases(); return; }
  if (china == 2) { drawShow(); return; }
  if (china == 3) { drawKnow(); return; }
  c = &country[cur];
  StrPrintF(s, "%s  >", c->name);
  kTitle("Travel", s);
  kAdd(B_PICK, "", W / 2 - 20, 0, W / 2 + 20, KTITLE);
  y = KTITLE + 4;
  // the number to call, first and big
  kFill(8, y, W - 16, 40, true);
  // long numbers need the room: then the label is short
  kText(kTextW(c->sos, stdFont) <= W - 40 - kTextW("Emergency", boldFont) ? "Emergency" : "SOS", 16, y + 12, boldFont, true);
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
  if (!StrCompare(c->name, "China")) {
    y += 8;
    kDrawButton(kAdd(B_PHRASES, "Phrases to show", 8, y, W - 16, 40), boldFont);
    y += 48;
    kDrawButton(kAdd(B_KNOW, "Good to know", 8, y, W - 16, 40), boldFont);
    y += 50;
  } else if (c->lang >= 0) {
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
      else if (b->id == B_PHRASES) china = 1;
      else if (b->id == B_KNOW) china = 3;
      else if (b->id == B_DONE) china = china == 2 ? 1 : 0;
      else if (b->id == B_PREV) shown = (shown + ZH_N - 1) % ZH_N;
      else if (b->id == B_NEXT) shown = (shown + 1) % ZH_N;
      else if (b->id >= B_PHRASE && b->id < B_PHRASE + ZH_N) { shown = b->id - B_PHRASE; china = 2; }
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
