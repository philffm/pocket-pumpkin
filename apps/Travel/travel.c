// Travel: a country on one page, offline (kindle-palmos). Tap the name at the top right for another one.
// "Yours" are three lines you type, kept per country in PALM/Travel/<name>; the last country in PALM/Travel/country.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#include "countries.h"
#include "phrases.h"

#define NNOTE 3
#define VMAX 82
static const char *noteName[NNOTE] = { "Embassy", "Where you sleep", "Note" };
static char note[NNOTE][VMAX];
static UInt16 cur;
static Boolean picking;
static UInt8 sub;       // 0 the country page, 1 the phrases, 2 one phrase full screen, 3 good to know (China)
static UInt16 shown;    // which phrase

enum { B_PICK = 1, B_PREV, B_NEXT, B_ABOUT, B_GUIDE, B_PHRASES, B_KNOW, B_DONE, B_NOTE = 10, B_PHRASE = 20, B_TRIP = 40, B_TFROM, B_TTO, B_TADD, B_TREM, B_TNEW, B_TUP, B_TDOWN, B_TCLR1, B_TCLR2, B_ITEM = 60, B_COUNTRY = 100 };
#define NITEM 14
#define VITEM 36
static UInt16 tripRows = 3;
static Boolean trip, removing;      // the trip page; tapping an item removes it
static char tripCountry[32];
static char item[NITEM][VITEM];
static Boolean packed[NITEM];
static UInt16 nitem, itemTop;
static Int32 fromDay = -1, toDay = -1;   // days since 1904, -1 not set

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

