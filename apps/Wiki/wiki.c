// Wiki: Wikipedia and the Wikivoyage travel guide (kindle-palmos). Search, read as pages, and everything read is
// kept for later without a network. wiki.sh does the fetching: requests in PALM/Wiki/request; it writes found,
// art/<n>.txt, list, latest and status. PALM/Wiki/open ("site<TAB>title") is what another app wants shown
// (Travel), or "art<TAB>n": the kept article n (Offgrid's Library). With encryption on, only the last few opened are in
// RAM (the rest is encrypted on the drive): a kept one that is not there is asked for with "load<TAB>n" (PALM/Wiki/ondemand
// tells wiki.sh that this app asks so). Text: the Wikipedia and Wikivoyage authors, CC BY-SA 4.0.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#include "../ksel.h"
#include "../readfont.h"
#include "language.h"   // from PumpkinOS libpumpkin: the Unicode plug-in (apps/Unicode), when it is installed

#define BASE "/PALM/Wiki"
#define MAXL 160   // the last 40 read, and the articles of a pack (Offgrid: the survival pack, two languages)
#define MAXF 9
#define MAXPG 300

typedef struct { UInt16 n; char site[12], lang[4], title[64]; } Saved;
static UInt16 vol;
static Saved saved[MAXL];
static UInt16 nsaved, listPage;
static char *found[MAXF];
static char foundText[2600];
static UInt16 nfound;
static char *art;                    // the open article: title, "site lang", text
static const char *body, *artTitle;
static char artSite[20];
static UInt16 artNo, rpage, rpages, rstart[MAXPG];
static UInt16 wantAt;   // back from Dict: the offset + 1 to keep on screen until the first tap, 0: none
static UInt16 site, lang;            // 0 Wikipedia / Wikivoyage; 0 en / de / es / fr
static const char *siteId[2] = { "wikipedia", "wikivoyage" };
static const char *siteName[2] = { "Wikipedia", "City guide" };
static const char *langId[4] = { "en", "de", "es", "fr" };
static char message[64];
static char noteLabel[8] = "Note";   // the button turns into Saved / Exists
static UInt32 waiting;               // when a request went out, 0: none
static Boolean wantList;             // waiting for search results (else for an article)
static char typed[62];
static char relText[1800];           // related: "#n<TAB>title", then "n<TAB>title<TAB>why" a line
static char *rel[9];
static UInt16 nrel;
static Boolean wantRel;              // waiting for the related list of the open article
static Boolean loading;              // waiting for wiki.sh to bring a kept article back into RAM ("load")
static UInt16 loadAt;                // then: the offset + 1 to show (back from Dict), 0: the start
enum { V_HOME, V_FOUND, V_READ, V_REL };
static UInt16 view;
enum { B_SEARCH = 1, B_SITE, B_LANG, B_BACK, B_PREV, B_NEXT, B_DEL, B_LPREV, B_LNEXT, B_SIZE, B_REL, B_NOTE, B_FOUND = 200, B_ROW = 300, B_SAVED = 400 };   // B_SAVED + up to MAXL

static UInt32 readFile(const char *path, char *buf, UInt32 max) {
  FileRef f;
  UInt32 got = 0;
  buf[0] = 0;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return 0;
  VFSFileRead(f, max - 1, buf, &got);
  VFSFileClose(f);
  buf[got] = 0;
  return got;
}
static void request(const char *line) {   // appended: the helper takes the file as a whole
  static char all[600];
  readFile(BASE "/request", all, sizeof(all));
  if (StrLen(all) + StrLen(line) + 2 >= sizeof(all)) all[0] = 0;
  StrCat(all, line); StrCat(all, "\n");
  kWriteFile(BASE, BASE "/request", all, StrLen(all));
}

