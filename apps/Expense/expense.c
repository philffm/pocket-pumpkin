// Expense: what you spend, by month and category, and costs shared with others (kindle-palmos).
// Variants B and C of the design canvas together, with splitting: the month at a glance on top, quick
// entry below (amount, category, note, split, keypad). List shows and deletes the month's entries;
// Split says who paid and who shares, and shows the balances. Everything stays on the Kindle in
// ExpenseDB; PALM/Expense/expenses.csv is rewritten after every change (ncsync.sh copies it to Nextcloud
// Files when Nextcloud is set up).
#include "resource.h"
#include "../kui.h"

#define CREATOR 'Kexp'
#define DBNAME  "ExpenseDB"
#define NCAT 5
#define SETTLE 9                 // a payback, not spending
#define MAXP 6                   // you and 5 others
static const char *cats[NCAT] = { "Food", "Travel", "Shop", "Office", "Other" };

typedef struct { UInt32 when; Int32 cents; UInt8 cat, payer; UInt16 shared; } Exp;   // + the note, NUL-terminated
typedef struct { char names[MAXP][16]; UInt8 n; } People;
static People ppl;
static DmOpenRef db;

enum { M_MAIN, M_LIST, M_SPLIT };
static UInt16 mode = M_MAIN;
static Int16 year, month;        // the month shown
static char amt[12];             // what is typed: digits and one dot
static UInt8 cat, payer;
static UInt16 shared = 1;        // bit 0: you
static char note[40];
static UInt16 listTop;

// ------------------------------------------------------------------ data
static void openDB(void) {
  db = DmOpenDatabaseByTypeCreator('DATA', CREATOR, dmModeReadWrite);
  if (!db) { DmCreateDatabase(0, DBNAME, CREATOR, 'DATA', false); db = DmOpenDatabaseByTypeCreator('DATA', CREATOR, dmModeReadWrite); }
}
static void loadPeople(void) {
  UInt16 size = sizeof(ppl);
  MemSet(&ppl, sizeof(ppl), 0);
  if (PrefGetAppPreferences(CREATOR, 1, &ppl, &size, true) == noPreferenceFound || size != sizeof(ppl) || ppl.n == 0) { MemSet(&ppl, sizeof(ppl), 0); ppl.n = 1; }
  StrCopy(ppl.names[0], "You");
}
static void savePeople(void) { PrefSetAppPreferences(CREATOR, 1, 1, &ppl, sizeof(ppl), true); }

static Boolean get(UInt16 i, Exp *e, char *n, UInt16 max) {
  MemHandle h = DmQueryRecord(db, i);
  UInt8 *p;
  if (!h) return false;
  p = MemHandleLock(h);
  MemMove(e, p, sizeof(Exp));
  if (n) { StrNCopy(n, (char *)p + sizeof(Exp), max - 1); n[max - 1] = 0; }
  MemHandleUnlock(h);
  return true;
}
static void add(const Exp *e, const char *n) {   // records stay in date order (newest last)
  UInt16 at = 0, len = StrLen(n) + 1, i;
  MemHandle h;
  Exp o;
  for (i = DmNumRecords(db); i > 0; i--) if (get(i - 1, &o, NULL, 0) && o.when <= e->when) { at = i; break; }
  if ((h = DmNewRecord(db, &at, sizeof(Exp) + len)) == NULL) return;
  { UInt8 *p = MemHandleLock(h); DmWrite(p, 0, e, sizeof(Exp)); DmWrite(p, sizeof(Exp), n, len); MemHandleUnlock(h); }
  DmReleaseRecord(db, at, true);
}
static Boolean inMonth(UInt32 when) { DateTimeType d; TimSecondsToDateTime(when, &d); return d.year == year && d.month == month; }
static UInt16 bits(UInt16 m) { UInt16 c = 0; while (m) { c += m & 1; m >>= 1; } return c; }

static void money(Int32 c, char *out) {   // 1234 -> "12.34"
  Boolean neg = c < 0;
  if (neg) c = -c;
  StrPrintF(out, "%s%ld.%02ld", neg ? "-" : "", (long)(c / 100), (long)(c % 100));
}