// ------------------------------------------------------------------ phrases to show (phrases.h), and China: good to know
static Int16 pack(void) {   // the phrase pack of this country, -1 none
  Int16 i;
  for (i = 0; i < PHR_PACKS; i++) if (!StrCompare(phrPack[i].country, country[cur].name)) return i;
  return -1;
}
static void picture(const PhrLine *l, Coord y0) {   // one line of a phrase, in the middle
  const unsigned char *d = phrBits + l->at;
  Coord x0 = (W - (Coord)l->w) / 2;
  Int16 x, y, from;
  for (y = 0; y < PHR_ROW; y++, d += l->w / 8) {
    for (x = 0, from = -1; x <= (Int16)l->w; x++) {
      Boolean on = x < (Int16)l->w && (d[x >> 3] & (0x80 >> (x & 7)));
      if (on && from < 0) from = x;
      if (!on && from >= 0) { kFill(x0 + from, y0 + y, x - from, 1, true); from = -1; }
    }
  }
}
static void done(void) { kDrawButton(kAdd(B_DONE, "Done", 8, H - 38, 90, 32), boldFont); }
static void drawPhrases(void) {
  UInt16 i;
  Coord y = KTITLE + 2;
  Int16 k = pack();
  if (k < 0) { sub = 0; return; }
  kTitle(country[cur].name, "tap to show");
  for (i = 0; i < PHR_N; i++) {
    kText(phrEnglish[i], 12, y + 2, boldFont, false);
    kText(phrPack[k].p[i].say, 12, y + 22, stdFont, false);
    rule(y + 43);
    kAdd(B_PHRASE + i, "", 0, y, W, 44);
    y += 44;
  }
  done();
}
static void drawShow(void) {
  Int16 k = pack(), i;
  const Phr *p;
  Coord y;
  if (k < 0) { sub = 0; return; }
  p = &phrPack[k].p[shown];
  kTitle(country[cur].name, NULL);
  y = KTITLE + 16 + (3 - p->lines) * PHR_ROW / 2;
  for (i = 0; i < p->lines; i++, y += PHR_ROW) picture(&phrLine[p->first + i], y);
  y = KTITLE + 16 + 3 * PHR_ROW + 14;
  kTextC(p->say, W / 2, y, largeBoldFont);
  kTextC(phrEnglish[shown], W / 2, y + 30, stdFont);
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


// ------------------------------------------------------------------ the trip: dates, a countdown, a packing list
// PALM/Travel/trip: the country, the first and last day (YYYY-MM-DD), then one line a thing: "x<TAB>text" packed, "-<TAB>text" not
// days are counted by the calendar alone (days from 1970-01-01), not by seconds: no time zone can shift them
static Int32 dayOf(UInt16 y, UInt16 m, UInt16 d) {
  Int32 yy = (Int32)y - (m <= 2), era = yy / 400, yoe = yy - era * 400;
  Int32 doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}
static void dayParts(Int32 day, Int16 *yy, Int16 *mm, Int16 *dd) {
  Int32 z = day + 719468, era = z / 146097, doe = z - era * 146097;
  Int32 yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, y = yoe + era * 400;
  Int32 doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
  Int32 d = doy - (153 * mp + 2) / 5 + 1, m = mp + (mp < 10 ? 3 : -9);
  if (m <= 2) y++;
  *yy = (Int16)y; *mm = (Int16)m; *dd = (Int16)d;
}
static void dayText(Int32 day, char *out) {
  Int16 y, m, d;
  if (day < 0) { StrCopy(out, "-"); return; }
  dayParts(day, &y, &m, &d);
  StrPrintF(out, "%04d-%02d-%02d", y, m, d);
}
static Int32 todayDay(void) {
  DateTimeType t;
  TimSecondsToDateTime(TimGetSeconds(), &t);
  return dayOf(t.year, t.month, t.day);
}
// "2026-12-20" or "20.12.2026" or "20/12/2026": three numbers, the one over 31 is the year
static Boolean parseDay(const char *s, Int32 *out) {
  UInt16 n[3], k = 0;
  while (*s && k < 3) {
    if (*s >= '0' && *s <= '9') {
      UInt16 v = 0;
      while (*s >= '0' && *s <= '9') { if (v < 9999) v = v * 10 + (*s - '0'); s++; }
      n[k++] = v;
    } else s++;
  }
  if (k != 3) return false;
  if (n[0] > 31) { UInt16 y = n[0], m = n[1], d = n[2]; n[0] = d; n[1] = m; n[2] = y; }
  if (n[2] < 100) n[2] += 2000;
  if (n[2] < 1990 || n[2] > 2037 || n[1] < 1 || n[1] > 12 || n[0] < 1 || n[0] > 31) return false;
  *out = dayOf(n[2], n[1], n[0]);
  return true;
}
static void saveTrip(void) {
  static char buf[800];
  char a[16], b[16];
  UInt16 i;
  dayText(fromDay, a); dayText(toDay, b);
  StrPrintF(buf, "%s\n%s\n%s\n", tripCountry, fromDay < 0 ? "" : a, toDay < 0 ? "" : b);
  for (i = 0; i < nitem && StrLen(buf) < sizeof(buf) - VITEM - 4; i++) {
    UInt16 n = StrLen(buf);
    buf[n] = packed[i] ? 'x' : '-'; buf[n + 1] = '\t'; buf[n + 2] = 0;
    StrCat(buf, item[i]); StrCat(buf, "\n");
  }
  kWriteFile("/PALM/Travel", "/PALM/Travel/trip", buf, StrLen(buf));
}
static void newTrip(void) {
  static const char *basic[] = { "Passport or ID", "Phone and charger", "Cards and some cash", "Medication", "Tickets and bookings", "Headphones", "Toiletries", "Clothes for the weather" };
  UInt16 i;
  const Country *c = &country[cur];
  StrNCopy(tripCountry, c->name, sizeof(tripCountry) - 1); tripCountry[sizeof(tripCountry) - 1] = 0;
  fromDay = toDay = -1;
  nitem = 0; itemTop = 0;
  StrPrintF(item[nitem], "Plug adapter (%s)", c->plug);
  item[nitem][VITEM - 1] = 0; packed[nitem++] = false;
  for (i = 0; i < 8; i++) { StrCopy(item[nitem], basic[i]); packed[nitem++] = false; }
  saveTrip();
}
static void loadTrip(void) {
  static char buf[800];
  char *p = buf, *e;
  UInt16 line = 0;
  nitem = 0; itemTop = 0; fromDay = toDay = -1; tripCountry[0] = 0;
  if (!readFile("/PALM/Travel/trip", buf, sizeof(buf))) return;
  while (*p && (e = StrChr(p, '\n'))) {
    *e = 0;
    if (line == 0) { StrNCopy(tripCountry, p, sizeof(tripCountry) - 1); tripCountry[sizeof(tripCountry) - 1] = 0; }
    else if (line == 1) parseDay(p, &fromDay);
    else if (line == 2) parseDay(p, &toDay);
    else if (nitem < NITEM && p[1] == '\t') {
      packed[nitem] = p[0] == 'x';
      StrNCopy(item[nitem], p + 2, VITEM - 1); item[nitem][VITEM - 1] = 0;
      nitem++;
    }
    line++; p = e + 1;
  }
}
static void drawTrip(void) {
  char s[64], a[16];
  Coord y, bw, rowH = 26, bottom = H - 46;
  UInt16 i, rows, packedN = 0;
  Int32 today = todayDay();
  kTitle("Trip", tripCountry);
  y = KTITLE + 6;
  bw = (W - 16 - 8) / 2;
  for (i = 0; i < 2; i++) {
    Int32 d = i ? toDay : fromDay;
    Coord bx = 8 + i * (bw + 8);
    kFrame(bx, y, bw - 34, 46, 2);
    kText(i ? "Back" : "Leave", bx + 8, y + 2, stdFont, false);
    dayText(d, a);
    kText(a, bx + 8, y + 22, boldFont, false);
    kAdd(i ? B_TTO : B_TFROM, "", bx, y, bw - 34, 46);
    kDrawButton(kAdd(i ? B_TCLR2 : B_TCLR1, "x", bx + bw - 30, y, 30, 46), boldFont);
  }
  y += 54;
  if (fromDay < 0) StrCopy(s, "Tap a date to set it");
  else if (today < fromDay) { Int32 n = fromDay - today; if (n == 1) StrCopy(s, "Tomorrow"); else StrPrintF(s, "In %ld days", n); }
  else if (toDay >= 0 && today > toDay) StrCopy(s, "Trip ended");
  else if (toDay >= 0) StrPrintF(s, "Day %ld of %ld", today - fromDay + 1, toDay - fromDay + 1);
  else StrCopy(s, "Today");
  kText(s, 12, y, largeBoldFont, false);
  for (i = 0; i < nitem; i++) if (packed[i]) packedN++;
  rows = (bottom - (y + 32)) / rowH;
  if (rows < 3) rows = 3;
  tripRows = rows;
  if (nitem > rows) {   // more things than rows: ^ v turn the pages of the list
    if (itemTop + rows > nitem) itemTop = nitem - rows;
    kDrawButton(kAdd(B_TUP, "^", W - 100, y - 4, 44, 30), boldFont);
    kDrawButton(kAdd(B_TDOWN, "v", W - 52, y - 4, 44, 30), boldFont);
  } else {
    itemTop = 0;
    StrPrintF(s, "%u of %u packed", packedN, nitem);
    right(s, y + 6, stdFont);
  }
  y += 32;
  rule(y - 4);
  for (i = itemTop; i < nitem && i < itemTop + rows; i++) {
    kFrame(12, y + 4, 18, 18, 2);
    if (packed[i]) kFill(16, y + 8, 10, 10, true);
    kText(item[i], 42, y + 4, stdFont, false);
    if (removing) kText("x", W - 24, y + 4, boldFont, false);
    kAdd(B_ITEM + i, "", 0, y, W, rowH);
    rule(y + rowH - 1);
    y += rowH;
  }
  { Coord bx = 8, w4 = (W - 16 - 18) / 4;
    kDrawButton(kAdd(B_DONE, "Done", bx, H - 38, w4, 32), boldFont); bx += w4 + 6;
    kDrawButton(kAdd(B_TADD, "Add", bx, H - 38, w4, 32), boldFont); bx += w4 + 6;
    kDrawButton(kAdd(B_TREM, removing ? "Stop" : "Remove", bx, H - 38, w4, 32), boldFont); bx += w4 + 6;
    kDrawButton(kAdd(B_TNEW, "New", bx, H - 38, w4, 32), boldFont); }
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
  if (sub == 1) { drawPhrases(); return; }
  if (sub == 2) { drawShow(); return; }
  if (sub == 3) { drawKnow(); return; }
  if (trip) { drawTrip(); return; }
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
  if (pack() >= 0) {
    y += 8;
    kDrawButton(kAdd(B_PHRASES, "Phrases to show", 8, y, W - 16, 40), boldFont);
    y += 48;
    if (!StrCompare(c->name, "China")) {
      kDrawButton(kAdd(B_KNOW, "Good to know", 8, y, W - 16, 40), boldFont);
      y += 50;
    }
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
  { Coord w3 = (W - 16 - 12) / 3;
    kDrawButton(kAdd(B_ABOUT, "Read more", 8, H - 38, w3, 32), boldFont);
    kDrawButton(kAdd(B_GUIDE, "Guide", 8 + w3 + 6, H - 38, w3, 32), boldFont);
    kDrawButton(kAdd(B_TRIP, "Trip", 8 + 2 * (w3 + 6), H - 38, w3, 32), boldFont); }
}

// a text dialog (TextForm): label, the text to start with, room in out; true when OK was tapped
static Boolean askText(const char *label, const char *start, char *out, UInt16 room) {
  FormType *frm, *old = FrmGetActiveForm();
  FieldType *fld;
  MemHandle h;
  Boolean ok;
  UInt16 button, prev = WinSetCoordinateSystem(kCoordinatesStandard);
  frm = FrmInitForm(TextForm);
  FrmSetActiveForm(frm);
  FrmCopyLabel(frm, TextLabel, label);
  fld = (FieldType *)FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, TextField));
  h = MemHandleNew(room);
  { char *p = (char *)MemHandleLock(h);
    StrNCopy(p, start, room - 1); p[room - 1] = 0;
    MemHandleUnlock(h); }
  FldSetTextHandle(fld, h);
  FrmSetFocus(frm, FrmGetObjectIndex(frm, TextField));
  button = FrmDoDialog(frm);
  ok = button == TextOK;
  if (ok) {
    const char *s = FldGetTextPtr(fld);
    UInt16 n = 0;
    for (; s && *s && n < room - 1; s++) out[n++] = *s == '\n' ? ' ' : *s;
    out[n] = 0;
  }
  FrmDeleteForm(frm);
  FrmSetActiveForm(old);
  WinSetCoordinateSystem(prev);
  return ok;
}
static void edit(UInt16 i) {
  if (askText(noteName[i], note[i], note[i], VMAX)) saveNotes();
  draw();
}
// the system date picker (SelectDay, the calendar of Date Book); it works in standard coordinates
static void tripAsk(Boolean first) {
  Int32 *day = first ? &fromDay : &toDay;
  Int32 start = *day >= 0 ? *day : (!first && fromDay >= 0) ? fromDay : todayDay();
  Int16 y, m, d;
  UInt16 prev;
  Boolean ok;
  dayParts(start, &y, &m, &d);
  prev = WinSetCoordinateSystem(kCoordinatesStandard);
  ok = SelectDay(selectDayByDay, &m, &d, &y, first ? "Leave" : "Back");
  WinSetCoordinateSystem(prev);
  if (ok && y >= 1990 && y <= 2037) { *day = dayOf(y, m, d); saveTrip(); }
  draw();
}
static void tripClear(Boolean first) { if (first) fromDay = -1; else toDay = -1; saveTrip(); }
static void tripAdd(void) {
  char in[VITEM];
  if (nitem >= NITEM) { kCustomAlert(FullAlert, "", "", ""); draw(); return; }
  if (askText("Take along", "", in, VITEM) && in[0]) { StrCopy(item[nitem], in); packed[nitem++] = false; saveTrip(); }
  draw();
}