static void loadList(void) {
  static char buf[16000];
  char *p, *e;
  readFile(BASE "/list", buf, sizeof(buf));
  nsaved = 0;
  for (p = buf; *p && nsaved < MAXL; p = e + 1) {
    char *a, *b, *c;
    if (!(e = StrChr(p, '\n'))) break;
    *e = 0;
    if (!(a = StrChr(p, '\t')) || !(b = StrChr(a + 1, '\t')) || !(c = StrChr(b + 1, '\t'))) continue;
    *a = *b = *c = 0;
    saved[nsaved].n = StrAToI(p);
    StrNCopy(saved[nsaved].site, a + 1, 11); saved[nsaved].site[11] = 0;
    StrNCopy(saved[nsaved].lang, b + 1, 3); saved[nsaved].lang[3] = 0;
    StrNCopy(saved[nsaved].title, c + 1, 63); saved[nsaved].title[63] = 0;
    nsaved++;
  }
}
static void loadFound(void) {
  char *p, *e;
  readFile(BASE "/found", foundText, sizeof(foundText));
  nfound = 0;
  if (!(p = StrChr(foundText, '\n'))) return;   // the first line says what was searched
  for (p++; *p && nfound < MAXF; p = e + 1) {
    if (!(e = StrChr(p, '\n'))) break;
    *e = 0;
    found[nfound++] = p;
  }
}

static void loadRel(void) {
  char *p, *e;
  readFile(BASE "/related", relText, sizeof(relText));
  nrel = 0;
  if (!(p = StrChr(relText, '\n'))) return;   // the first line says which article
  for (p++; *p && nrel < 9; p = e + 1) {
    if (!(e = StrChr(p, '\n'))) break;
    *e = 0;
    rel[nrel++] = p;
  }
}

// ------------------------------------------------------------------ the article
static Coord lineFont(const char *p) {   // sets the font for the line at p, returns its height
  FntSetFont(rfFont(*p == 1));
  return FntLineHeight() + (*p == 1 ? 8 : 0);
}
// one wrapped line from p: its length on screen, and where the next one starts
static const char *nextLine(const char *p, UInt16 *len) {
  const char *s = *p == 1 ? p + 1 : p;
  UInt16 n = FntWordWrap(s, W - 24), k;
  if (!n) n = 1;
  for (k = n; k && (s[k - 1] == '\n' || s[k - 1] == ' '); k--) ;
  *len = k;
  s += n;
  while (*s == ' ') s++;
  return s;
}
static void paginate(void) {
  const char *p = body;
  Coord y = KTITLE + 6;
  UInt16 len;
  rpages = 1; rstart[0] = 0;
  while (*p && rpages < MAXPG) {
    Coord lh = lineFont(p);
    const char *q = nextLine(p, &len);
    if (y + lh > H - 46) { rstart[rpages++] = (UInt16)(p - body); y = KTITLE + 6; }
    y += lh;
    p = q;
  }
}
static Boolean openArticle(UInt16 n) {
  char path[48], *a, *b, *na;
  FileRef f;
  UInt32 size = 0, got = 0;
  StrPrintF(path, BASE "/art/%u.txt", n);
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return false;
  VFSFileSize(f, &size);
  if (size > 64000) size = 64000;
  if ((na = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, na, &got); na[got] = 0; }
  VFSFileClose(f);
  if (!na) return false;
  if (!(a = StrChr(na, '\n')) || !(b = StrChr(a + 1, '\n'))) { MemPtrFree(na); return false; }   // the open article stays as it is until the new one is good
  if (art) MemPtrFree(art);
  art = na;
  *a = *b = 0;
  artTitle = art;
  StrNCopy(artSite, a + 1, sizeof(artSite) - 1); artSite[sizeof(artSite) - 1] = 0;
  body = b + 1;
  artNo = n; rpage = 0; view = V_READ; StrCopy(noteLabel, "Note");
  ksOpen(body, StrNCompare(artSite, "wikivoyage", 10) ? "Wikipedia" : "City guide", artTitle);
  paginate();
  return true;
}
// a kept article: 1 open, 2 asked for (not in RAM: wiki.sh decrypts it, poll() opens it), 0 not there
static UInt16 openKept(UInt16 n, UInt16 at) {
  char cmd[24];
  if (openArticle(n)) return 1;
  if (!n) return 0;
  StrPrintF(cmd, "load\t%u", n);
  VFSFileDelete(vol, BASE "/status");
  request(cmd);
  waiting = TimGetSeconds();
  wantList = false; wantRel = false; loading = true; loadAt = at;
  message[0] = 0;
  return 2;
}
static void goTo(UInt16 at) {   // the page with offset at - 1, kept on screen until the first tap
  for (rpage = 0; rpage + 1 < rpages && rstart[rpage + 1] <= at - 1; rpage++) ;
  wantAt = at;
}