// what each other person owes you (> 0) or you owe them (< 0), over all entries
static void balances(Int32 *bal) {
  UInt16 i, k, n = DmNumRecords(db);
  Exp e;
  MemSet(bal, sizeof(Int32) * MAXP, 0);
  for (i = 0; i < n; i++) {
    UInt16 cnt;
    if (!get(i, &e, NULL, 0) || !(cnt = bits(e.shared))) continue;
    for (k = 0; k < MAXP; k++) {
      Int32 share;
      if (!(e.shared & (1 << k)) || k == e.payer) continue;
      share = e.cents / cnt;
      if (e.payer == 0) bal[k] += share;          // you paid, k shares: k owes you
      else if (k == 0) bal[e.payer] -= share;     // k paid, you share: you owe k
    }
  }
}

static void writeCsv(Boolean tell) {
  UInt16 i, n = DmNumRecords(db), k;
  UInt32 cap = 64 + (UInt32)n * 120, len;
  char *s, nm[40], m[16], who[80];
  Exp e;
  if ((s = MemPtrNew(cap)) == NULL) return;
  StrCopy(s, "date,amount,category,note,paid by,shared by\n");
  for (i = 0; i < n; i++) {
    DateTimeType d;
    if (!get(i, &e, nm, sizeof(nm))) continue;
    for (k = 0; nm[k]; k++) if (nm[k] == ',' || nm[k] == '\n' || nm[k] == '"') nm[k] = ' ';
    TimSecondsToDateTime(e.when, &d);
    money(e.cents, m);
    who[0] = 0;
    for (k = 0; k < MAXP; k++) if (e.shared & (1 << k)) { if (who[0]) StrCat(who, " "); StrCat(who, k < ppl.n ? ppl.names[k] : "?"); }
    len = StrLen(s);
    if (len + 120 >= cap) break;
    StrPrintF(s + len, "%04d-%02d-%02d,%s,%s,%s,%s,%s\n", d.year, d.month, d.day, m, e.cat == SETTLE ? "Payback" : cats[e.cat < NCAT ? e.cat : 4],
              nm, e.payer < ppl.n ? ppl.names[e.payer] : "?", who);
  }
  kWriteFile("/PALM/Expense", "/PALM/Expense/expenses.csv", s, StrLen(s));
  MemPtrFree(s);
  if (tell) { char c[8]; StrIToA(c, n); kCustomAlert(SavedAlert, c, NULL, NULL); }
}

// ------------------------------------------------------------------ screens
enum { B_PREVM = 200, B_NEXTM, B_NOTE, B_SPLIT, B_SAVE, B_LIST, B_CSV, B_BACK, B_DONE, B_SETTLE, B_NEWER, B_OLDER, B_CAT = 300, B_PAYER = 320, B_SHARE = 340, B_KEY = 400, B_ROW = 500 };
static char amtShown[16];

static void titleBar(const char *t) {
  char right[24];
  StrPrintF(right, "%s %d", kMon[month], year);
  kTitle(t, NULL);
  kText(right, W - 46 - kTextW(right, boldFont), 8, boldFont, false);
  kAdd(B_PREVM, "<", W - 46 - kTextW(right, boldFont) - 40, 0, 36, 30);
  kAdd(B_NEXTM, ">", W - 40, 0, 36, 30);
  {   // Palm-style arrows (as in Date Book), the tap areas are the buttons around them
    Coord i, cx = kFind(B_PREVM)->r.topLeft.x + 18, cy = 15;
    for (i = 0; i < 9; i++) WinDrawLine(cx - 5 + i, cy - i, cx - 5 + i, cy + i);
    cx = kFind(B_NEXTM)->r.topLeft.x + 18;
    for (i = 0; i < 9; i++) WinDrawLine(cx + 4 - i, cy - i, cx + 4 - i, cy + i);
  }
}

