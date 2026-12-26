// Cards: flashcards with Leitner spaced repetition. Decks are text files PALM/Cards/<deck>.txt ("front|back" per line),
// progress is kept in PALM/Cards/<deck>.prog. The scheduling is in cards_logic.h (tested on the Mac by cards_test.c).
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#include "cards_logic.h"
#include "cards_decks.h"
#include "../dictlook.h"

#define BASE "/PALM/Cards"
#define MAXD 24

typedef struct { char name[32], title[40]; Int16 ndue, nnew, ncards; UInt8 rev; } Deck;
static Deck decks[MAXD];
static UInt16 ndecks, page, pages;
static UInt16 vol = 0xffff;

// the open deck
static enum { S_LIST, S_STUDY, S_DONE } scr = S_LIST;
static Int16 cur;
static char *text;             // the deck file, cut into cards in place
static CardT cards[CL_MAXC];
static ProgT prog[CL_MAXC];
static ProgHdr hdr;
static int queue[CL_MAXC];
static Int16 ncards, qn, qh, known, missed, nextDays;
static Boolean turned;
static Int32 today;

// ------------------------------------------------------------------ files
static char *readAll(const char *path) {
  FileRef f;
  UInt32 size = 0, got = 0;
  char *p;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if (size > 100000UL) size = 100000UL;
  if ((p = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, p, &got); p[got] = 0; }
  VFSFileClose(f);
  return p;
}
static void writeText(const char *path, const char *t, UInt32 len) {
  FileRef f;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  {   // written aside, then renamed: a full disk leaves the old file (the progress) as it was
    char tmp[80];
    UInt32 n = 0;
    StrPrintF(tmp, "%s.new", path);
    VFSFileDelete(vol, tmp);
    if (VFSFileCreate(vol, tmp) != errNone || VFSFileOpen(vol, tmp, vfsModeWrite, &f) != errNone) return;
    VFSFileWrite(f, len, t, &n);
    VFSFileClose(f);
    if (n != len) { VFSFileDelete(vol, tmp); return; }
    if (VFSFileRename(vol, tmp, path) != errNone) { VFSFileDelete(vol, path); VFSFileRename(vol, tmp, path); }
  }
}
static void paths(const char *name, char *txt, char *prg) {
  if (txt) StrPrintF(txt, BASE "/%s.txt", name);
  if (prg) StrPrintF(prg, BASE "/%s.prog", name);
}
static void saveProg(void) {
  char path[64], *buf;
  if (cur < 0) return;
  paths(decks[cur].name, NULL, path);
  if ((buf = MemPtrNew(64 + 24UL * ncards)) == NULL) return;
  writeText(path, buf, (UInt32)clFormatProg(buf, prog, ncards, &hdr));
  MemPtrFree(buf);
}
// the deck's text and progress into the globals; false when the file is missing
static Boolean loadDeck(Int16 i) {
  char path[64], prg[64], *p;
  if (text) { MemPtrFree(text); text = NULL; }
  paths(decks[i].name, path, prg);
  if ((text = readAll(path)) == NULL) return false;
  ncards = (Int16)clParseDeck(text, cards, CL_MAXC, NULL, 0);
  if ((p = readAll(prg)) != NULL) { clParseProg(p, prog, ncards, &hdr); MemPtrFree(p); }
  else clParseProg("", prog, ncards, &hdr);
  return true;
}
static void writeStarters(void) {
  UInt16 i;
  char path[64];
  for (i = 0; i < sizeof(starters) / sizeof(starters[0]); i++) {
    StrPrintF(path, BASE "/%s", starters[i].file);
    writeText(path, starters[i].text, StrLen(starters[i].text));
  }
}
// "My words": the words you kept in Dict (PALM/Dict/words) become a deck, each with its first translations from the dictionary in use. Only
// words not in the deck yet are added (at the end, so the progress of the others stays); a word the dictionary does not have is left for later.
static Boolean syncWords(void) {   // true when the deck got new words
  char *words = readAll("/PALM/Dict/words"), *deck, *out, *p, *line;
  UInt32 dl, wl, lines = 1;
  Boolean added = false;
  if (!words) return false;
  if (!dlOpen(vol)) { MemPtrFree(words); return false; }
  deck = readAll(BASE "/mywords.txt");
  dl = deck ? StrLen(deck) : 0; wl = StrLen(words);
  for (p = words; *p; p++) if (*p == '\n') lines++;
  if (dl + 260UL * lines + 64 > 90000UL) { dlClose(); MemPtrFree(words); if (deck) MemPtrFree(deck); return false; }
  if ((out = MemPtrNew(dl + 260UL * lines + 64)) == NULL) { dlClose(); MemPtrFree(words); if (deck) MemPtrFree(deck); return false; }
  if (deck && dl) StrCopy(out, deck); else StrCopy(out, "# My words\n");
  if (out[StrLen(out) - 1] != '\n') StrCat(out, "\n");
  (void)wl;
  for (p = words; (line = p) && *p; ) {
    char *e = StrChr(p, '\n'), *bar, front[80], head[80], gloss[160], probe[90];
    if (e) { *e = 0; p = e + 1; } else p += StrLen(p);
    if ((bar = StrChr(line, '|')) != NULL) *bar = 0;
    if (!line[0]) continue;
    dlPalm(line, StrLen(line), front, sizeof(front));
    StrPrintF(probe, "\n%s|", front);
    if (StrStr(out, probe)) continue;
    if (!dlLookup(front, head, sizeof(head), gloss, sizeof(gloss))) continue;
    StrCat(out, front); StrCat(out, "|"); StrCat(out, gloss); StrCat(out, "\n");
    added = true;
  }
  if (added) writeText(BASE "/mywords.txt", out, StrLen(out));
  dlClose();
  MemPtrFree(out); MemPtrFree(words); if (deck) MemPtrFree(deck);
  return added;
}
static void sortDecks(void) {   // by title, a simple insertion sort
  UInt16 i, j;
  for (i = 1; i < ndecks; i++) {
    Deck d = decks[i];
    for (j = i; j > 0 && StrCaselessCompare(decks[j - 1].title, d.title) > 0; j--) decks[j] = decks[j - 1];
    decks[j] = d;
  }
}
static void scan(Boolean again) {
  FileRef dir;
  FileInfoType info;
  UInt32 it = vfsIteratorStart;
  char fn[48];
  UInt16 i;
  ndecks = 0;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  if (VFSFileOpen(vol, BASE, vfsModeRead, &dir) == errNone) {
    info.nameP = fn; info.nameBufLen = sizeof(fn);
    while (it != vfsIteratorStop && ndecks < MAXD && VFSDirEntryEnumerate(dir, &it, &info) == errNone) {
      UInt16 l;
      fn[sizeof(fn) - 1] = 0;
      l = StrLen(fn);
      if (l < 5 || l - 4 >= sizeof(decks[0].name) || StrCaselessCompare(fn + l - 4, ".txt")) continue;
      StrNCopy(decks[ndecks].name, fn, l - 4); decks[ndecks].name[l - 4] = 0;
      ndecks++;
    }
    VFSFileClose(dir);
  }
  if (!ndecks && !again) { writeStarters(); scan(true); return; }
  today = (Int32)(TimGetSeconds() / 86400UL);
  for (i = 0; i < ndecks; i++) {
    Deck *d = &decks[i];
    char path[64], *t;
    Int16 dummy;
    d->ncards = d->ndue = d->nnew = 0; d->rev = 0; d->title[0] = 0;
    paths(d->name, path, NULL);
    if ((t = readAll(path)) != NULL) {   // a deck's title: its first comment line
      static CardT tc[CL_MAXC];
      char prg[64], *p;
      Int16 nc = (Int16)clParseDeck(t, tc, CL_MAXC, d->title, sizeof(d->title));
      d->ncards = nc;
      paths(d->name, NULL, prg);
      if ((p = readAll(prg)) != NULL) { clParseProg(p, prog, nc, &hdr); MemPtrFree(p); } else clParseProg("", prog, nc, &hdr);
      { int due, nw, next; clCounts(prog, nc, (int)today, clNewAllowed(&hdr, (int)today), &due, &nw, &next); d->ndue = (Int16)due; d->nnew = (Int16)nw; }
      d->rev = hdr.rev;
      MemPtrFree(t);
    }
    (void)dummy;
    if (!d->title[0]) StrCopy(d->title, d->name);
  }
  sortDecks();
  pages = 1;
}