// ------------------------------------------------------------------ drawing
static void rule(Coord y) { Coord x; for (x = 8; x < W - 8; x += 4) WinDrawPixel(x, y); }
static void pager(UInt16 id, const char *label, Coord x, Boolean more) {   // an arrow, grey at the end
  KButton *b = kAdd(id, label, x, H - 40, 50, 34);
  b->off = !more;
  kDrawButton(b, boldFont);
}
static void button(UInt16 id, const char *label, Coord x, Coord y, Coord w, Boolean on) {
  KButton *b = kAdd(id, label, x, y, w, 34);
  b->inv = on;
  kDrawButton(b, boldFont);
}
static void line(const char *s, Coord x, Coord y, Coord w, FontID f) {
  FontID old = FntSetFont(f);
  WinDrawTruncChars(s, StrLen(s), x, y, w);
  FntSetFont(old);
}

static void drawHome(void) {
  Coord y = KTITLE + 8;
  UInt16 i, per;
  char s[24];
  kTitle("Wiki", waiting ? (loading ? "opening..." : "fetching...") : "");
  button(B_SEARCH, "Search...", 8, y, W - 16, true);
  y += 42;
  button(B_SITE, siteName[site], 8, y, W / 2 - 12, false);
  StrPrintF(s, "Language: %s", langId[lang]);
  { static char ls[24]; StrCopy(ls, s); button(B_LANG, ls, W / 2 + 4, y, W / 2 - 12, false); }
  y += 42;
  if (message[0]) { kText(message, 12, y, stdFont, false); y += 22; }
  kText(nsaved ? "KEPT, READABLE OFFLINE" : "What you read is kept here.", 12, y, boldFont, false);
  y += 22;
  per = (H - 46 - y) / 30;
  if (listPage * per >= nsaved) listPage = 0;
  for (i = listPage * per; i < nsaved && i < (listPage + 1) * per; i++) {
    const char *kind = StrCompare(saved[i].site, "wikivoyage") ? "" : "guide";
    line(saved[i].title, 12, y + 6, W - 80, stdFont);
    kText(kind[0] ? kind : saved[i].lang, W - 12 - kTextW(kind[0] ? kind : saved[i].lang, boldFont), y + 6, boldFont, false);
    kAdd(B_SAVED + i, "", 0, y, W, 30);
    rule(y + 28);
    y += 30;
  }
  if (nsaved > per) { pager(B_LPREV, "<", W - 130, listPage > 0); pager(B_LNEXT, ">", W - 66, (listPage + 1) * per < nsaved); }
}

static void drawFound(void) {
  Coord y = KTITLE + 4;
  UInt16 i;
  kTitle(siteName[site], "");
  for (i = 0; i < nfound && y + 44 < H - 44; i++) {
    char *tab = StrChr(found[i], '\t');
    if (tab) *tab = 0;
    line(found[i], 12, y + 2, W - 24, boldFont);
    if (tab) { line(tab + 1, 12, y + 21, W - 24, stdFont); }
    kAdd(B_FOUND + i, "", 0, y, W, 44);
    if (tab) *tab = '\t';
    rule(y + 42);
    y += 44;
  }
  if (!nfound) kText("Nothing found.", 12, y + 8, stdFont, false);
  button(B_BACK, "Back", 8, H - 40, 80, false);
}