static void drawMain(void) {
  Int32 tot[NCAT], total = 0, bal[MAXP], best = 1;
  UInt16 i, n = DmNumRecords(db), order[NCAT], k;
  char s[48], m[16];
  Exp e;
  Coord y, x;
  MemSet(tot, sizeof(tot), 0);
  for (i = 0; i < n; i++) if (get(i, &e, NULL, 0) && e.cat < NCAT && inMonth(e.when)) {
    // your part of it: everything you paid that was only yours, or your share of a split
    UInt16 cnt = bits(e.shared);
    Int32 mine = (e.shared & 1) ? (cnt ? e.cents / cnt : e.cents) : 0;
    tot[e.cat] += mine; total += mine;
  }
  balances(bal);
  titleBar("Expense");
  // left: the month; right: the four biggest categories as bars
  kText("This month", 10, 40, stdFont, false);
  money(total, m); StrPrintF(s, "\200 %s", m);
  kText(s, 10, 58, largeBoldFont, false);
  s[0] = 0;
  for (k = 1; k < ppl.n; k++) if (bal[k]) { money(bal[k] > 0 ? bal[k] : -bal[k], m); StrPrintF(s, bal[k] > 0 ? "%s owes you \200%s" : "You owe %s \200%s", ppl.names[k], m); break; }
  kText(s[0] ? s : (ppl.n > 1 ? "All settled" : "People: see Menu"), 10, 92, stdFont, false);
  for (i = 0; i < NCAT; i++) order[i] = i;
  for (i = 1; i < NCAT; i++) for (k = i; k > 0 && tot[order[k]] > tot[order[k - 1]]; k--) { UInt16 t = order[k]; order[k] = order[k - 1]; order[k - 1] = t; }
  best = tot[order[0]] > 0 ? tot[order[0]] : 1;
  x = 206;
  for (i = 0; i < 4; i++) {
    Int32 v = tot[order[i]];
    Coord bw = 96;
    y = 38 + i * 19;
    kText(cats[order[i]], x, y, stdFont, false);
    kFrame(x + 80, y + 4, bw, 12, 2);
    kFill(x + 80, y + 4, (Coord)(bw * v / best), 12, true);
  }
  kFill(8, 118, W - 16, 3, true);
  // the new entry
  kText("New", 10, 132, boldFont, false);
  { char a[16]; StrCopy(a, amt[0] ? amt : "0"); kDigits(a, W - 16 - kDigitsW(a, 26, 7) / 2, 126, 26, 40, 7);
    kText("\200", W - 26 - kDigitsW(a, 26, 7) - kTextW("\200", largeBoldFont), 134, largeBoldFont, false); }
  for (i = 0; i < nkb; i++) {
    KButton *b = &kb[i];
    if (b->id >= B_CAT && b->id < B_CAT + NCAT) b->on = b->id - B_CAT == cat;
    if (b->id == B_PREVM || b->id == B_NEXTM) continue;
    if (b->id == B_NOTE || b->id == B_SPLIT) continue;
    kDrawButton(b, b->id >= B_KEY && b->id < B_KEY + 20 ? largeBoldFont : stdFont);
  }
  // the note and the split, as tappable lines
  { KButton *nb = kFind(B_NOTE), *sb = kFind(B_SPLIT);
    Coord ly = nb->r.topLeft.y + 4, xx;
    StrPrintF(s, "Note: %s", note[0] ? note : "-");
    kFill(0, nb->r.topLeft.y, W, nb->r.extent.y, false);
    WinDrawTruncChars(s, StrLen(s), 10, ly, 190);
    s[0] = 0;
    for (k = 0; k < ppl.n; k++) if (shared & (1 << k)) { if (s[0]) StrCat(s, ", "); StrCat(s, k ? ppl.names[k] : "you"); }
    { char t[64]; StrPrintF(t, "Split: %s \x95", s); FntSetFont(boldFont); xx = W - 10 - FntCharsWidth(t, StrLen(t)); if (xx < 210) xx = 210;
      WinDrawTruncChars(t, StrLen(t), xx, ly, W - 10 - xx); FntSetFont(stdFont); }
    for (xx = 8; xx < W - 8; xx += 6) WinDrawPixel(xx, nb->r.topLeft.y + nb->r.extent.y - 2);
    (void)sb;
  }
}