// ------------------------------------------------------------------ session
static void startSession(Int16 i) {
  int due, nw, next;
  cur = i;
  scr = S_STUDY;
  if (!loadDeck(i)) { scr = S_LIST; cur = -1; return; }
  today = (Int32)(TimGetSeconds() / 86400UL);
  qn = (Int16)clBuildQueue(prog, ncards, (int)today, clNewAllowed(&hdr, (int)today), queue);
  qh = 0; known = missed = 0; turned = false;
  clCounts(prog, ncards, (int)today, clNewAllowed(&hdr, (int)today), &due, &nw, &next);
  nextDays = (Int16)next;
  if (qn == 0) scr = S_DONE;
}
static void answer(Boolean know) {
  int c = queue[qh];
  int due, nw, next;
  clAnswer(&prog[c], &hdr, know, (int)today);
  if (know) { known++; qh++; } else { missed++; clMiss(queue, qn, qh); }
  saveProg();
  turned = false;
  if (qh >= qn) {
    scr = S_DONE;
    clCounts(prog, ncards, (int)today, clNewAllowed(&hdr, (int)today), &due, &nw, &next);
    nextDays = (Int16)next;
  }
}
static void closeDeck(void) {
  if (text) { MemPtrFree(text); text = NULL; }
  cur = -1;
  scr = S_LIST;
  scan(true);
}