static void drawRead(void) {
  const char *p = body + rstart[rpage], *end = rpage + 1 < rpages ? body + rstart[rpage + 1] : body + StrLen(body);
  Coord y = KTITLE + 6;
  char top[16];
  UInt16 len;
  StrPrintF(top, "%u/%u", rpage + 1, rpages);
  kFill(0, 0, W, KTITLE, false);
  line(artTitle, 10, 4, W - 80, largeBoldFont);
  kText(top, W - 8 - kTextW(top, boldFont), 9, boldFont, false);
  kFill(0, KTITLE - 4, W, 4, true);
  ksBegin();
  while (*p && p < end) {
    Coord lh = lineFont(p);
    FontID f = rfFont(*p == 1);
    const char *s = *p == 1 ? p + 1 : p;
    p = nextLine(p, &len);
    ksLine(s, len, 12, y + (lh - FntLineHeight()), f);
    y += lh;
  }
  if (ksActive()) { ksBar(); return; }
  button(B_BACK, "Back", 8, H - 40, 54, false);
  button(B_REL, "Links", 66, H - 40, 56, false);
  button(B_DEL, "Del", 126, H - 40, 44, false);
  button(B_SIZE, "Aa", 174, H - 40, 40, false);
  button(B_NOTE, noteLabel, 218, H - 40, 60, false);
  pager(B_PREV, "<", W - 120, rpage > 0);
  pager(B_NEXT, ">", W - 58, rpage + 1 < rpages);
}

// the kept articles that belong with this one: a shared category, or one links to the other
static void drawRel(void) {
  Coord y = KTITLE + 4;
  UInt16 i;
  kTitle("Related", "");
  line(artTitle, 12, y + 2, W - 24, boldFont);
  y += 28;
  for (i = 0; i < nrel && y + 44 < H - 44; i++) {
    char *t1 = StrChr(rel[i], '\t'), *t2 = t1 ? StrChr(t1 + 1, '\t') : NULL;
    if (t1) *t1 = 0;
    if (t2) *t2 = 0;
    if (t1) line(t1 + 1, 12, y + 2, W - 24, boldFont);
    if (t2) line(t2 + 1, 12, y + 21, W - 24, stdFont);
    kAdd(B_ROW + i, "", 0, y, W, 44);
    if (t1) *t1 = '\t';
    if (t2) *t2 = '\t';
    rule(y + 42);
    y += 44;
  }
  if (!nrel) {
    kText("Nothing among what you kept belongs with it yet.", 12, y + 8, stdFont, false);
    kText("Read more about the same subject. Articles kept", 12, y + 34, stdFont, false);
    kText("before this update have no links: read them again.", 12, y + 54, stdFont, false);
  }
  button(B_BACK, "Back", 8, H - 40, 80, false);
}

static void draw(void) {
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  if (view == V_READ) drawRead(); else if (view == V_REL) drawRel(); else if (view == V_FOUND) drawFound(); else drawHome();
}