static void layoutMain(void) {
  static const char *kl[12] = { "7", "8", "9", "4", "5", "6", "1", "2", "3", ".", "0", "Del" };
  Coord y = 176, cw = (W - 20 - 4 * 6) / NCAT, i, kw, kh, top;
  kClear();
  for (i = 0; i < NCAT; i++) kAdd(B_CAT + i, cats[i], 10 + i * (cw + 6), y, cw, 30);
  kAdd(B_NOTE, "", 0, 212, 200, 28);
  kAdd(B_SPLIT, "", 200, 212, W - 200, 28);
  top = 246;
  kw = (W - 20 - 2 * 6) / 3; kh = (H - 48 - top - 3 * 5) / 4;
  for (i = 0; i < 12; i++) kAdd(B_KEY + i, kl[i], 10 + (i % 3) * (kw + 6), top + (i / 3) * (kh + 5), kw, kh);
  { KButton *b = kAdd(B_SAVE, "Save", 10, H - 42, 96, 36); b->inv = true; }
  kAdd(B_LIST, "List", 114, H - 42, 80, 36);
  kAdd(B_CSV, "CSV", 202, H - 42, 70, 36);
}

static void drawList(void) {
  UInt16 i, n = DmNumRecords(db), row = 0, shown = 0;
  Coord y = 42, lh = 30;
  UInt16 per = (UInt16)((H - 90 - 66) / 30);   // above the month's total
  char nm[40], m[16], s[24];
  Exp e;
  Int32 total = 0;
  titleBar("Expense");
  kText("Tap an entry to delete it.", 10, y, stdFont, false);
  y += 24;
  for (i = n; i > 0; i--) {   // newest first
    DateTimeType d;
    if (!get(i - 1, &e, nm, sizeof(nm)) || !inMonth(e.when)) continue;
    if (e.cat < NCAT) total += e.cents;
    if (row++ < listTop) continue;
    if (shown >= per) continue;
    TimSecondsToDateTime(e.when, &d);
    StrPrintF(s, "%d.%d.", d.day, d.month);
    kText(s, 10, y + 4, stdFont, false);
    if (!nm[0]) StrCopy(nm, e.cat == SETTLE ? "Payback" : cats[e.cat < NCAT ? e.cat : 4]);
    FntSetFont(boldFont); WinDrawTruncChars(nm, StrLen(nm), 66, y + 4, 170); FntSetFont(stdFont);
    kText(e.cat == SETTLE ? "payback" : cats[e.cat < NCAT ? e.cat : 4], 240, y + 6, stdFont, false);
    money(e.cents, m);
    kText(m, W - 10 - kTextW(m, boldFont), y + 4, boldFont, false);
    if (bits(e.shared) > 1 || e.payer) kText("\x95", 230, y + 4, boldFont, false);
    { Coord x; for (x = 8; x < W - 8; x += 6) WinDrawPixel(x, y + lh - 2); }
    kAdd(B_ROW + (i - 1), "", 0, y, W, lh);
    y += lh; shown++;
  }
  if (!shown) kText(row ? "No more entries." : "Nothing this month yet.", 10, y + 6, stdFont, false);
  money(total, m); StrPrintF(s, "\200 %s", m);
  kFill(8, H - 86, W - 16, 3, true);
  kText(kMon[month], 10, H - 78, boldFont, false);
  kText(s, W - 10 - kTextW(s, boldFont), H - 78, boldFont, false);
  { UInt16 j; for (j = 0; j < nkb; j++) if (kb[j].id == B_BACK || kb[j].id == B_CSV) kDrawButton(&kb[j], boldFont); }
  if (row > per) {   // more than a page
    KButton *b;
    b = kAdd(B_NEWER, "<", W - 140, H - 42, 60, 36); b->off = !listTop; kDrawButton(b, boldFont);
    b = kAdd(B_OLDER, ">", W - 70, H - 42, 60, 36); b->off = listTop + per >= row; kDrawButton(b, boldFont);
  }
}

