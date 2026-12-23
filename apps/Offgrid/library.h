// library.h: the Library view of Offgrid, included by offgrid.c. The articles are the Wiki app's: what you read there and
// the survival pack, kept by wiki.sh (pumpkinos-kindle) in PALM/Wiki: list ("n<TAB>site<TAB>lang<TAB>title" a line, newest
// first), art/<n>.txt and .meta, pack ("n<TAB>lang<TAB>title asked for": the articles of the pack). Nothing is copied:
// Library lists them and the Wiki app shows one (PALM/Wiki/open "art<TAB>n", then the app is started). With encryption on
// most texts are not in RAM (encrypted on the drive): their size is in sizes ("n<TAB>bytes of the text").
// Get survival pack: "pack<TAB>survival<TAB>en|de|both" or "pack<TAB>stop" appended to PALM/Wiki/request; wiki.sh says how far
// it is in packstatus (busy pack N/M, done pack M NEW HAD FAILED, stopped pack N/M NEW HAD FAILED, error: why), the
// titles that did not come in packfail ("lang<TAB>title<TAB>why") and how many titles each list has in packinfo.
// A place's panel on the map shows the kept article that goes with its kind (lbFor).
// Texts: the Wikipedia authors, CC BY-SA 4.0.
#define WIKI "/PALM/Wiki"
#define LBMAX 160
enum { B_LSEARCH = 800, B_LPACK, B_LUP, B_LDOWN, B_LSDONE, B_LSGO, B_LSSTOP, B_LSEN, B_LSDE, B_LROW = 820 };

typedef struct { UInt16 n; char lang[4]; UInt8 voy, pack, out; UInt32 size; char title[56]; } LbArt;
static LbArt lb[LBMAX];
static UInt16 lbN, lbPackN, lbShow[LBMAX], lbM, lbTop;
static char lbFilter[40];
static Boolean lbLoaded, lbSheet, lbEn = true, lbDe;
static char lbStatus[160], lbFail[120], lbPref[4];
static UInt32 lbSum, lbAsked;              // what packstatus and packfail said; ticks when Start or Stop was tapped
static Boolean lbLate;                     // asked more than 10 s ago and no answer
static UInt16 lbCount[2];                  // titles in the English and the German list (packinfo), 0: not known

// a place's kind -> the article of the survival pack about it (the titles as in survival-en.txt and survival-de.txt)
#define LBK 5
static const struct { UInt8 k0, k1; const char *t[2]; } lbKind[LBK] = {
  { 1, 3, { "Bivouac shelter", "Biwak" } },          // shelter, hut, alpine hut
  { 4, 4, { "Campsite", "Campingplatz" } },
  { 5, 6, { "Drinking water", "Trinkwasser" } },     // drinking water, spring
  { 14, 14, { "Bicycle tire", "Fahrradreifen" } },   // bike repair
  { 15, 16, { "First aid", "Erste Hilfe" } } };      // pharmacy, hospital
static UInt16 lbKindN[LBK][2];             // the kept article of each, by the title asked for (0: none)