// ------------------------------------------------------------------ actions
static void fetch(const char *verb, UInt16 s, const char *title) {
  char cmd[140];
  StrPrintF(cmd, "%s\t%s\t%s\t%s", verb, siteId[s], langId[lang], title);
  VFSFileDelete(vol, BASE "/status");
  request(cmd);
  waiting = TimGetSeconds();
  wantList = verb[0] == 'f';
  wantRel = false; loading = false;
  message[0] = 0;
}
static void poll(void) {   // what has the helper answered?
  char st[64], *nl;
  if (!waiting) return;
  readFile(BASE "/status", st, sizeof(st));
  if ((nl = StrChr(st, '\n')) != NULL) *nl = 0;
  if (wantRel) {
    if (!StrCompare(st, "related")) { waiting = 0; wantRel = false; loadRel(); view = V_REL; draw(); return; }
    if (!StrNCompare(st, "error", 5) || TimGetSeconds() - waiting > 30) { waiting = 0; wantRel = false; StrCopy(message, "No answer."); view = V_READ; draw(); }
    return;
  }
  if (wantList && !StrCompare(st, "found")) { waiting = 0; loadFound(); view = V_FOUND; draw(); return; }
  if (!wantList && !StrCompare(st, "ok")) {
    char n[12];
    waiting = 0;
    readFile(BASE "/latest", n, sizeof(n));
    loadList();
    if (!openArticle(StrAToI(n))) StrCopy(message, "Couldn't open it.");
    else if (loading && loadAt) goTo(loadAt);
    loading = false; loadAt = 0;
    draw();
    return;
  }
  if (!StrNCompare(st, "error", 5) || TimGetSeconds() - waiting > 90) {
    waiting = 0; loading = false; loadAt = 0;
    StrNCopy(message, st[0] ? st : "error: no answer", sizeof(message) - 1);
    view = V_HOME;
    draw();
  }
}

static Boolean ask(const char *label) {   // a line of text from the reader, into typed
  FormType *frm, *old = FrmGetActiveForm();
  FieldType *fld;
  MemHandle h;
  UInt16 button, prev = WinSetCoordinateSystem(kCoordinatesStandard);
  Boolean ok = false;
  frm = FrmInitForm(TextForm);
  FrmSetActiveForm(frm);
  FrmCopyLabel(frm, TextLabel, label);
  fld = (FieldType *)FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, TextField));
  h = MemHandleNew(sizeof(typed));
  ((char *)MemHandleLock(h))[0] = 0;
  MemHandleUnlock(h);
  FldSetTextHandle(fld, h);
  FrmSetFocus(frm, FrmGetObjectIndex(frm, TextField));
  button = FrmDoDialog(frm);
  if (button == TextOK) {
    const char *s = FldGetTextPtr(fld);
    UInt16 n = 0;
    for (; s && *s && n < sizeof(typed) - 1; s++) typed[n++] = *s == '\t' || *s == '\n' ? ' ' : *s;
    typed[n] = 0;
    ok = n > 0;
  }
  FrmDeleteForm(frm);
  FrmSetActiveForm(old);
  WinSetCoordinateSystem(prev);
  return ok;
}

// Knowledge: the article becomes a note (PALM/Knowledge/<title>.txt) with its first paragraph and where it is from.
// An existing note with that title is left alone.
static void makeNote(void) {
  char title[36], path[80], *note;
  const char *p = body, *e;
  UInt16 n = 0, len = 0;
  FileRef f;
  for (; artTitle[n] && n < 34; n++) title[n] = (artTitle[n] == '/' || artTitle[n] == '\\' || artTitle[n] == ':') ? ' ' : artTitle[n];
  while (n && title[n - 1] == ' ') n--;
  title[n] = 0;
  if (!n) return;
  StrPrintF(path, "/PALM/Knowledge/%s.txt", title);
  if (VFSFileOpen(vol, path, vfsModeRead, &f) == errNone) { VFSFileClose(f); StrCopy(noteLabel, "Exists"); return; }
  while (*p) {   // the first paragraph: a line that isn't a heading and is long enough to say something
    e = StrChr(p, '\n'); if (!e) e = p + StrLen(p);
    if (*p != 1 && e - p > 60) break;
    p = *e ? e + 1 : e;
  }
  if (*p) { e = StrChr(p, '\n'); len = e ? (UInt16)(e - p) : StrLen(p); if (len > 700) len = 700; }
  if (!(note = MemPtrNew(StrLen(artTitle) + len + 160))) return;
  StrPrintF(note, "%s, %s.\n\n", artTitle, StrNCompare(artSite, "wikivoyage", 10) ? "from Wikipedia" : "from the city guide");
  if (len) { UInt16 k = StrLen(note); MemMove(note + k, p, len); note[k + len] = '\n'; note[k + len + 1] = 0; }
  VFSDirCreate(vol, "/PALM");
  kWriteFile("/PALM/Knowledge", path, note, StrLen(note));
  MemPtrFree(note);
  StrCopy(noteLabel, "Saved");
}