static void drawSplit(void) {
  Int32 bal[MAXP];
  UInt16 k;
  Coord y;
  char s[48], m[16];
  titleBar("Split");
  kText("Paid by", 10, 40, boldFont, false);
  kText("Shared by (split equally)", 10, 110, boldFont, false);
  for (k = 0; k < nkb; k++) {
    KButton *b = &kb[k];
    if (b->id >= B_PAYER && b->id < B_PAYER + MAXP) { b->on = b->id - B_PAYER == payer; kDrawButton(b, boldFont); }
    if (b->id >= B_SHARE && b->id < B_SHARE + MAXP) {   // a check box and the name
      UInt16 p = b->id - B_SHARE;
      Coord bx = b->r.topLeft.x + 4, by = b->r.topLeft.y + 4;
      kFill(b->r.topLeft.x, b->r.topLeft.y, b->r.extent.x, b->r.extent.y, false);
      kFrame(bx, by, 22, 22, 3);
      if (shared & (1 << p)) { WinDrawLine(bx + 5, by + 11, bx + 9, by + 16); WinDrawLine(bx + 9, by + 16, bx + 17, by + 5); WinDrawLine(bx + 5, by + 12, bx + 9, by + 17); WinDrawLine(bx + 9, by + 17, bx + 17, by + 6); }
      kText(ppl.names[p], bx + 34, by + 2, stdFont, false);
    }
    if (b->id == B_DONE || b->id == B_SETTLE) kDrawButton(b, boldFont);
  }
  if (ppl.n < 2) kText("Add people under Menu > People.", 10, 140, stdFont, false);
  balances(bal);
  y = 140 + ppl.n * 30 + 14;
  kFrame(10, y, W - 20, 30 + (ppl.n > 1 ? (ppl.n - 1) * 22 : 22), 3);
  kText("Balances", 20, y + 6, boldFont, false);
  for (k = 1; k < ppl.n; k++) {
    money(bal[k] > 0 ? bal[k] : -bal[k], m);
    if (bal[k] > 0) StrPrintF(s, "%s owes you", ppl.names[k]); else if (bal[k] < 0) StrPrintF(s, "You owe %s", ppl.names[k]); else StrPrintF(s, "%s: settled", ppl.names[k]);
    kText(s, 20, y + 6 + k * 22, stdFont, false);
    if (bal[k]) { StrPrintF(s, "\200 %s", m); kText(s, W - 20 - kTextW(s, boldFont), y + 6 + k * 22, boldFont, false); }
  }
}

static void layout(void) {
  UInt16 k;
  kScreen();
  if (mode == M_MAIN) { layoutMain(); return; }
  kClear();
  if (mode == M_LIST) {
    kAdd(B_BACK, "Back", 10, H - 42, 80, 36);
    kAdd(B_CSV, "Export CSV", 98, H - 42, 130, 36);
    return;
  }
  { Coord x = 10; for (k = 0; k < ppl.n; k++) { Coord w = kTextW(k ? ppl.names[k] : "You", boldFont) + 26; if (x + w > W - 10) break; kAdd(B_PAYER + k, k ? ppl.names[k] : "You", x, 66, w, 32); x += w + 6; } }
  for (k = 0; k < ppl.n; k++) kAdd(B_SHARE + k, "", 10, 136 + k * 30, W - 20, 30);
  { KButton *b = kAdd(B_DONE, "Done", 10, H - 42, 90, 36); b->inv = true; }
  kAdd(B_SETTLE, "Settle up", 108, H - 42, 120, 36);
}

static void drawAll(void) {
  layout();
  kFill(0, 0, W, H, false);
  if (mode == M_MAIN) drawMain(); else if (mode == M_LIST) drawList(); else drawSplit();
}