static char *lbField(char *p, char *out, UInt16 max) {   // up to a tab or the line's end; past the tab
  UInt16 i = 0;
  while (*p && *p != '\t' && *p != '\n' && *p != '\r') { if (i < max - 1) out[i++] = *p; p++; }
  out[i] = 0;
  if (*p == '\t') p++;
  return p;
}
static char *lbEol(char *p) { while (*p && *p != '\n') p++; return *p ? p + 1 : p; }
static UInt8 lbLow(UInt8 c) { return (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7) ? c + 32 : c; }
static Boolean lbHas(const char *s, const char *w) {   // w in s, big and small letters alike (Windows-1252)
  UInt16 i;
  if (!*w) return true;
  for (; *s; s++) {
    for (i = 0; w[i] && s[i] && lbLow((UInt8)s[i]) == lbLow((UInt8)w[i]); i++) ;
    if (!w[i]) return true;
  }
  return false;
}
static Boolean lbU8;   // wiki.sh keeps the texts as UTF-8 (the Unicode plug-in is there: PALM/Wiki/.mode is 1); shown here as Windows-1252
static void lbLatin(char *t) {   // UTF-8 -> Windows-1252 in place: Latin-1, the few signs 1252 has, else '?'
  UInt8 *p = (UInt8 *)t, *o = (UInt8 *)t;
  while (*p) {
    if (*p < 0x80) { *o++ = *p++; continue; }
    if ((*p == 0xC2 || *p == 0xC3) && p[1] >= 0x80 && p[1] < 0xC0) { *o++ = *p == 0xC2 ? p[1] : p[1] + 0x40; p += 2; continue; }
    if (*p == 0xE2 && p[1] == 0x80 && p[2] >= 0x80 && p[2] < 0xC0) {
      static const UInt8 from[8] = { 0x93, 0x94, 0x98, 0x99, 0x9C, 0x9D, 0xA2, 0xA6 }, to[8] = { 0x96, 0x97, 0x91, 0x92, 0x93, 0x94, 0x95, 0x85 };
      UInt16 i; UInt8 c = '?';
      for (i = 0; i < 8; i++) if (p[2] == from[i]) c = to[i];
      *o++ = c; p += 3; continue;
    }
    if (*p == 0xE2 && p[1] == 0x82 && p[2] == 0xAC) { *o++ = 0x80; p += 3; continue; }
    *o++ = '?';   // another script, or a cut sequence: one sign for the character
    p++;
    while (*p >= 0x80 && *p < 0xC0) p++;
  }
  *o = 0;
}
static void lbApply(void) {   // the rows shown: all, or the titles with the words searched for
  UInt16 i;
  lbM = 0;
  for (i = 0; i < lbN; i++) if (lbHas(lb[i].title, lbFilter)) lbShow[lbM++] = i;
  if (lbTop >= lbM) lbTop = 0;
}
static UInt32 lbSize(const char *path) {
  FileRef f;
  UInt32 s = 0;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return 0;
  VFSFileSize(f, &s);
  VFSFileClose(f);
  return s;
}
static void lbLoad(void) {
  char *d = readMax(WIKI "/list", 60000UL), *p, f[128];
  UInt16 i, k;
  lbN = 0; lbPackN = 0;
  MemSet(lbKindN, sizeof(lbKindN), 0);
  { char *m = readMax(WIKI "/.mode", 8); lbU8 = m && m[0] == '1'; if (m) MemPtrFree(m); }
  for (p = d; p && *p && lbN < LBMAX; p = lbEol(p)) {
    LbArt *a = &lb[lbN];
    char site[16];
    p = lbField(p, f, sizeof(f)); a->n = (UInt16)StrAToI(f);
    p = lbField(p, site, sizeof(site)); p = lbField(p, a->lang, sizeof(a->lang)); p = lbField(p, f, sizeof(f));
    if (lbU8) lbLatin(f);
    StrNCopy(a->title, f, sizeof(a->title) - 1); a->title[sizeof(a->title) - 1] = 0;
    if (!a->n || !a->title[0]) continue;
    a->voy = !StrCompare(site, "wikivoyage"); a->pack = 0;
    StrPrintF(f, WIKI "/art/%u.txt", a->n); a->size = lbSize(f); a->out = !a->size;
    StrPrintF(f, WIKI "/art/%u.meta", a->n); a->size += lbSize(f);
    for (k = 0; k < LBK && !a->voy; k++)   // kept by hand under the very title: it goes with the place too
      for (i = 0; i < 2; i++) if (!lbKindN[k][i] && !StrCompare(a->lang, i ? "de" : "en") && !StrCompare(a->title, lbKind[k].t[i])) lbKindN[k][i] = a->n;
    lbN++;
  }
  if (d) MemPtrFree(d);
  if ((d = readMax(WIKI "/sizes", 8000UL)) != NULL) {   // the texts that are on the drive, encrypted
    for (p = d; *p; p = lbEol(p)) {
      UInt16 n;
      p = lbField(p, f, sizeof(f)); n = (UInt16)StrAToI(f);
      p = lbField(p, f, sizeof(f));
      for (i = 0; i < lbN; i++) if (lb[i].n == n && lb[i].out) { lb[i].size += (UInt32)StrAToI(f); lb[i].out = 0; }
    }
    MemPtrFree(d);
  }
  if ((d = readMax(WIKI "/pack", 60000UL)) != NULL) {
    for (p = d; *p; p = lbEol(p)) {
      char lg[4], t[64];
      UInt16 n;
      p = lbField(p, f, sizeof(f)); n = (UInt16)StrAToI(f);
      p = lbField(p, lg, sizeof(lg)); p = lbField(p, t, sizeof(t));
      if (lbU8) lbLatin(t);
      for (i = 0; i < lbN; i++) if (lb[i].n == n && !lb[i].pack) { lb[i].pack = 1; lbPackN++; }
      for (k = 0; k < LBK; k++) for (i = 0; i < 2; i++)
        if (!StrCompare(lg, i ? "de" : "en") && !StrCompare(t, lbKind[k].t[i])) lbKindN[k][i] = n;
    }
    MemPtrFree(d);
  }
  lbCount[0] = lbCount[1] = 0;
  if ((d = readMax(WIKI "/packinfo", 400)) != NULL) {   // "survival en 45"
    for (p = d; *p; p = lbEol(p))
      if (!StrNCompare(p, "survival ", 9) && p[11] == ' ') lbCount[p[9] == 'd' ? 1 : 0] = (UInt16)StrAToI(p + 12);
    MemPtrFree(d);
  }
  lbPref[0] = 0;
  if ((d = readMax(WIKI "/lang", 16)) != NULL) { StrNCopy(lbPref, d, 2); lbPref[2] = 0; MemPtrFree(d); }
  lbLoaded = true;
  lbApply();
}
// the kept article for a place's kind, in the Wiki app's language first: its row in lb, -1 when there is none
static Int16 lbFor(UInt8 kind) {
  UInt16 k, j, i;
  if (!lbLoaded) lbLoad();
  for (k = 0; k < LBK; k++) {
    if (kind < lbKind[k].k0 || kind > lbKind[k].k1) continue;
    for (j = 0; j < 2; j++) {
      UInt16 l = !StrCompare(lbPref, "de") ? 1 - j : j, n = lbKindN[k][l];
      if (n) for (i = 0; i < lbN; i++) if (lb[i].n == n) return (Int16)i;
    }
  }
  return -1;
}
static void lbOpen(UInt16 n) {   // the article n, shown by the Wiki app
  DmSearchStateType st;
  UInt16 card;
  LocalID id;
  char s[24];
  if (DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, 'Kwik', true, &card, &id) != errNone) {
    kCustomAlert(InfoAlert, "The Wiki app is not on this Kindle. Get it in App Shelf, then try again.", NULL, NULL);
    return;
  }
  StrPrintF(s, "art\t%u\n", n);
  kWriteFile(WIKI, WIKI "/open", s, StrLen(s));
  StrPrintF(s, "%u\n", view);
  kWriteFile(BASE, BASE "/back", s, StrLen(s));   // opened again, Offgrid shows this view
  SysUIAppSwitch(card, id, sysAppLaunchCmdNormalLaunch, NULL);
}
static void lbStale(void) { lbLoaded = false; }
static const char *lbTitleOf(Int16 i) { return i >= 0 && i < (Int16)lbN ? lb[i].title : ""; }
static void lbOpenRow(Int16 i) { if (i >= 0 && i < (Int16)lbN) lbOpen(lb[i].n); }
static void lbAsk(const char *line) {   // appended: wiki.sh takes the file whole
  FileRef f;
  UInt32 size = 0;
  VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, WIKI);
  if (VFSFileOpen(vol, WIKI "/request", vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, WIKI "/request") != errNone || VFSFileOpen(vol, WIKI "/request", vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileWrite(f, 1, "\n", NULL);
  VFSFileClose(f);
  lbAsked = TimGetTicks(); lbLate = false;
}
static Boolean lbBusy(void) { return !StrNCompare(lbStatus, "busy pack ", 10); }
static Boolean lbPoll(void) {   // packstatus and packfail: true when they changed (the list is read again then)
  char *st = readMax(WIKI "/packstatus", 400), *fl = readMax(WIKI "/packfail", 8000), *p;
  UInt32 sum = 5381;
  UInt16 i = 0, nf = 0;
  lbStatus[0] = 0; lbFail[0] = 0;
  if (st) { for (p = st; *p && *p != '\n' && *p != '\r' && i < sizeof(lbStatus) - 1; p++) lbStatus[i++] = *p; lbStatus[i] = 0; MemPtrFree(st); }
  if (fl) {   // the first titles that did not come, for the sheet
    for (p = fl; *p; p = lbEol(p)) {
      char lg[4], t[64];
      p = lbField(p, lg, sizeof(lg)); p = lbField(p, t, sizeof(t));
      if (lbU8) lbLatin(t);
      if (t[0] && nf < 3 && StrLen(lbFail) + StrLen(t) + 3 < sizeof(lbFail)) { if (nf) StrCat(lbFail, ", "); StrCat(lbFail, t); nf++; }
      for (i = 0; t[i]; i++) sum = sum * 33 + (UInt8)t[i];
    }
    MemPtrFree(fl);
  }
  for (p = lbStatus; *p; p++) sum = sum * 33 + (UInt8)*p;
  if (lbAsked && !lbLate && TimGetTicks() - lbAsked > 10 * SysTicksPerSecond()) { lbLate = true; return true; }   // no answer: say so
  if (sum == lbSum) return false;
  lbSum = sum;
  if (lbStatus[0]) { lbAsked = 0; lbLate = false; }   // the helper has answered
  lbLoad();
  return true;
}

static void lbKB(UInt32 b, char *out) {   // "24 KB", "1.2 MB"
  if (b >= 1048576) StrPrintF(out, "%lu.%lu MB", b / 1048576, b % 1048576 * 10 / 1048576);
  else StrPrintF(out, "%lu KB", (b + 1023) / 1024);
}
static Int16 lbRows(void) { return (Int16)((H - 56 - (KTITLE + 82)) / 48); }
static void drawLibrary(void) {
  KButton *b;
  Coord y = KTITLE + 8;
  Int16 i, per = lbRows();
  char t[96];
  if (!lbLoaded) lbLoad();
  // the search row: looks like a field, opens the text dialog (filled with what was searched)
  kFrame(12, y, W - 24, 40, 2);
  if (lbFilter[0]) { StrPrintF(t, "Title has: %s", lbFilter); kText(t, 24, y + 10, boldFont, false); }
  else kText("Search titles\x85", 24, y + 10, stdFont, false);
  kAdd(B_LSEARCH, "", 12, y, W - 24, 40);
  y += 50;
  if (lbFilter[0]) StrPrintF(t, "%u of %u kept articles", lbM, lbN);
  else if (lbN) StrPrintF(t, "%u article%s kept, %u of the survival pack", lbN, lbN == 1 ? "" : "s", lbPackN);
  else t[0] = 0;
  if (t[0]) kText(t, 12, y, stdFont, false);
  y += 24;
  if (!lbN) {
    y = wrap("No articles kept yet.", 12, y + 4, W - 24, boldFont) + 6;
    y = wrap("Get survival pack fetches about 45 Wikipedia articles a language over Wi-Fi: first aid, water, fire, shelter, knots, "
             "finding your way, weather, signals, plants, animals, mountains, bike repair.", 12, y, W - 24, stdFont) + 6;
    wrap("They stay on the Kindle and open in the Wiki app without a network. What you read in Wiki shows up here too.", 12, y, W - 24, stdFont);
  } else if (!lbM) {
    StrPrintF(t, "No kept title has \"%s\".", lbFilter);
    y = wrap(t, 12, y + 4, W - 24, stdFont) + 4;
    wrap("Tap the search row and leave it empty to see them all.", 12, y, W - 24, stdFont);
  }
  if (lbTop > lbM) lbTop = 0;
  for (i = lbTop; i < (Int16)lbM && i < lbTop + per; i++, y += 48) {
    LbArt *a = &lb[lbShow[i]];
    char sz[16], nm[56];
    UInt16 l = StrLen(a->title);
    StrCopy(nm, a->title);
    while (l > 1 && kTextW(nm, boldFont) > W - 24) nm[--l] = 0;
    kText(nm, 12, y + 3, boldFont, false);
    lbKB(a->size, sz);
    StrPrintF(t, "%s \x95 %s \x95 %s%s", a->lang, a->voy ? "Wikivoyage" : "Wikipedia", sz, a->pack ? " \x95 survival pack" : "");
    kText(t, 12, y + 24, stdFont, false);
    kAdd((UInt16)(B_LROW + i - lbTop), "", 0, y, W, 48);
    kDotRule(y + 46);
  }
  // the bar: the pack (its progress in the label while it comes), the pager
  if (lbBusy()) { static char lab[24]; StrPrintF(lab, "Pack %s", lbStatus + 10); b = kAdd(B_LPACK, lab, 12, H - 42, 200, 34); }
  else b = kAdd(B_LPACK, "Get survival pack", 12, H - 42, 200, 34);
  b->inv = true; kDrawButton(b, boldFont);
  if (lbM > per) {
    b = kAdd(B_LUP, "Up", W - 162, H - 42, 72, 34); b->off = lbTop == 0; kDrawButton(b, boldFont);
    b = kAdd(B_LDOWN, "Down", W - 84, H - 42, 72, 34); b->off = lbTop + per >= (Int16)lbM; kDrawButton(b, boldFont);
  }
}
static UInt16 lbNum(const char **p) { UInt16 v = 0; while (**p == ' ') (*p)++; while (**p >= '0' && **p <= '9') v = v * 10 + (*(*p)++ - '0'); if (**p == '/') (*p)++; return v; }
static void drawPackSheet(void) {
  KButton *b;
  Coord y = KTITLE + 10;
  Boolean busy = lbBusy();
  char t[200], c[48];
  kText("Survival pack", 12, y, boldFont, false);
  kText("over Wi-Fi only", W - 12 - kTextW("over Wi-Fi only", stdFont), y, stdFont, false);
  y = wrap("First aid, water, fire, shelter, knots, finding your way, weather, signals, plants, animals, mountains, bike repair: "
           "Wikipedia articles kept by the Wiki app, to read without a network.", 12, y + 28, W - 24, stdFont) + 4;
  StrPrintF(c, "%u articles from en.wikipedia.org", lbCount[0] ? lbCount[0] : 45);
  kCheckRow(B_LSEN, "English", c, y, lbEn); y += 48;
  StrPrintF(c, "%u Artikel von de.wikipedia.org", lbCount[1] ? lbCount[1] : 45);
  kCheckRow(B_LSDE, "Deutsch", c, y, lbDe); y += 56;
  if (busy) {   // "busy pack N/M"
    const char *p = lbStatus + 10;
    UInt16 dn = lbNum(&p), m = lbNum(&p);
    if (m < 1) m = 1;
    if (dn > m) dn = m;
    StrPrintF(t, "Getting the pack: %u of %u", dn, m);
    kText(t, 12, y, boldFont, false);
    kFrame(12, y + 26, W - 24, 14, 2); kFill(14, y + 28, (Coord)((Int32)(W - 28) * dn / m), 10, true);
    y = wrap("Keep the Kindle on until it is done: it waits while the screen is locked. Stop keeps what came; Start again goes on where it stopped.",
             12, y + 50, W - 24, stdFont);
  } else {
    const char *s = lbStatus, *p;
    t[0] = 0;
    if (lbAsked && lbLate)
      StrCopy(t, "The Wiki helper (wiki.sh) does not answer. If this stays, start Palm OS again.");
    else if (lbAsked) StrCopy(t, "Asking the Wiki helper\x85");
    else if (!StrNCompare(s, "done pack ", 10) || !StrNCompare(s, "stopped pack ", 13)) {   // "done pack M NEW HAD FAILED"
      Boolean done = s[0] == 'd';
      UInt16 dn, m, nw, hd, fl;
      p = s + (done ? 10 : 13);
      dn = lbNum(&p); m = done ? dn : lbNum(&p); nw = lbNum(&p); hd = lbNum(&p); fl = lbNum(&p);
      if (done) StrPrintF(t, "Done: %u new, %u kept already", nw, hd); else StrPrintF(t, "Stopped after %u of %u: %u new, %u kept already", dn, m, nw, hd);
      if (fl) StrPrintF(t + StrLen(t), ", %u did not come (%s%s)", fl, lbFail, fl > 3 ? ", \x85" : "");
      StrCat(t, ".");
    }
    else if (!StrNCompare(s, "error: ", 7)) StrCopy(t, s + 7);
    if (t[0]) y = wrap(t, 12, y, W - 24, t[0] == 'D' || t[0] == 'S' ? stdFont : boldFont) + 6;
    if (y + 3 * 24 <= H - 72)   // room left above the credit
      wrap("Size, an estimate: at most about 70 KB an article, 3 MB a language; most are much smaller. They stay until you remove them in Wiki.",
           12, y, W - 24, stdFont);
  }
  kText("Texts: Wikipedia authors, CC BY-SA 4.0", 12, H - 70, stdFont, false);
  b = kAdd(B_LSDONE, "Done", 12, H - 42, 110, 34); kDrawButton(b, boldFont);
  if (busy) { b = kAdd(B_LSSTOP, "Stop", W - 122, H - 42, 110, 34); kDrawButton(b, boldFont); }
  else if (lbEn || lbDe) { b = kAdd(B_LSGO, "Start", W - 122, H - 42, 110, 34); b->inv = true; b->off = lbAsked && !lbLate; kDrawButton(b, boldFont); }   // no answer for 10 s: may be tapped again
}
static void drawLib(void) { if (lbSheet) drawPackSheet(); else drawLibrary(); }

static Boolean lbType(void) {   // the shared text dialog, filled with what was searched: true when it changed
  FormType *frm, *old = FrmGetActiveForm();
  FieldType *fld;
  MemHandle h;
  UInt16 button, prev = WinSetCoordinateSystem(kCoordinatesStandard);
  Boolean ch = false;
  frm = FrmInitForm(TextForm);
  FrmSetActiveForm(frm);
  FrmCopyLabel(frm, TextLabel, "Titles with");
  fld = (FieldType *)FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, TextField));
  h = MemHandleNew(sizeof(lbFilter));
  StrCopy((char *)MemHandleLock(h), lbFilter);
  MemHandleUnlock(h);
  FldSetTextHandle(fld, h);
  FrmSetFocus(frm, FrmGetObjectIndex(frm, TextField));
  FldSetSelection(fld, 0, StrLen(lbFilter));
  button = FrmDoDialog(frm);
  if (button == TextOK) {
    const char *s = FldGetTextPtr(fld);
    char nw[sizeof(lbFilter)];
    UInt16 n = 0;
    while (s && *s == ' ') s++;
    for (; s && *s && n < sizeof(nw) - 1; s++) nw[n++] = *s == '\t' || *s == '\n' ? ' ' : *s;
    while (n && nw[n - 1] == ' ') n--;
    nw[n] = 0;
    ch = StrCompare(nw, lbFilter) != 0;
    StrCopy(lbFilter, nw);
  }
  FrmDeleteForm(frm);
  FrmSetActiveForm(old);
  WinSetCoordinateSystem(prev);
  return ch;
}
static Boolean lbButton(UInt16 id) {   // true when handled
  if (id == B_LSEARCH) { if (lbType()) { lbTop = 0; lbApply(); } }
  else if (id == B_LPACK) { lbSheet = true; lbPoll(); }
  else if (id == B_LUP) { lbTop = lbTop > lbRows() ? lbTop - lbRows() : 0; }
  else if (id == B_LDOWN) { if (lbTop + lbRows() < (Int16)lbM) lbTop += lbRows(); }
  else if (id >= B_LROW && id < B_LROW + 12) {
    UInt16 i = lbTop + id - B_LROW;
    if (i < lbM) { lbOpen(lb[lbShow[i]].n); return true; }
  }
  else if (id == B_LSDONE) lbSheet = false;
  else if (id == B_LSEN || id == B_LSDE) {   // one tap, one box: nothing else redraws, unless Start comes or goes
    Boolean was = lbEn || lbDe;
    if (id == B_LSEN) lbEn = !lbEn; else lbDe = !lbDe;
    if ((lbEn || lbDe) == was && !lbBusy()) { kCheckSet(kFind(id), id == B_LSEN ? lbEn : lbDe); return true; }
  }
  else if (id == B_LSGO) {
    VFSFileDelete(vol, WIKI "/packstatus");
    lbStatus[0] = 0; lbSum = 0;
    lbAsk(lbEn && lbDe ? "pack\tsurvival\tboth" : lbDe ? "pack\tsurvival\tde" : "pack\tsurvival\ten");
  }
  else if (id == B_LSSTOP) lbAsk("pack\tstop");
  else return false;
  draw();
  return true;
}