static void tapped(KButton *b) {
  if (b->id == B_SEARCH) { if (ask(site ? "City or region" : "Look up")) fetch("find", site, typed); }
  else if (b->id == B_SITE) site = !site;
  else if (b->id == B_LANG) { lang = (lang + 1) % 4; kWriteFile(BASE, BASE "/lang", langId[lang], 2); }
  else if (b->id == B_BACK) { if (view == V_REL) view = V_READ; else { view = V_HOME; loadList(); } }
  else if (b->id == B_REL) {
    char cmd[24];
    StrPrintF(cmd, "related\t%u", artNo);
    VFSFileDelete(vol, BASE "/status");
    request(cmd);
    waiting = TimGetSeconds();
    wantRel = true; wantList = false;
    message[0] = 0;
  }
  else if (b->id >= B_ROW && b->id < B_SAVED) {
    char *t = StrChr(rel[b->id - B_ROW], '\t');
    UInt16 n;
    if (t) { *t = 0; n = StrAToI(rel[b->id - B_ROW]); *t = '\t'; if (!openKept(n, 0)) StrCopy(message, "Couldn't open it."); }
  }
  else if (b->id == B_NOTE) makeNote();
  else if (b->id == B_SIZE) {   // the same place in the article, in the new size
    UInt16 at = rstart[rpage];
    rfNext();
    paginate();
    for (rpage = 0; rpage + 1 < rpages && rstart[rpage + 1] <= at; rpage++) ;
    ksn = 0;
  }
  else if (b->id == B_PREV) { if (rpage) rpage--; }
  else if (b->id == B_NEXT) { if (rpage + 1 < rpages) rpage++; }
  else if (b->id == B_LPREV) { if (listPage) listPage--; }
  else if (b->id == B_LNEXT) listPage++;
  else if (b->id == B_DEL) {
    char cmd[24];
    UInt16 i, k = 0;
    StrPrintF(cmd, "remove\t%u", artNo);
    request(cmd);
    for (i = 0; i < nsaved; i++) if (saved[i].n != artNo) saved[k++] = saved[i];   // gone at once
    nsaved = k; view = V_HOME;
  }
  else if (b->id >= B_FOUND && b->id < B_ROW) {
    char title[64], *tab;
    StrNCopy(title, found[b->id - B_FOUND], sizeof(title) - 1); title[sizeof(title) - 1] = 0;
    if ((tab = StrChr(title, '\t')) != NULL) *tab = 0;
    view = V_HOME;
    fetch("get", site, title);
  }
  else if (b->id >= B_SAVED) { if (!openKept(saved[b->id - B_SAVED].n, 0)) StrCopy(message, "Couldn't open it."); }
  draw();
}

static void wanted(void) {   // another app asked for an article
  char buf[100], *tab, *nl;
  UInt16 s, i;
  if (!readFile(BASE "/open", buf, sizeof(buf))) return;
  VFSFileDelete(vol, BASE "/open");
  if ((nl = StrChr(buf, '\n')) != NULL) *nl = 0;
  if (!(tab = StrChr(buf, '\t'))) return;
  *tab = 0;
  if (!StrCompare(buf, "art")) {   // a kept article by its number, in its own language and site (Offgrid's Library)
    UInt16 n = (UInt16)StrAToI(tab + 1), at, r;
    char *pg = StrChr(tab + 1, '\t');   // "art<TAB>n<TAB>offset": back from Dict, on the page it was left
    for (i = 0; i < nsaved; i++) if (saved[i].n == n) { site = StrCompare(saved[i].site, "wikivoyage") ? 0 : 1; break; }
    at = pg ? (UInt16)StrAToI(pg + 1) + 1 : 0;
    r = openKept(n, at);
    if (!r) StrCopy(message, "That article is no longer kept.");
    else if (r == 1 && at) goTo(at);   // the screen may still change size (the dock): paged again, the same place
    return;
  }
  s = StrCompare(buf, "wikivoyage") ? 0 : 1;
  site = s;
  lang = 0;                           // the name sent is the English one (for this visit only)
  for (i = 0; i < nsaved; i++)   // kept already: no need for the network
    if (!StrCompare(saved[i].site, siteId[s]) && !StrCompare(saved[i].lang, langId[lang]) && !StrCompare(saved[i].title, tab + 1)) {
      openKept(saved[i].n, 0);
      return;
    }
  fetch("get", s, tab + 1);
}