// ------------------------------------------------------------------ input
static void typeKey(const char *k) {
  UInt16 n = StrLen(amt);
  char *dot = StrChr(amt, '.');
  if (!StrCompare(k, "Del")) { if (n) amt[n - 1] = 0; return; }
  if (k[0] == '.') { if (!dot && n < 8) { if (!n) StrCopy(amt, "0"); StrCat(amt, "."); } return; }
  if (dot && StrLen(dot) > 2) return;        // two decimals at most
  if (n >= 8 || (!n && k[0] == '0')) return;
  amt[n] = k[0]; amt[n + 1] = 0;
}
static Int32 cents(void) {
  Int32 v = 0, f = 0, fd = 0;
  char *p = amt;
  for (; *p && *p != '.'; p++) v = v * 10 + (*p - '0');
  if (*p == '.') for (p++; *p && fd < 2; p++, fd++) f = f * 10 + (*p - '0');
  while (fd < 2) { f *= 10; fd++; }
  return v * 100 + f;
}

static void drawAll(void);
static Boolean dialogText(UInt16 formId, UInt16 fieldId, char *text, UInt16 max) {   // a small form with one field
  UInt16 prev, area = PINGetInputAreaState(), r;
  FormType *frm;
  prev = WinSetCoordinateSystem(kCoordinatesStandard);
  frm = FrmInitForm(formId);
  FieldType *fld = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, fieldId));
  MemHandle h = MemHandleNew(max + 1);
  StrCopy(MemHandleLock(h), text); MemHandleUnlock(h);
  FldSetTextHandle(fld, h);
  FrmSetFocus(frm, FrmGetObjectIndex(frm, fieldId));
  r = FrmDoDialog(frm);
  if (r == ExpNoteOK || r == PeopleOK) { char *t = FldGetTextPtr(fld); StrNCopy(text, t ? t : "", max); text[max] = 0; }
  FrmDeleteForm(frm);
  WinSetCoordinateSystem(prev);
  PINSetInputAreaState(area);
  return r == ExpNoteOK || r == PeopleOK;
}

static void editPeople(void) {
  char t[80], *p, *q;
  UInt16 k;
  t[0] = 0;
  for (k = 1; k < ppl.n; k++) { StrCat(t, ppl.names[k]); if (k + 1 < ppl.n) StrCat(t, "\n"); }
  if (!dialogText(PeopleForm, PeopleField, t, 79)) return;
  ppl.n = 1;
  for (p = t; *p && ppl.n < MAXP; p = q) {
    for (q = p; *q && *q != '\n'; q++) ;
    if (*q) *q++ = 0;
    while (*p == ' ') p++;
    if (*p) { StrNCopy(ppl.names[ppl.n], p, 15); ppl.names[ppl.n][15] = 0; ppl.n++; }
  }
  savePeople();
  shared &= (1 << ppl.n) - 1; if (!shared) shared = 1;
  if (payer >= ppl.n) payer = 0;
}

static void saveEntry(void) {
  Exp e;
  Int32 c = cents();
  DateTimeType d;
  if (c <= 0) return;
  MemSet(&e, sizeof(e), 0);
  TimSecondsToDateTime(TimGetSeconds(), &d);
  if (d.year != year || d.month != month) { d.year = year; d.month = month; d.day = 1; d.hour = 12; d.minute = d.second = 0; }   // into the month shown
  e.when = TimDateTimeToSeconds(&d);
  e.cents = c; e.cat = cat; e.payer = payer; e.shared = shared ? shared : 1;
  add(&e, note);
  amt[0] = 0; note[0] = 0; payer = 0; shared = 1;
  writeCsv(false);
}

static void settleUp(void) {
  Int32 bal[MAXP];
  UInt16 k;
  char s[120], m[16], line[40];
  balances(bal);
  s[0] = 0;
  for (k = 1; k < ppl.n; k++) if (bal[k]) { money(bal[k] > 0 ? bal[k] : -bal[k], m); StrPrintF(line, bal[k] > 0 ? "%s pays you %s\n" : "You pay %s %s\n", ppl.names[k], m); if (StrLen(s) + StrLen(line) < sizeof(s)) StrCat(s, line); }
  if (!s[0]) return;
  if (kCustomAlert(SettleAlert, s, NULL, NULL) != 0) return;
  for (k = 1; k < ppl.n; k++) if (bal[k]) {
    Exp e;
    MemSet(&e, sizeof(e), 0);
    e.when = TimGetSeconds(); e.cat = SETTLE;
    e.cents = bal[k] > 0 ? bal[k] : -bal[k];
    if (bal[k] > 0) { e.payer = k; e.shared = 1; } else { e.payer = 0; e.shared = 1 << k; }
    add(&e, "Payback");
  }
  writeCsv(false);
}

