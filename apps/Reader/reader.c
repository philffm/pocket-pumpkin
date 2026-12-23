// Reader: the TXT, HTML and EPUB books on this Kindle, read where they are (kindle-palmos). books.sh finds them and
// turns the open one into pieces: requests in PALM/Reader/request; it writes books, book, marks, cache/c<n>.txt and
// status. Your place is kept in PALM/Reader/pos/<key>; the books and KOReader's notes are never changed.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#include "../ksel.h"
#include "../readfont.h"
#include "language.h"   // from PumpkinOS libpumpkin: the Unicode plug-in (apps/Unicode), when it is installed

#define BASE "/PALM/Reader"
#define MAXB 300
#define MAXC 400
#define MAXH 100
#define MAXPG 200
#define MAXR 64
#define PIECE 32000

static UInt16 vol;
static char *listText, *bookText, *marksText;
static char *books[MAXB];
static UInt16 nbooks, listPage, tocPage;
static UInt32 cstart[MAXC], total, gStart;
static struct { UInt32 at; const char *title; } heads[MAXH];
static UInt16 nc, nh, piece, rpage, rpages, rstart[MAXPG];
static char *body;                   // the piece on screen
static char bookKey[16], bookTitle[64];
static UInt16 ra[MAXR], rb[MAXR], nr;   // KOReader's highlights in this piece: [a, b)
static char message[64];
static UInt32 waiting;               // when a request went out, 0: none
static Boolean noHelper, opening;   // opening: a book was asked for, a list still on its way doesn't count
enum { V_LIST, V_READ, V_TOC };
static UInt16 view;
enum { B_BACK = 1, B_PREV, B_NEXT, B_TOC, B_LPREV, B_LNEXT, B_REFRESH, B_SIZE, B_VIEW, B_VIEWS, B_BOOK = 100, B_HEAD = 500, B_DONE = 2000 };
// Reading status, as for mail: what the list shows. Done is what you ticked, or read to the last page; the keys are
// kept in PALM/Reader/done, the books themselves are never touched.
enum { S_ALL, S_NEW, S_READING, S_DONE, NSHOW };
static const char *showName[NSHOW] = { "All", "New", "Reading", "Done" };
static UInt16 show, shown[MAXB], nshown;
static Boolean showOpen;
static char doneKeys[MAXB * 12];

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
static UInt32 slurpGot;   // how many bytes the last slurp read
static char *slurp(const char *path, UInt32 max) {   // a whole file (at most max) in new memory, or NULL
  FileRef f;
  UInt32 size = 0, got = 0;
  char *p;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if (size > max) size = max;
  if ((p = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, p, &got); p[got] = 0; }
  VFSFileClose(f);
  slurpGot = p ? got : 0;
  return p;
}
static char *nextField(char **p, char sep) {   // cuts the next field off *p
  char *a = *p, *e = StrChr(a, sep);
  if (e) { *e = 0; *p = e + 1; } else *p = a + StrLen(a);
  return a;
}
static UInt32 toNum(const char *s) { UInt32 v = 0; while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0'); return v; }

static void loadList(void) {
  char *p;
  if (listText) MemPtrFree(listText);
  listText = slurp(BASE "/books", 60000);
  nbooks = 0;
  for (p = listText; p && *p && nbooks < MAXB; ) books[nbooks++] = nextField(&p, '\n');
}
static void keyOf(UInt16 i, char *key) {   // the line starts with the book's key
  const char *k = books[i];
  UInt16 n;
  for (n = 0; k[n] && k[n] != '|' && n < 15; n++) key[n] = k[n];
  key[n] = 0;
}
static char *doneLine(const char *key) {   // where the key stands in the list of finished books, or NULL
  char *p = doneKeys;
  UInt16 n = StrLen(key);
  while (*p) {
    if (!StrNCompare(p, key, n) && p[n] == '\n') return p;
    while (*p && *p++ != '\n') ;
  }
  return NULL;
}
static void setDone(const char *key, Boolean on) {
  char *at = doneLine(key);
  UInt16 n = StrLen(key), len = StrLen(doneKeys);
  if (!key[0] || (at != NULL) == on) return;
  if (at) MemMove(at, at + n + 1, len - (at - doneKeys) - n);
  else if (len + n + 2 < sizeof(doneKeys)) { StrCopy(doneKeys + len, key); StrCat(doneKeys, "\n"); }
  else return;
  kWriteFile(BASE, BASE "/done", doneKeys, StrLen(doneKeys));
}
static UInt16 statusOf(UInt16 i) {
  char key[16], rec[220], *p = rec, *pct;
  keyOf(i, key);
  if (doneLine(key)) return S_DONE;
  StrNCopy(rec, books[i], sizeof(rec) - 1); rec[sizeof(rec) - 1] = 0;
  nextField(&p, '|'); pct = nextField(&p, '|'); nextField(&p, '|'); nextField(&p, '|');
  return p[0] == '1' || toNum(pct) > 0 ? S_READING : S_NEW;
}

// The lock screen shows the book's cover while a book is open: Lock looks for this file (and for cache/cover)
static void reading(Boolean on) {
  if (on) kWriteFile(BASE, BASE "/reading", "1", 1); else VFSFileDelete(vol, BASE "/reading");
}
static void request(const char *line) {
  VFSFileDelete(vol, BASE "/status");
  kWriteFile(BASE, BASE "/request", line, StrLen(line));
  waiting = TimGetSeconds();
  opening = !StrNCompare(line, "open", 4);
  noHelper = false;
  message[0] = 0;
}

// ------------------------------------------------------------------ the book
static UInt32 here(void) { return cstart[piece] + rstart[rpage]; }
static void savePos(void) {
  char path[48], s[32];
  StrPrintF(path, BASE "/pos/%s", bookKey);
  StrPrintF(s, "%lu %lu\n", here(), total);
  kWriteFile(BASE "/pos", path, s, StrLen(s));
  StrPrintF(s, "%s %lu %lu", bookKey, here(), total);
  kLog("reading.log", "page", s);   // where you are; the reading time is the time between these lines
}
static Boolean inHead;   // a heading's wrapped lines stay bold
static void startAt(const char *p) {
  while (p > body && p[-1] != '\n') p--;
  inHead = *p == 1;
}
// A picture is a line of its own: byte 3, the file's id, width and height ("\3868e87c3 370 231"). books.sh made the file
// (PALM/Reader/cache/i<id>) small and dithered; the line is as high as the picture and a little more.
#define PICGAP 12
static Boolean picInfo(const char *p, char *id, UInt16 idMax, Coord *w, Coord *h) {
  UInt16 n = 0;
  if (*p != 3) return false;
  p++;
  while (*p && *p != ' ' && *p != '\n' && n + 1 < idMax) id[n++] = *p++;
  id[n] = 0;
  while (*p == ' ') p++;
  *w = (Coord)toNum(p);
  while (*p >= '0' && *p <= '9') p++;
  while (*p == ' ') p++;
  *h = (Coord)toNum(p);
  return n > 0 && *w > 0 && *h > 0;
}
static void drawPicture(const char *p, Coord y) {   // the picture on the line at p, centred, with its top at y
  char id[12], path[40];
  Coord pw, ph;
  UInt32 got;
  char *d;
  BitmapType *bmp;
  UInt16 err;
  UInt8 depth, *bits;
  if (!picInfo(p, id, sizeof(id), &pw, &ph)) return;
  StrPrintF(path, BASE "/cache/i%s", id);
  if ((d = slurp(path, 100000)) == NULL) return;
  if (slurpGot < 10) { MemPtrFree(d); return; }   // a cut file (a cache that filled up): no header to read
  got = (UInt32)((UInt8)d[4] << 8 | (UInt8)d[5]);
  depth = (UInt8)d[8];
  if (got == (UInt32)pw && (UInt16)((UInt8)d[6] << 8 | (UInt8)d[7]) == ph && (depth == 1 || depth == 4) &&
      (bmp = BmpCreate3(pw, ph, 0, kDensityDouble, depth, false, 0, NULL, &err)) != NULL) {
    bits = (UInt8 *)BmpGetBits(bmp);
    if (bits) {
      UInt16 rowb = depth == 1 ? ((pw + 15) / 16) * 2 : ((pw + 3) / 4) * 2, rb2 = 0;
      BmpGetDimensions(bmp, NULL, NULL, &rb2);
      if (rb2 >= rowb && slurpGot >= 10 + (UInt32)rowb * ph) {   // only all the rows: a cut file is not drawn
        if (rb2 == rowb) MemMove(bits, d + 10, (UInt32)rowb * ph);
        else { UInt16 r; for (r = 0; r < ph; r++) MemMove(bits + (UInt32)r * rb2, d + 10 + (UInt32)r * rowb, rowb); }
        WinDrawBitmap(bmp, (W - pw) / 2, y + PICGAP / 2);
      }
    }
    BmpDelete(bmp);
  }
  MemPtrFree(d);
}
static Coord lineFont(const char *p) {   // sets the font for the line at p, returns its height
  if (*p == 3) {
    char id[12];
    Coord pw, ph;
    FntSetFont(rfFont(false));
    return picInfo(p, id, sizeof(id), &pw, &ph) ? ph + PICGAP : FntLineHeight();
  }
  if (p > body && p[-1] == '\n') inHead = false;
  if (*p == 1) inHead = true;
  FntSetFont(rfFont(inHead));
  return FntLineHeight() + (*p == 1 ? 8 : 0);
}
static const char *nextLine_(const char *p, UInt16 *len) {   // one wrapped line: its length, returns the next
  const char *s = *p == 1 ? p + 1 : p;
  if (*p == 3) { while (*s && *s != '\n') s++; *len = 0; return *s ? s + 1 : s; }   // a picture: the whole line
  UInt16 n = FntWordWrap(s, W - 24), k;
  if (!n) n = 1;
  for (k = n; k && (s[k - 1] == '\n' || s[k - 1] == ' '); k--) ;
  *len = k;
  s += n;
  while (*s == ' ') s++;
  return s;
}
// the system's dock has a reading bar with Books, Chapters and Aa (it leaves PALM/dockbar): no buttons of our own then
static Boolean dockBar(void) {
  FileRef f;
  if (VFSFileOpen(vol, "/PALM/dockbar", vfsModeRead, &f) != errNone) return false;
  VFSFileClose(f);
  return true;
}
static Coord foot = 46;   // the height kept free under the text

static void paginate(void) {
  const char *p = body;
  Coord y = KTITLE + 6;
  UInt16 len;
  rpages = 1; rstart[0] = 0;
  foot = dockBar() ? 8 : 46;
  startAt(body);
  while (*p && rpages < MAXPG) {
    Coord lh = lineFont(p);
    const char *q = nextLine_(p, &len);
    // a new page when the line no longer fits, and for a chapter's heading unless the page has barely begun
    if (y + lh > H - foot || (*p == 1 && y > H / 3)) { rstart[rpages++] = (UInt16)(p - body); y = KTITLE + 6; }
    y += lh;
    p = q;
  }
}
static void findMarks(void) {   // where KOReader's highlighted words are in this piece
  char *p = marksText;
  nr = 0;
  while (p && *p && nr < MAXR) {
    char *e = StrChr(p, '\n'), *at;
    if (e) *e = 0;
    if (*p && (at = StrStr(body, p)) != NULL) { ra[nr] = (UInt16)(at - body); rb[nr] = ra[nr] + StrLen(p); nr++; }
    if (!e) break;
    *e = '\n';
    p = e + 1;
  }
}
static Boolean loadPiece(UInt16 i) {
  char path[48];
  char *p;
  StrPrintF(path, BASE "/cache/c%u.txt", i + 1);
  if ((p = slurp(path, PIECE)) == NULL) return false;
  if (body) MemPtrFree(body);
  body = p; piece = i; rpage = 0;
  ksOpen(body, "Book", bookTitle);
  findMarks();
  paginate();
  return true;
}
static void goTo(UInt32 at) {   // the page holding offset at
  UInt16 i = 0, k;
  while (i + 1 < nc && cstart[i + 1] <= at) i++;
  if (!loadPiece(i)) return;
  for (k = 1; k < rpages && cstart[i] + rstart[k] <= at; k++) ;
  rpage = k - 1;
}
static Boolean openBook(void) {
  char *p, *line, *f;
  if (bookText) MemPtrFree(bookText);
  if (marksText) MemPtrFree(marksText);
  marksText = slurp(BASE "/marks", 30000);
  if ((bookText = slurp(BASE "/book", 30000)) == NULL) return false;
  p = bookText;
  line = nextField(&p, '\n');
  f = nextField(&line, '\t'); StrNCopy(bookKey, f, sizeof(bookKey) - 1); bookKey[sizeof(bookKey) - 1] = 0;
  f = nextField(&line, '\t'); StrNCopy(bookTitle, f, sizeof(bookTitle) - 1); bookTitle[sizeof(bookTitle) - 1] = 0;
  gStart = toNum(line);
  nc = nh = 0; total = 0;
  while (*p) {
    line = nextField(&p, '\n');
    f = nextField(&line, '\t');
    if (f[0] == 'c' && nc < MAXC) cstart[nc++] = toNum(line);
    else if (f[0] == 'h' && nh < MAXH) { f = nextField(&line, '\t'); heads[nh].at = toNum(f); heads[nh].title = line; nh++; }
    else if (f[0] == 'l') total = toNum(line);
  }
  if (!nc) return false;
  if (gStart >= total) gStart = 0;
  goTo(gStart);
  if (!body) return false;
  view = V_READ;
  reading(true);
  { char t[96]; StrPrintF(t, "%s %s", bookKey, bookTitle); kLog("reading.log", "open", t); }
  savePos();
  return true;
}
static void turn(Int16 d) {
  if (d > 0) {
    if (rpage + 1 < rpages) rpage++;
    else if (piece + 1 < nc) loadPiece(piece + 1);
    else return;
  } else {
    if (rpage) rpage--;
    else if (piece) { if (loadPiece(piece - 1)) rpage = rpages - 1; }
    else return;
  }
  ksn = 0;
  savePos();
  if (d > 0 && piece + 1 == nc && rpage + 1 == rpages) setDone(bookKey, true);   // the last page: finished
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

static void drawList(void) {
  Coord y = KTITLE + 4;
  UInt16 i, k, x, per = (H - 46 - y) / 44;
  KButton *bt;
  kTitle("Reader", NULL);
  bt = kAdd(B_VIEW, showName[show], W - 138, 4, 130, 26); kDrawButton(bt, boldFont);
  for (x = 0; x < 5; x++) WinDrawLine(W - 28 + x, 14 + x - 2, W - 20 - x, 14 + x - 2);
  if (showOpen) {   // the list of what can be shown, over the books
    kFill(W - 198, KTITLE, 190, NSHOW * 36 + 4, true);
    kFill(W - 196, KTITLE + 2, 186, NSHOW * 36, false);
    for (i = 0; i < NSHOW; i++) { bt = kAdd(B_VIEWS + i, showName[i], W - 194, KTITLE + 4 + i * 36, 182, 32); bt->inv = i == show; kDrawButton(bt, boldFont); }
    return;
  }
  for (nshown = 0, i = 0; i < nbooks; i++) if (show == S_ALL || statusOf(i) == show) shown[nshown++] = i;
  if (listPage * per >= nshown) listPage = 0;
  for (k = listPage * per; k < nshown && k < (listPage + 1) * per; k++) {
    char rec[220], sub[80], *p = rec, *pct, *title, *who;
    Boolean done;
    i = shown[k];
    done = statusOf(i) == S_DONE;
    StrNCopy(rec, books[i], sizeof(rec) - 1); rec[sizeof(rec) - 1] = 0;
    nextField(&p, '|'); pct = nextField(&p, '|'); title = nextField(&p, '|'); who = nextField(&p, '|');
    line(title, 10, y + 2, W - 58, boldFont);
    sub[0] = 0;
    if (done) StrCopy(sub, "Done");
    else {
      if (i == 0 && p[0] == '1') StrCopy(sub, "Continue");
      if (*pct) { if (sub[0]) StrCat(sub, ", "); StrCat(sub, pct); StrCat(sub, "%"); }
    }
    if (*who && StrLen(sub) + StrLen(who) < sizeof(sub) - 4) { if (sub[0]) StrCat(sub, " - "); StrCat(sub, who); }
    line(sub, 10, y + 21, W - 58, stdFont);
    kAdd(B_BOOK + i, "", 0, y, W - 46, 44);
    // the box to tick a book off, as in To Do
    kAdd(B_DONE + i, "", W - 46, y, 46, 44);
    kFrame(W - 36, y + 9, 24, 24, 2);
    if (done) { WinDrawLine(W - 31, y + 20, W - 26, y + 25); WinDrawLine(W - 31, y + 21, W - 26, y + 26); WinDrawLine(W - 26, y + 25, W - 17, y + 14); WinDrawLine(W - 26, y + 26, W - 17, y + 15); }
    rule(y + 42);
    y += 44;
  }
  if (noHelper) {
    kTextC("Needs the system update 0.42", W / 2, 130, boldFont);
    kTextC("System > Software, then restart", W / 2, 154, stdFont);
  } else if (!nbooks && !waiting) {
    kTextC("No books found.", W / 2, 130, boldFont);
    kTextC("TXT, HTML or EPUB in documents", W / 2, 154, stdFont);
  } else if (!nshown && !waiting) {
    kTextC(show == S_DONE ? "Nothing finished yet." : show == S_NEW ? "Nothing new." : "Nothing begun.", W / 2, 130, boldFont);
  }
  if (message[0] || (waiting && !noHelper)) line(message[0] ? message : "looking...", 10, H - 60, W - 20, boldFont);
  button(B_REFRESH, "Refresh", 8, H - 40, 92, false);
  if (nshown > per) { pager(B_LPREV, "<", W - 130, listPage > 0); pager(B_LNEXT, ">", W - 66, (listPage + 1) * per < nshown); }
}

static void drawRead(void) {
  const char *p = body + rstart[rpage], *end = rpage + 1 < rpages ? body + rstart[rpage + 1] : body + StrLen(body);
  Coord y = KTITLE + 6;
  char top[16];
  UInt16 len, i;
  StrPrintF(top, "%lu%%", total ? (here() * 100 + total / 2) / total : 0);
  kFill(0, 0, W, KTITLE, false);
  line(bookTitle, 10, 4, W - 80, largeBoldFont);
  kText(top, W - 8 - kTextW(top, boldFont), 9, boldFont, false);
  // how far you are: the rule under the title, thick up to here
  kFill(0, KTITLE - 1, W, 1, true);
  kFill(0, KTITLE - 4, total ? (Coord)(here() * W / total) : 0, 4, true);
  ksBegin();
  startAt(p);
  while (*p && p < end) {
    Coord lh = lineFont(p), ly;
    FontID f = rfFont(inHead);
    const char *s = *p == 1 ? p + 1 : p;
    UInt16 from, to;
    if (*p == 3) { drawPicture(p, y); p = nextLine_(p, &len); y += lh; continue; }
    p = nextLine_(p, &len);
    ly = y + (lh - FntLineHeight());
    ksLine(s, len, 12, ly, f);
    from = (UInt16)(s - body); to = from + len;
    for (i = 0; i < nr; i++) {   // underline what KOReader has highlighted
      UInt16 a = ra[i] > from ? ra[i] : from, b = rb[i] < to ? rb[i] : to;
      FontID old;
      Coord x, w, h;
      if (b <= a) continue;
      old = FntSetFont(f);
      x = 12 + FntCharsWidth(s, a - from); w = FntCharsWidth(body + a, b - a); h = FntCharHeight();
      FntSetFont(old);
      kFill(x, ly + h - 2, w, 2, true);
    }
    y += lh;
  }
  if (ksActive()) { ksBar(); return; }
  if (dockBar()) return;
  button(B_BACK, "Books", 8, H - 40, 70, false);
  if (nh) button(B_TOC, "Chapters", 84, H - 40, 108, false);
  button(B_SIZE, "Aa", 204, H - 40, 52, false);
  pager(B_PREV, "<", W - 130, rpage || piece);
  pager(B_NEXT, ">", W - 66, rpage + 1 < rpages || piece + 1 < nc);
}

static void drawToc(void) {
  Coord y = KTITLE + 4;
  UInt16 i, per = (H - 46 - y) / 30;
  kTitle("Chapters", "");
  if (tocPage * per >= nh) tocPage = 0;
  for (i = tocPage * per; i < nh && i < (tocPage + 1) * per; i++) {
    line(heads[i].title, 10, y + 6, W - 20, heads[i].at <= here() && (i + 1 >= nh || heads[i + 1].at > here()) ? boldFont : stdFont);
    kAdd(B_HEAD + i, "", 0, y, W, 30);
    rule(y + 28);
    y += 30;
  }
  button(B_BACK, "Back", 8, H - 40, 80, false);
  if (nh > per) { pager(B_LPREV, "<", W - 130, tocPage > 0); pager(B_LNEXT, ">", W - 66, (tocPage + 1) * per < nh); }
}

static void draw(void) {
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  if (view == V_READ) drawRead(); else if (view == V_TOC) drawToc(); else drawList();
}

// ------------------------------------------------------------------ actions
static void refresh(void) { request("list"); }
// Read later: Refresh also asks readlater.sh (PALM/ReadLater) to fetch the saved articles of the Wallabag account; they come as files
// in documents/ReadLater, so when it has new ones the list is read again.
#define RLBASE "/PALM/ReadLater"
static Boolean rlWait;
static UInt32 rlSince;
static void syncReadLater(void) {
  VFSDirCreate(vol, RLBASE);
  VFSFileDelete(vol, RLBASE "/status");
  kWriteFile(RLBASE, RLBASE "/request", "sync", 4);
  rlWait = true; rlSince = TimGetSeconds();
}
static void pollReadLater(void) {
  char st[64], *nl;
  if (!rlWait) return;
  readFile(RLBASE "/status", st, sizeof(st));
  if ((nl = StrChr(st, '\n')) != NULL) *nl = 0;
  if (!StrNCompare(st, "ok ", 3)) { rlWait = false; if (StrAToI(st + 3) > 0) refresh(); }
  else if (!StrCompare(st, "setup")) rlWait = false;
  else if (!StrCompare(st, "needpass")) { rlWait = false; StrCopy(message, "Accounts > Kaivou > Library passphrase"); if (view == V_LIST) draw(); }
  else if (!StrNCompare(st, "busy ", 5)) { StrNCopy(message, st + 5, sizeof(message) - 1); message[sizeof(message) - 1] = 0; if (view == V_LIST) draw(); }
  else if (!StrNCompare(st, "error: ", 7)) { rlWait = false; StrNCopy(message, st + 7, sizeof(message) - 1); message[sizeof(message) - 1] = 0; if (view == V_LIST) draw(); }
  else if (TimGetSeconds() - rlSince > 150) rlWait = false;
}
static void poll(void) {   // what has the helper answered?
  char st[64], *nl;
  FileRef f;
  pollReadLater();
  if (!waiting) return;
  readFile(BASE "/status", st, sizeof(st));
  if ((nl = StrChr(st, '\n')) != NULL) *nl = 0;
  if (!StrCompare(st, "ok list") && opening) return;
  if (!StrCompare(st, "ok list")) { waiting = 0; message[0] = 0; loadList(); if (view == V_LIST) draw(); return; }
  if (!StrCompare(st, "ok open")) {
    waiting = 0;
    message[0] = 0;
    if (!openBook()) { StrCopy(message, "Couldn't open it."); view = V_LIST; }
    draw();
    return;
  }
  if (!StrNCompare(st, "error: ", 7)) { waiting = 0; StrNCopy(message, st + 7, sizeof(message) - 1); view = V_LIST; draw(); return; }
  if (!StrNCompare(st, "busy ", 5)) { if (StrNCompare(message, st + 5, sizeof(message) - 1)) { StrNCopy(message, st + 5, sizeof(message) - 1); if (view == V_LIST) draw(); } return; }
  // nobody has taken the request: the helper comes with the system update
  if (!noHelper && TimGetSeconds() - waiting > 15 && VFSFileOpen(vol, BASE "/request", vfsModeRead, &f) == errNone) {
    VFSFileClose(f);
    noHelper = true;
    draw();
  }
}

static void tapped(KButton *b) {
  if (b->id >= B_DONE) { char key[16]; keyOf(b->id - B_DONE, key); setDone(key, !doneLine(key)); }
  else if (b->id == B_VIEW) showOpen = !showOpen;
  else if (b->id >= B_VIEWS && b->id < B_VIEWS + NSHOW) {
    char v = '0' + (b->id - B_VIEWS);
    show = b->id - B_VIEWS; showOpen = false; listPage = 0;
    kWriteFile(BASE, BASE "/view", &v, 1);
  }
  else if (b->id == B_REFRESH) { refresh(); syncReadLater(); }
  else if (b->id == B_BACK) {
    if (view == V_TOC) view = V_READ;
    else { view = V_LIST; reading(false); refresh(); }   // the order and the percent have changed
  }
  else if (b->id == B_PREV) turn(-1);
  else if (b->id == B_NEXT) turn(1);
  else if (b->id == B_SIZE) { UInt32 at = here(); rfNext(); kScreen(); goTo(at); savePos(); }
  else if (b->id == B_TOC) { view = V_TOC; tocPage = 0; }
  else if (b->id == B_LPREV) { if (view == V_TOC) { if (tocPage) tocPage--; } else if (listPage) listPage--; }
  else if (b->id == B_LNEXT) { if (view == V_TOC) tocPage++; else listPage++; }
  else if (b->id >= B_HEAD) { view = V_READ; goTo(heads[b->id - B_HEAD].at); savePos(); }
  else if (b->id >= B_BOOK) {
    char cmd[24] = "open ";
    const char *k = books[b->id - B_BOOK];   // the line starts with the book's key
    UInt16 n;
    for (n = 5; *k && *k != '|' && n < sizeof(cmd) - 1; k++) cmd[n++] = *k;
    cmd[n] = 0;
    request(cmd);
    StrCopy(message, "opening...");
  }
  draw();
}

// Look up leaves for Dict: started again, Reader opens this book where it was (as for Search, PALM/Reader/goto)
static void backToBook(void) {
  savePos();
  kWriteFile(BASE, BASE "/goto", bookKey, StrLen(bookKey));
}

static Boolean handler(EventType *e) {
  switch (e->eType) {
    case frmOpenEvent: FrmDrawForm(FrmGetActiveForm()); kScreen(); draw(); return true;
    case frmUpdateEvent: case winDisplayChangedEvent:
      if (view == V_READ) { UInt32 at = here(); kScreen(); goTo(at); }
      draw();
      return true;
    case penDownEvent: {
      KButton *b = kHit(e->screenX, e->screenY);
      if (b && b->id >= KS_ID && b->id < KS_ID + KS_N) { ksButton(b->id); draw(); return true; }
      if (b) { tapped(b); return true; }
      if (showOpen) { showOpen = false; draw(); return true; }   // a tap beside the list closes it
      if (view != V_READ) return false;
      if (ksPen(e->screenX, e->screenY, draw)) { if (ksSwipe) { turn(ksSwipe); ksSwipe = 0; } draw(); return true; }
      // a short tap on the page turns it: right for on, the left third for back
      if (!ksActive() && e->screenY > KTITLE && e->screenY < H - foot) { turn(e->screenX > W / 3 ? 1 : -1); draw(); return true; }
      return false; }
    default: return false;
  }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 err;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  rfLoad();
  ksAway = backToBook;
  { // with the Unicode plug-in installed the books are UTF-8 (Asian scripts, Cyrillic, emoji); books.sh follows the file PALM/Reader/utf8
    language_t *ul = LanguageInit(langUTF8);
    if (ul) { LanguageSelect(ul); kWriteFile(BASE, BASE "/utf8", "1", 1); }
    else VFSFileDelete(vol, BASE "/utf8");
  }
  view = V_LIST; waiting = 0; message[0] = 0; noHelper = false; listPage = 0;
  listText = bookText = marksText = body = NULL;
  loadList();
  { char v[4]; readFile(BASE "/done", doneKeys, sizeof(doneKeys)); readFile(BASE "/view", v, sizeof(v)); show = v[0] >= '0' && v[0] < '0' + NSHOW ? v[0] - '0' : S_ALL; showOpen = false; }
  { char k[16], line[24];   // Search asks for a book it found
    readFile(BASE "/goto", k, sizeof(k));
    VFSFileDelete(vol, BASE "/goto");
    if (k[0]) { StrPrintF(line, "open %s", k); request(line); } else refresh();
  }
  FrmGotoForm(MainForm);
  do {
    kGetEvent(&e, waiting ? SysTicksPerSecond() : evtWaitForever);
    if (e.eType == nilEvent) { poll(); continue; }
    if (kMenuOpen()) { if (SysHandleEvent(&e) || kMenu(&e)) continue; }
    else {
      // the dock's reading bar, or a real keyboard: Cmd + B Books, T Chapters, S text size
      if (e.eType == keyDownEvent && (e.data.keyDown.modifiers & commandKeyMask) && view != V_LIST &&
          (e.data.keyDown.chr == 'b' || e.data.keyDown.chr == 't' || e.data.keyDown.chr == 's')) {
        KButton k;
        MemSet(&k, sizeof(k), 0);
        if (e.data.keyDown.chr == 'b') { view = V_READ; k.id = B_BACK; }
        else if (e.data.keyDown.chr == 's') { view = V_READ; k.id = B_SIZE; }
        else if (view == V_TOC) k.id = B_BACK;
        else if (nh) k.id = B_TOC;
        if (k.id) tapped(&k);
        continue;
      }
      if (e.eType == keyDownEvent && view == V_READ && (e.data.keyDown.chr == vchrPageUp || e.data.keyDown.chr == vchrPageDown)) {
        turn(e.data.keyDown.chr == vchrPageUp ? -1 : 1);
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
  reading(false);
  if (body) MemPtrFree(body);
  if (listText) MemPtrFree(listText);
  if (bookText) MemPtrFree(bookText);
  if (marksText) MemPtrFree(marksText);
  if (ksKept) { MemPtrFree(ksKept); ksKept = NULL; }
  FrmCloseAllForms();
  return 0;
}