// Look up leaves for Dict: started again, Wiki opens this article (PALM/Wiki/open, as Offgrid's Library does)
static void backToArticle(void) {
  char s[24];
  StrPrintF(s, "art\t%u\t%u\n", artNo, rstart[rpage]);
  kWriteFile(BASE, BASE "/open", s, StrLen(s));
}

static Boolean handler(EventType *e) {
  switch (e->eType) {
    case frmOpenEvent: FrmDrawForm(FrmGetActiveForm()); kScreen(); wanted(); draw(); return true;
    case frmUpdateEvent: case winDisplayChangedEvent:
      if (view == V_READ) {
        kScreen(); paginate();
        if (wantAt) for (rpage = 0; rpage + 1 < rpages && rstart[rpage + 1] < wantAt; rpage++) ;
        if (rpage >= rpages) rpage = rpages - 1;
      }
      draw(); return true;
    case penDownEvent: {
      KButton *b = kHit(e->screenX, e->screenY);
      wantAt = 0;
      if (b && b->id >= KS_ID && b->id < KS_ID + KS_N) { ksButton(b->id); draw(); return true; }
      if (b) { tapped(b); return true; }
      if (view == V_READ && ksPen(e->screenX, e->screenY, draw)) {
        if (ksSwipe) { if (ksSwipe < 0) { if (rpage) rpage--; } else if (rpage + 1 < rpages) rpage++; ksSwipe = 0; }
        draw(); return true;
      }
      return false; }
    default: return false;
  }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 err, i;
  UInt32 it = vfsIteratorStart;
  char l[8];
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  rfLoad();
  ksAway = backToArticle;
  { // with the Unicode plug-in installed the text is UTF-8 (Asian scripts, Cyrillic, emoji); wiki.sh follows the file PALM/Wiki/utf8
    language_t *ul = LanguageInit(langUTF8);
    if (ul) { LanguageSelect(ul); kWriteFile(BASE, BASE "/utf8", "1", 1); }
    else VFSFileDelete(vol, BASE "/utf8");
  }
  readFile(BASE "/lang", l, sizeof(l));
  lang = 0;
  for (i = 0; i < 4; i++) if (!StrNCompare(l, langId[i], 2)) lang = i;
  view = V_HOME; waiting = 0; message[0] = 0; site = 0; listPage = 0; art = NULL; loading = false; loadAt = 0;
  kWriteFile(BASE, BASE "/ondemand", "1", 1);   // wiki.sh: this app asks for a kept article that is not in RAM
  loadList();
  FrmGotoForm(MainForm);
  do {
    kGetEvent(&e, waiting ? SysTicksPerSecond() : evtWaitForever);
    if (e.eType == nilEvent) { poll(); continue; }
    if (kMenuOpen()) { if (SysHandleEvent(&e) || kMenu(&e)) continue; }
    else {
      if (e.eType == keyDownEvent && view == V_READ && (e.data.keyDown.chr == vchrPageUp || e.data.keyDown.chr == vchrPageDown)) {
        wantAt = 0;
        if (e.data.keyDown.chr == vchrPageUp) { if (rpage) rpage--; } else if (rpage + 1 < rpages) rpage++;
        draw();
        continue;
      }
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
  if (art) MemPtrFree(art);
  FrmCloseAllForms();
  return 0;
}