static Boolean handler(EventType *e) {
  switch (e->eType) {
    case frmOpenEvent: FrmDrawForm(FrmGetActiveForm()); draw(); return true;
    case frmUpdateEvent: case winDisplayChangedEvent: draw(); return true;
    case penDownEvent: {
      KButton *b = kHit(e->screenX, e->screenY);
      if (!b && sub == 2 && !trip && !picking) {   // a phrase: swipe to the next or the one before
        Int16 d = kSwipe(e->screenX, e->screenY);
        if (d) { shown = (shown + PHR_N + d) % PHR_N; draw(); return true; }
      }
      if (!b) return false;
      if (b->id == B_PICK) picking = true;
      else if (b->id == B_PHRASES) sub = 1;
      else if (b->id == B_KNOW) sub = 3;
      else if (b->id == B_DONE) { if (trip) { trip = false; removing = false; } else sub = sub == 2 ? 1 : 0; }
      else if (b->id == B_TRIP) { if (!tripCountry[0]) newTrip(); trip = true; removing = false; }
      else if (b->id == B_TFROM || b->id == B_TTO) { tripAsk(b->id == B_TFROM); return true; }
      else if (b->id == B_TCLR1 || b->id == B_TCLR2) tripClear(b->id == B_TCLR1);
      else if (b->id == B_TADD) { tripAdd(); return true; }
      else if (b->id == B_TREM) removing = !removing;
      else if (b->id == B_TNEW) { newTrip(); removing = false; }
      else if (b->id == B_TUP) itemTop = itemTop > tripRows ? itemTop - tripRows : 0;
      else if (b->id == B_TDOWN) itemTop += tripRows;
      else if (b->id >= B_ITEM && b->id < B_ITEM + NITEM) {
        UInt16 i = b->id - B_ITEM, k;
        if (removing) { for (k = i; k + 1 < nitem; k++) { StrCopy(item[k], item[k + 1]); packed[k] = packed[k + 1]; } nitem--; }
        else packed[i] = !packed[i];
        saveTrip();
      }
      else if (b->id == B_PREV) shown = (shown + PHR_N - 1) % PHR_N;
      else if (b->id == B_NEXT) shown = (shown + 1) % PHR_N;
      else if (b->id >= B_PHRASE && b->id < B_PHRASE + PHR_N) { shown = b->id - B_PHRASE; sub = 2; }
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
  loadTrip();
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