static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  if (!b) return;
  if (b->id == B_PREVM || b->id == B_NEXTM) {
    month += b->id == B_PREVM ? -1 : 1;
    if (month < 1) { month = 12; year--; } if (month > 12) { month = 1; year++; }
    listTop = 0; drawAll(); return;
  }
  if (mode == M_MAIN) {
    if (b->id >= B_KEY && b->id < B_KEY + 12) { b->inv = true; kDrawButton(b, largeBoldFont); b->inv = false; typeKey(b->label); drawAll(); return; }
    if (b->id >= B_CAT && b->id < B_CAT + NCAT) { cat = b->id - B_CAT; drawAll(); return; }
    if (b->id == B_NOTE) { dialogText(ExpNoteForm, ExpNoteField, note, 39); drawAll(); return; }
    if (b->id == B_SPLIT) { mode = M_SPLIT; drawAll(); return; }
    if (b->id == B_SAVE) { saveEntry(); drawAll(); return; }
    if (b->id == B_LIST) { mode = M_LIST; listTop = 0; drawAll(); return; }
    if (b->id == B_CSV) { writeCsv(true); drawAll(); return; }
  } else if (mode == M_LIST) {
    { UInt16 per = (UInt16)((H - 90 - 66) / 30);
      if (b->id == B_NEWER) { listTop = listTop > per ? listTop - per : 0; drawAll(); return; }
      if (b->id == B_OLDER) { if (!b->off) listTop += per; drawAll(); return; } }
    if (b->id == B_BACK) { mode = M_MAIN; drawAll(); return; }
    if (b->id == B_CSV) { writeCsv(true); drawAll(); return; }
    if (b->id >= B_ROW) {
      Exp e; char nm[40], m[16], what[64];
      if (get(b->id - B_ROW, &e, nm, sizeof(nm))) {
        money(e.cents, m);
        StrPrintF(what, "%s (\200 %s)", nm[0] ? nm : (e.cat < NCAT ? cats[e.cat] : "Payback"), m);
        if (kCustomAlert(DeleteAlert, what, NULL, NULL) == 0) { DmRemoveRecord(db, b->id - B_ROW); writeCsv(false); listTop = 0; }
      }
      drawAll(); return;
    }
  } else {
    if (b->id >= B_PAYER && b->id < B_PAYER + MAXP) { payer = b->id - B_PAYER; shared |= 1 << payer; drawAll(); return; }
    if (b->id >= B_SHARE && b->id < B_SHARE + MAXP) { shared ^= 1 << (b->id - B_SHARE); if (!shared) shared = 1 << payer; drawAll(); return; }
    if (b->id == B_DONE) { mode = M_MAIN; drawAll(); return; }
    if (b->id == B_SETTLE) { settleUp(); drawAll(); return; }
  }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 area, prev, er;
  DateTimeType d;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  openDB();
  if (!db) return 0;
  loadPeople();
  TimSecondsToDateTime(TimGetSeconds(), &d);
  year = d.year; month = d.month;
  area = PINGetInputAreaState();
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, evtWaitForever);
    if (kMenuOpen() && kMenu(&e)) continue;
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent && e.data.frmLoad.formID == MainForm) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent || e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) { drawAll(); continue; }
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (e.eType == keyDownEvent && mode == M_MAIN && !(e.data.keyDown.modifiers & commandKeyMask)) {
      WChar c = e.data.keyDown.chr; char k[2] = { (char)c, 0 };
      if ((c >= '0' && c <= '9') || c == '.') { typeKey(k); drawAll(); continue; }
      if (c == chrBackspace) { typeKey("Del"); drawAll(); continue; }
    }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      if (e.data.menu.itemID == peopleCmd) editPeople();
      if (e.data.menu.itemID == csvCmd) writeCsv(true);
      drawAll();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  DmCloseDatabase(db);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  PINSetInputAreaState(area);
  return 0;
}