// ------------------------------------------------------------------ screens
static Coord lineH(FontID f) { FontID o = FntSetFont(f); Coord h = FntLineHeight(); FntSetFont(o); return h; }
static UInt16 lineCount(const char *s, Coord w, FontID f) {   // lines the text needs in this font and width
  FontID o = FntSetFont(f);
  UInt16 k = 0, n;
  while (*s && k < 200) { n = FntWordWrap(s, w); if (!n) break; s += n; k++; }
  FntSetFont(o);
  return k;
}
// the text centred in the box (x, y, w, h): the largest font that fits, else standard; what does not fit is cut
static void centred(const char *s, Coord x, Coord y, Coord w, Coord h, Boolean bigOk) {
  FontID f = bigOk && lineCount(s, w, largeFont) * lineH(largeFont) <= h ? largeFont : stdFont;
  UInt16 lines = lineCount(s, w, f), maxl = (UInt16)(h / lineH(f)), k;
  FontID o = FntSetFont(f);
  Coord lh = FntLineHeight();
  if (!maxl) maxl = 1;
  if (lines > maxl) lines = maxl;
  y += (h - lines * lh) / 2;
  for (k = 0; k < lines && *s; k++) {
    UInt16 n = FntWordWrap(s, w), shown = n;
    if (!n) break;
    while (shown && (s[shown - 1] == '\n' || s[shown - 1] == ' ')) shown--;
    WinDrawChars(s, shown, x + (w - FntCharsWidth(s, shown)) / 2, y);
    s += n; y += lh;
  }
  FntSetFont(o);
}
static const char *nextText(Int16 d, char *buf) {
  if (d < 0) return "Nothing else is scheduled";
  if (d == 1) return "Next: tomorrow";
  StrPrintF(buf, "Next: in %d days", d);
  return buf;
}
static void drawList(void) {
  UInt16 i, pp, rowTop = KTITLE + 4;
  Coord y = rowTop, rowH = 72;
  char sub[56];
  kTitle("Cards", "");
  pp = (UInt16)((H - rowTop - 96) / rowH);
  if (pp < 1) pp = 1;
  pages = ndecks ? (ndecks + pp - 1) / pp : 1;
  if (page >= pages) page = pages - 1;
  if (!ndecks) kText("No decks found.", 16, y + 14, boldFont, false);
  for (i = page * pp; i < ndecks && i < (page + 1) * pp; i++, y += rowH) {
    Deck *d = &decks[i];
    kAdd(100 + i, "", 0, y, W, rowH);
    StrPrintF(sub, "%d due, %d new, %d cards%s", d->ndue, d->nnew, d->ncards, d->rev ? ", reversed" : "");
    { FontID o = FntSetFont(boldFont); WinDrawTruncChars(d->title, StrLen(d->title), 16, y + 8, W - 32); FntSetFont(o); }
    kText(sub, 16, y + 38, stdFont, false);
    kDotRule(y + rowH - 2);
  }
  if (pages > 1) {
    char pg[12];
    KButton *b = kAdd(2001, "<", W - 190, H - 94, 56, 44); kDrawButton(b, boldFont);
    StrPrintF(pg, "%u/%u", page + 1, pages);
    kTextC(pg, W - 100, H - 84, boldFont);
    b = kAdd(2002, ">", W - 72, H - 94, 56, 44); kDrawButton(b, boldFont);
  }
  kText("Put your own decks as .txt files in PALM/Cards", 16, H - 34, stdFont, false);
}
static void drawStudy(void) {
  char right[20], toggle[20];
  Coord fx = 16, fy = KTITLE + 12, fw = W - 32, fh, ansY = H - 124;
  KButton *b;
  const char *front, *back;
  StrPrintF(right, "%d due", qn - qh);
  kTitle(decks[cur].title, right);
  fh = ansY - 10 - fy;
  kFrame(fx, fy, fw, fh, 3);
  front = hdr.rev ? cards[queue[qh]].back : cards[queue[qh]].front;
  back = hdr.rev ? cards[queue[qh]].front : cards[queue[qh]].back;
  if (!turned) {
    centred(front, fx + 16, fy + 8, fw - 32, fh - 16, true);
    kTextC("Tap to turn", W / 2, ansY + 18, boldFont);
  } else {
    Coord half = fh / 2;
    centred(front, fx + 16, fy + 6, fw - 32, half - 12, true);
    kFill(fx + 24, fy + half - 1, fw - 48, 2, true);
    centred(back, fx + 16, fy + half + 6, fw - 32, fh - half - 12, true);
    b = kAdd(1, "Do not know", fx, ansY, fw / 2 - 6, 60); kDrawButton(b, boldFont);
    b = kAdd(2, "Know it", fx + fw / 2 + 6, ansY, fw / 2 - 6, 60); kDrawButton(b, boldFont);
  }
  b = kAdd(3, "Back", fx, H - 56, 150, 44); kDrawButton(b, boldFont);
  StrPrintF(toggle, "Reverse: %s", hdr.rev ? "on" : "off");
  b = kAdd(4, toggle, W - 16 - 230, H - 56, 230, 44); kDrawButton(b, boldFont);
}
static void drawDone(void) {
  char l[40], nb[32];
  Coord y = KTITLE + 60;
  kTitle(decks[cur].title, "");
  kTextC("Done for today", W / 2, y, largeBoldFont);
  StrPrintF(l, "Known: %d    Missed: %d", known, missed);
  kTextC(l, W / 2, y + 60, largeFont);
  kTextC(nextText(nextDays, nb), W / 2, y + 120, boldFont);
  kAdd(3, "Back to decks", 16, H - 56, 250, 44);
  kDrawButton(&kb[nkb - 1], boldFont);
}
static void draw(void) {
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  if (scr == S_LIST) drawList(); else if (scr == S_STUDY) drawStudy(); else drawDone();
}

static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  if (scr == S_LIST) {
    if (!b) return;
    if (b->id == 2001) { if (page) page--; draw(); return; }
    if (b->id == 2002) { if (page + 1 < pages) page++; draw(); return; }
    if (b->id >= 100 && b->id - 100 < ndecks) { startSession(b->id - 100); draw(); }
    return;
  }
  if (b && b->id == 3) { closeDeck(); draw(); return; }
  if (scr != S_STUDY) return;
  if (b && b->id == 4) { hdr.rev = !hdr.rev; saveProg(); draw(); return; }
  if (!turned) { if (!b && y > KTITLE && y < H - 124) { turned = true; draw(); } return; }
  if (b && b->id == 1) { answer(false); draw(); }
  else if (b && b->id == 2) { answer(true); draw(); }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  clSeed = TimGetSeconds() | 1;
  cur = -1;
  scan(false);   // first: a new folder gets the starter decks
  if (syncWords()) scan(true);
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, evtWaitForever);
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
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  if (text) MemPtrFree(text);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
