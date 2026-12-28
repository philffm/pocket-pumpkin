// Reader: the TXT, HTML and EPUB books on this Kindle, read where they are (kindle-palmos). books.sh finds them and
// turns the open one into pieces: requests in PALM/Reader/request; it writes books, book, marks, cache/c<n>.txt and
// status. Your place is kept in PALM/Reader/pos/<key>; the books and KOReader's notes are never changed.
// The list comes as rows or as tiles with the books' covers (PALM/Reader/covers/<key>.kim, made by books.sh in the background).
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#include "../ksel.h"
#include "../readfont.h"
#include "language.h"   // from PumpkinOS libpumpkin: the Unicode plug-in (apps/Unicode), when it is installed

#define BASE "/PALM/Reader"
// The Aa sheet: size (readfont.h), line spacing, side margins, bold text. Saved as three characters in PALM/Reader/look.
static UInt8 rdLines = 1, rdMargin = 1, rdBold;
static Boolean aaUp;
static Boolean answerEdit(UInt16 id);
// Answer lines (byte 19 and the number of the line in its book): a block of three dotted rows you can write on. What is written is
// kept in PALM/Reader/answers/<book key>, one line "number<TAB>text" each; the book itself is never changed.
#define MAXID 200        // answer numbers 1..199
#define ANSMAX 120       // characters of one answer
#define MAXANSB 6        // answer blocks on one page
#define ANSROWS 3
static char *ansBuf;     // MAXID answers of ANSMAX bytes each
static UInt16 ansId[MAXANSB], nansb;
static char ansChip[20] = "Write", ansTitle[32] = "Your answer";   // the words of the open book's answer lines (a German book says Schreiben)
static Coord mgn(void) { return rdMargin == 0 ? 6 : rdMargin == 2 ? 32 : 12; }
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
enum { V_LIST, V_READ, V_TOC, V_GET };   // V_GET: free books (Project Gutenberg), searched and downloaded by books.sh
static UInt16 view;
#define B_GETBTN 5000   // Free books (in the list), B_FINDBTN: Search, B_GETROW + n: download the n-th found book
#define B_FINDBTN 5001
#define B_GETROW 5100
#define MAXFOUND 80
static char *foundText;               // PALM/Reader/found: "id|title|author" lines, cut in place
static char *foundAt[MAXFOUND];
static UInt16 nfound, getPage;
static char getQ[40];                 // the last words searched for
// Your own OPDS catalogues beside Project Gutenberg: chosen in the title's drop-down. PALM/Reader/catalogs holds
// "address|user|password" a line; books.sh writes the feed it was asked for into PALM/Reader/cat.
#define MAXCAT 4
#define DEPTH 6                       // folders you can go back through
#define B_CAT 5300                    // the drop-down; + 1 + n: its n-th row
static char *catText;                 // catalogs, cut in place
static char *catUrl[MAXCAT];
static char catName[MAXCAT + 3][28];  // Gutenberg, the hosts, then Add and Remove
static UInt16 ncat, catSel;           // 0: Project Gutenberg
static Boolean catUp;
static char feedAt[DEPTH][200];       // the folders opened, the last is on screen
static UInt16 depth;
static char nextUrl[200];
static Boolean canSearch;
enum { B_BACK = 1, B_PREV, B_NEXT, B_TOC, B_LPREV, B_LNEXT, B_REFRESH, B_SIZE, B_VIEW, B_VIEW2, B_JBACK, B_BOOK = 100, B_HEAD = 500, B_PICK = 1000, B_DONE = 2000, B_LINK = 3000, B_APP = 3100, B_ANS = 3400, B_TICK = 3200 };
// A link line (a manual's contents, index, "see also"): byte 5 and the text of the heading it goes to. A tap jumps there;
// the places you came from are kept (HIST), and Back returns to the last one.
#define HIST 8
#define MAXLK 24
static UInt32 histAt[HIST];
static UInt16 nhist;
static const char *linkAt[MAXLK];
static UInt16 nlink;
// More lines for the Markdown guide (books.lua md): 2 centred, 15 a centred big heading, 4 a letter bar, 7 an app button ("text<TAB>label<TAB>app"),
// 8 a chapter opener ("2. Home"), 11 a key row ("Cmd + Tab<TAB>what it does"), 14 a page break. A note (6) is a framed box.
#define MAXAPP 6
#define OPENH 124
#define BTNH 58
#define MAXTICK 12
static char *tickAt[MAXTICK];   // the first byte of a step line (16 open, 17 ticked): a tap flips it, in the text in memory
static UInt16 ntick;
static char appName[MAXAPP][32];
static UInt16 napp;
static Boolean oneLine(const char *p) { return *p == 18 || *p == 19 || *p == 4 || *p == 7 || *p == 8 || *p == 11 || *p == 14 || *p == 15; }
// Reading status, as for mail: what the list shows. Done is what you ticked, or read to the last page; the keys are
// kept in PALM/Reader/done, the books themselves are never touched.
enum { S_ALL, S_NEW, S_READING, S_DONE, NSHOW };
static const char *showName[NSHOW] = { "All", "New", "Reading", "Done" };
static const UInt16 showOrder[NSHOW] = { S_ALL, S_READING, S_NEW, S_DONE };   // as the menu lists them
// The menu at the top right: what to show, rows or tiles, how many tiles across an upright screen (a turned one has 5), the order. Kept in PALM/Reader/view as four
// characters: the show digit, L or T, 3 / 4, L / T / A (a file of one character is the show only).
enum { M_LIST, M_TILES };
enum { O_LAST, O_TITLE, O_AUTHOR };
static const UInt16 perChoice[2] = { 3, 4 };
static UInt16 show, shown[MAXB], nshown, style, tilesPer = 3, sortBy;
static Boolean menuUp;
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

static void loadFound(void) {
  char *p;
  if (foundText) MemPtrFree(foundText);
  foundText = slurp(BASE "/found", 20000);
  nfound = 0;
  for (p = foundText; p && *p && nfound < MAXFOUND; ) foundAt[nfound++] = nextField(&p, '\n');
}
static void hostName(const char *url, char *out) {
  const char *h = StrStr(url, "://");
  UInt16 n = 0;
  h = h ? h + 3 : url;
  while (h[n] && h[n] != '/' && n < 27) { out[n] = h[n]; n++; }
  out[n] = 0;
}
static void loadCats(void) {
  char *p;
  if (catText) MemPtrFree(catText);
  catText = slurp(BASE "/catalogs", 1200);
  ncat = 0;
  StrCopy(catName[0], "Gutenberg");
  for (p = catText; p && *p && ncat < MAXCAT; ) {
    char *l = nextField(&p, '\n');
    catUrl[ncat] = nextField(&l, '|');
    if (catUrl[ncat][0]) { hostName(catUrl[ncat], catName[ncat + 1]); ncat++; }
  }
  if (catSel > ncat) catSel = 0;
}
static Boolean fileThere(const char *path);
static void request(const char *line);
static void loadFeed(void) {   // the folders and books of PALM/Reader/cat: row n is its line n
  char *p, *nl;
  if (foundText) MemPtrFree(foundText);
  foundText = slurp(BASE "/cat", 40000);
  nfound = 0;
  for (p = foundText; p && *p && nfound < MAXFOUND; ) foundAt[nfound++] = nextField(&p, '\n');
  readFile(BASE "/cat.next", nextUrl, sizeof(nextUrl));
  if ((nl = StrChr(nextUrl, '\n')) != NULL) *nl = 0;
  canSearch = fileThere(BASE "/cat.search");
}
static void openFeed(const char *url) {
  char req[220];
  StrPrintF(req, "opds %s", url);
  getPage = 0; nfound = 0;
  request(req);
}
static void chooseCat(UInt16 n) {
  catSel = n; getPage = 0; depth = 0; nfound = 0; nextUrl[0] = 0; message[0] = 0;
  if (!n) { loadFound(); if (!nfound) request("find "); return; }
  StrNCopy(feedAt[0], catUrl[n - 1], sizeof(feedAt[0]) - 1);
  openFeed(feedAt[0]);
}
static void saveCats(const char *add, UInt16 drop) {   // the lines again, without the drop-th (1..), and add at the end
  char *old = slurp(BASE "/catalogs", 1200), *out = MemPtrNew(1700), *p;
  UInt16 n = 0, i = 0;
  if (!out) { if (old) MemPtrFree(old); return; }
  for (p = old; p && *p; ) {
    char *l = nextField(&p, '\n');
    if (!l[0]) continue;
    if (++i != drop) n += StrPrintF(out + n, "%s\n", l);
  }
  if (add) n += StrPrintF(out + n, "%s\n", add);
  kWriteFile(BASE, BASE "/catalogs", out, n);
  if (old) MemPtrFree(old);
  MemPtrFree(out);
}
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
  inHead = *p == 1 || *p == 5;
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
// A KIM1 file (books.sh, imgdither): "KIM1", width, height (16 bit), bits per pixel, a zero, then the rows of a Palm bitmap.
// The pictures in a book (cache/i<id>) and the covers of the tiles (covers/<key>.kim) are read and drawn by the same code.
typedef struct { char *d; Coord w, h; UInt8 depth; } Kim;
static Boolean kimRead(const char *path, Kim *k) {   // false when it is not there, or cut short (a cache that filled up)
  UInt16 rowb;
  k->d = slurp(path, 100000);
  if (!k->d) return false;
  k->w = (Coord)((UInt8)k->d[4] << 8 | (UInt8)k->d[5]);
  k->h = (Coord)((UInt8)k->d[6] << 8 | (UInt8)k->d[7]);
  k->depth = (UInt8)k->d[8];
  rowb = k->depth == 1 ? ((k->w + 15) / 16) * 2 : ((k->w + 3) / 4) * 2;
  if (slurpGot >= 10 && k->w > 0 && k->h > 0 && (k->depth == 1 || k->depth == 4) && slurpGot >= 10 + (UInt32)rowb * k->h) return true;
  MemPtrFree(k->d); k->d = NULL;
  return false;
}
static void kimDraw(const Kim *k, Coord x, Coord y) {
  UInt16 err, rowb = k->depth == 1 ? ((k->w + 15) / 16) * 2 : ((k->w + 3) / 4) * 2, rb2 = 0;
  UInt8 *bits;
  BitmapType *bmp = BmpCreate3(k->w, k->h, 0, kDensityDouble, k->depth, false, 0, NULL, &err);
  if (!bmp) return;
  bits = (UInt8 *)BmpGetBits(bmp);
  BmpGetDimensions(bmp, NULL, NULL, &rb2);
  if (bits && rb2 > 0) {   // the bitmap's rows are as long as its pixels need (370 wide, 4 bit: 185 bytes), the file's are padded to an even number (186): copy what fits
    UInt16 r, n = rb2 < rowb ? rb2 : rowb;
    if (rb2 == rowb) MemMove(bits, k->d + 10, (UInt32)rowb * k->h);
    else for (r = 0; r < k->h; r++) MemMove(bits + (UInt32)r * rb2, k->d + 10 + (UInt32)r * rowb, n);
    WinDrawBitmap(bmp, x, y);
  }
  BmpDelete(bmp);
}
static void drawPicture(const char *p, Coord y) {   // the picture on the line at p, centred, with its top at y
  char id[12], path[40];
  Coord pw, ph;
  Kim k;
  if (!picInfo(p, id, sizeof(id), &pw, &ph)) return;
  StrPrintF(path, BASE "/cache/i%s", id);
  if (!kimRead(path, &k)) return;
  if (k.w == pw && k.h == ph) kimDraw(&k, (W - pw) / 2, y + PICGAP / 2);
  MemPtrFree(k.d);
}
static Coord lineFont(const char *p) {   // sets the font for the line at p, returns its height
  if (*p == 3) {
    char id[12];
    Coord pw, ph;
    FntSetFont(rfFont(false));
    return picInfo(p, id, sizeof(id), &pw, &ph) ? ph + PICGAP : FntLineHeight();
  }
  if (*p == 14) return 0;
  if (*p == 18) return 14;
  if (*p == 19) { FntSetFont(rfFont(rdBold)); return ANSROWS * (FntLineHeight() + 10) + 8; }
  if (*p == 8) { FntSetFont(largeBoldFont); return OPENH; }
  if (*p == 7) { FntSetFont(boldFont); return BTNH; }
  if (*p == 4) { FntSetFont(boldFont); return 38; }
  if (*p == 11) { FntSetFont(boldFont); return 46; }
  if (*p == 15) { FntSetFont(largeBoldFont); return FntLineHeight() + 10; }
  if (p > body && p[-1] == '\n') inHead = false;
  if (*p == 1 || *p == 5) inHead = true;
  FntSetFont(rfFont(inHead || rdBold));
  return FntLineHeight() + (*p == 1 ? 8 : *p == 5 ? 6 : (rdLines == 0 ? -2 : rdLines == 2 ? 6 : 0));
}
static const char *nextLine_(const char *p, UInt16 *len) {   // one wrapped line: its length, returns the next
  const char *s = *p == 1 || *p == 2 || *p == 5 || *p == 6 || *p == 16 || *p == 17 ? p + 1 : p;
  if (*p == 3 || oneLine(p)) { while (*s && *s != '\n') s++; *len = 0; return *s ? s + 1 : s; }   // a picture: the whole line
  UInt16 n = FntWordWrap(s, *p == 16 || *p == 17 ? W - 2 * mgn() - 52 : W - 2 * mgn()), k;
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
    if (*p == 14) {   // a page break: what follows starts a page
      if (y > KTITLE + 6 && *q) { rstart[rpages++] = (UInt16)(q - body); y = KTITLE + 6; }
      p = q; continue;
    }
    // a new page when the line no longer fits, and for a chapter's heading unless the page has barely begun
    if (y + lh > H - foot || (*p == 1 && y > H / 3) || (*p == 8 && y > KTITLE + 6)) { rstart[rpages++] = (UInt16)(p - body); y = KTITLE + 6; }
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
static Boolean dialogText(const char *title, char *text, UInt16 max) {   // one small form with one field
  UInt16 prev, area = PINGetInputAreaState(), r;
  static char ttl[40];
  FormType *frm;
  FieldType *fld;
  MemHandle h;
  Boolean ok;
  StrNCopy(ttl, title, sizeof(ttl) - 1); ttl[sizeof(ttl) - 1] = 0;
  prev = WinSetCoordinateSystem(kCoordinatesStandard);
  frm = FrmInitForm(TextForm);
  FrmSetTitle(frm, ttl);
  fld = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, TextField));
  h = MemHandleNew(max + 1);
  StrCopy(MemHandleLock(h), text); MemHandleUnlock(h);
  FldSetTextHandle(fld, h);
  FrmSetFocus(frm, FrmGetObjectIndex(frm, TextField));
  r = FrmDoDialog(frm);
  ok = r == TextOK;
  if (ok) { char *t = FldGetTextPtr(fld); StrNCopy(text, t ? t : "", max); text[max] = 0; }
  FrmDeleteForm(frm);
  WinSetCoordinateSystem(prev);
  PINSetInputAreaState(area);
  return ok;
}
static void ansLoad(void) {   // the answers of the open book
  char path[48], *t, *line, *f;
  UInt16 id;
  if (!ansBuf && (ansBuf = MemPtrNew((UInt32)MAXID * ANSMAX)) == NULL) return;
  MemSet(ansBuf, (UInt32)MAXID * ANSMAX, 0);
  StrPrintF(path, BASE "/answers/%s", bookKey);
  if ((t = slurp(path, (UInt32)MAXID * (ANSMAX + 8))) == NULL) return;
  { char *p = t;
    while (*p) {
      line = nextField(&p, '\n');
      f = nextField(&line, '\t');
      id = (UInt16)StrAToI(f);
      if (id > 0 && id < MAXID) StrNCopy(ansBuf + (UInt32)id * ANSMAX, line, ANSMAX - 1);
    } }
  MemPtrFree(t);
}
static void ansSave(void) {
  char path[48], *out;
  UInt16 id;
  UInt32 n = 0;
  if (!ansBuf || (out = MemPtrNew((UInt32)MAXID * (ANSMAX + 8))) == NULL) return;
  for (id = 1; id < MAXID; id++) {
    const char *t = ansBuf + (UInt32)id * ANSMAX;
    if (*t) n += StrPrintF(out + n, "%u\t%s\n", id, t);
  }
  StrPrintF(path, BASE "/answers/%s", bookKey);
  kWriteFile(BASE "/answers", path, out, n);
  MemPtrFree(out);
}
static UInt32 quietUntil;   // ticks: a touch that was meant for the closing dialog's keyboard must not hit the page behind it
static Boolean answerEdit(UInt16 id) {   // asks for the answer and keeps it
  char t[ANSMAX];
  UInt16 i;
  Boolean ok;
  if (!ansBuf || id == 0 || id >= MAXID) return false;
  StrNCopy(t, ansBuf + (UInt32)id * ANSMAX, ANSMAX - 1); t[ANSMAX - 1] = 0;
  ok = dialogText(ansTitle, t, ANSMAX - 1);
  quietUntil = TimGetTicks() + SysTicksPerSecond() * 3 / 4;
  if (!ok) return false;
  for (i = 0; t[i]; i++) if (t[i] == '\n' || t[i] == '\t') t[i] = ' ';
  MemSet(ansBuf + (UInt32)id * ANSMAX, ANSMAX, 0);
  StrNCopy(ansBuf + (UInt32)id * ANSMAX, t, ANSMAX - 1);
  ansSave();
  return true;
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
  ansLoad();
  nc = nh = 0; total = 0; nhist = 0;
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

// ---- the books: rows, or tiles with covers
static const char *fieldAt(const char *rec, UInt16 n) {   // the n-th field of a line "key|percent|title|author|read"
  while (n-- && *rec) { while (*rec && *rec != '|') rec++; if (*rec) rec++; }
  return rec;
}
static Int16 fieldCmp(const char *a, const char *b) {   // for the order by title or author: no case, up to the next |
  for (;; a++, b++) {
    UInt8 x = *a == '|' ? 0 : (UInt8)*a, y = *b == '|' ? 0 : (UInt8)*b;
    if (x >= 'A' && x <= 'Z') x += 32;
    if (y >= 'A' && y <= 'Z') y += 32;
    if (x != y) return x < y ? -1 : 1;
    if (!x) return 0;
  }
}
static Int16 bookCmp(UInt16 i, UInt16 j) {   // an author that is missing comes last
  UInt16 f = sortBy == O_AUTHOR ? 3 : 2;
  const char *a = fieldAt(books[i], f), *b = fieldAt(books[j], f);
  if (sortBy == O_AUTHOR && (*a == '|' || !*a) != (*b == '|' || !*b)) return *a == '|' || !*a ? 1 : -1;
  return fieldCmp(a, b);
}
static void sortShown(void) {   // insertion sort: books with the same title or author stay in the order of the list
  UInt16 n;
  if (sortBy == O_LAST) return;
  for (n = 1; n < nshown; n++) {
    UInt16 v = shown[n], j = n;
    while (j && bookCmp(shown[j - 1], v) > 0) { shown[j] = shown[j - 1]; j--; }
    shown[j] = v;
  }
}
static const char *styleName(void) { return style == M_TILES ? "Tiles" : "List"; }
static Int16 contBook(void) {   // the book to continue: the newest one that was read and is not done, or -1
  UInt16 i;
  for (i = 0; i < nbooks; i++) if (fieldAt(books[i], 4)[0] == '1' && statusOf(i) != S_DONE) return i;
  return -1;
}
static UInt16 pctOf(UInt16 i) { return (UInt16)toNum(fieldAt(books[i], 1)); }
static void fieldCopy(UInt16 i, UInt16 n, char *out, UInt16 max) {
  const char *f = fieldAt(books[i], n);
  UInt16 k = 0;
  while (f[k] && f[k] != '|' && k + 1 < max) { out[k] = f[k]; k++; }
  out[k] = 0;
}

// the same round corners as the buttons
static void roundBox(Coord x, Coord y, Coord w, Coord h, Boolean fill) {
  if (fill) kRound(x / 2 + 1, y / 2 + 1, w / 2 - 2, h / 2 - 2, true);
  kRound(x / 2 + 1, y / 2 + 1, w / 2 - 2, h / 2 - 2, false);
}
static Coord fontH(FontID f) { FontID o = FntSetFont(f); Coord h = FntLineHeight(); FntSetFont(o); return h; }
// one line cut to w with "..." (the font is set; WinDrawTruncChars does not cut at this size)
static void drawFit(const char *s, UInt16 len, Coord x, Coord y, Coord w) {
  UInt16 c = len;
  Coord dots = FntCharsWidth("...", 3);
  if (FntCharsWidth(s, len) <= w) { WinDrawChars(s, len, x, y); return; }
  while (c > 1 && FntCharsWidth(s, c) + dots > w) c--;
  while (c > 1 && s[c - 1] == ' ') c--;
  WinDrawChars(s, c, x, y);
  WinDrawChars("...", 3, x + FntCharsWidth(s, c), y);
}
static void fitText(const char *s, Coord x, Coord y, Coord w, FontID f) {
  FontID old = FntSetFont(f);
  drawFit(s, StrLen(s), x, y, w);
  FntSetFont(old);
}
// text in lines of at most w, at most max lines (the last one cut short with ...); returns the lines drawn
static UInt16 wrapText(const char *s, Coord x, Coord y, Coord w, FontID f, UInt16 max) {
  FontID old = FntSetFont(f);
  Coord lh = FntLineHeight();
  UInt16 n, k, lines = 0;
  while (*s && lines < max) {
    n = FntWordWrap(s, w);
    if (!n) n = 1;
    for (k = n; k && (s[k - 1] == '\n' || s[k - 1] == ' '); k--) ;
    if (lines + 1 == max && s[n]) drawFit(s, StrLen(s), x, y, w); else WinDrawChars(s, k, x, y);
    s += n;
    while (*s == ' ') s++;
    y += lh; lines++;
  }
  FntSetFont(old);
  return lines;
}
static void segBar(Coord x, Coord y, Coord w, Coord h, UInt16 idBase, const char *const *names, UInt16 n, UInt16 sel) {   // one of n, chosen: black
  Coord sw = w / n, sx = x + sel * sw, ww = sel == n - 1 ? w - sel * sw : sw, rad = KRADIUS * 2, i;
  RectangleType rs;
  UInt16 prev;
  FontID old;
  kFill(x, y, w, h, false);
  if (sel == 0 || sel == n - 1) {   // the bar's round corner at the end it is at; the rest of the rounded rectangle is taken away again
    Coord rx = sel == 0 ? sx : sx - rad, rw = ww + rad;
    prev = WinSetCoordinateSystem(kCoordinatesStandard);
    RctSetRectangle(&rs, rx / 2 + 1, y / 2 + 1, rw / 2 - 2, h / 2 - 2);
    WinDrawRectangle(&rs, KRADIUS);
    WinSetCoordinateSystem(prev);
    kFill(sel == 0 ? sx + ww : sx - rad, y, rad, h, false);
  } else kFill(sx, y + 2, ww, h - 4, true);
  for (i = 1; i < n; i++) kFill(x + i * sw - 1, y + 2, 2, h - 4, true);
  old = FntSetFont(boldFont);
  for (i = 0; i < n; i++) {
    Coord cx = x + i * sw, cw = i == n - 1 ? w - i * sw : sw, tw = FntCharsWidth(names[i], StrLen(names[i])), ty = y + (h - FntCharHeight()) / 2;
    if (i == sel) WinDrawInvertedChars(names[i], StrLen(names[i]), cx + (cw - tw) / 2, ty);
    else WinDrawChars(names[i], StrLen(names[i]), cx + (cw - tw) / 2, ty);
    kAdd(idBase + i, "", cx, y, cw, h);
  }
  FntSetFont(old);
  roundBox(x, y, w, h, false);
}
static void drawMenu(void) {
  static const char *const showN[NSHOW] = { "All", "Reading", "New", "Done" };
  static const char *const styleN[2] = { "List", "Tiles" };
  static const char *const perN[2] = { "3", "4" };
  static const char *const sortN[3] = { "Last read", "Title", "Author" };
  Coord bw = W - 24, bx = W - 8 - bw, by = KTITLE + 4, bh = 4 * 66 + 16, y = by + 8, lh = fontH(boldFont), i, pi = 0;
  UInt16 sel;
  KButton keep[2];
  for (i = 0; i < NSHOW; i++) if (showOrder[i] == show) pi = i;
  sel = tilesPer == 4;
  // only the two buttons at the top stay in reach: a tap on the books below does nothing but close the menu
  keep[0] = *kFind(B_VIEW); keep[1] = *kFind(B_VIEW2);
  kClear(); kb[0] = keep[0]; kb[1] = keep[1]; nkb = 2;
  kFill(bx, by, bw, bh, false);
  roundBox(bx - 2, by - 2, bw + 4, bh + 4, false);
  roundBox(bx - 1, by - 1, bw + 2, bh + 2, false);
  kText("Show", bx + 12, y, boldFont, false);
  segBar(bx + 10, y + lh + 2, bw - 20, 38, B_PICK, showN, NSHOW, pi);
  y += 66;
  kText("View", bx + 12, y, boldFont, false);
  segBar(bx + 10, y + lh + 2, bw - 20, 38, B_PICK + 10, styleN, 2, style);
  y += 66;
  kText("Tiles across, upright", bx + 12, y, boldFont, false);
  segBar(bx + 10, y + lh + 2, bw - 20, 38, B_PICK + 20, perN, 2, sel);
  y += 66;
  kText("Sort", bx + 12, y, boldFont, false);
  segBar(bx + 10, y + lh + 2, bw - 20, 38, B_PICK + 30, sortN, 3, sortBy);
}

static char missing[20][16];   // the tiles on the page that have no cover yet, and none is on the way
static UInt16 nmissing;
static UInt32 coverLeft, lastTouch;   // covers books.sh still has to make; when the screen was last touched
static Boolean coverDue;
static Boolean fileThere(const char *path) {
  FileRef f;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return false;
  VFSFileClose(f);
  return true;
}
static void coverNote(void) {   // books.sh writes in PALM/Reader/coverbatch how many covers it still has to make
  char st[24];
  readFile(BASE "/coverbatch", st, sizeof(st));
  coverLeft = toNum(st);
}

// A cover (or, with none, the title in bold) in a frame, centred at cx; the frame's top is at y. Returns the frame's width.
#define TCW 64    // the biggest cover books.sh makes (CW, CH there), with the frame 4 more
#define TCH 96
static Coord drawCover(UInt16 i, Coord cx, Coord y) {
  char key[16], path[40], title[80];
  Kim k;
  Coord fw, fh = TCH + 4;
  keyOf(i, key);
  StrPrintF(path, BASE "/covers/%s.kim", key);
  if (kimRead(path, &k)) {
    fw = k.w + 4; fh = k.h + 4;
    y += (TCH + 4 - fh) / 2;
    kFrame(cx - fw / 2, y, fw, fh, 2);
    kimDraw(&k, cx - fw / 2 + 2, y + 2);
    MemPtrFree(k.d);
    return fw;
  }
  StrPrintF(path, BASE "/covers/%s.no", key);
  if (!fileThere(path) && nmissing < 20) StrCopy(missing[nmissing++], key);
  fw = TCW + 4;
  kFrame(cx - fw / 2, y, fw, fh, 2);
  fieldCopy(i, 2, title, sizeof(title));
  {   // the title where the cover would be (std, not bold: the frame is narrow), in the middle, as many lines as fit
    FontID old = FntSetFont(stdFont);
    Coord lh = FntLineHeight(), room = fw - 10;
    UInt16 lines = 0, n, most = (fh - 8) / lh;
    const char *t = title;
    while (*t && lines < most) { n = FntWordWrap(t, room); if (!n) n = 1; t += n; while (*t == ' ') t++; lines++; }
    FntSetFont(old);
    wrapText(title, cx - fw / 2 + 5, y + (fh - lines * lh) / 2, room, stdFont, most);
  }
  return fw;
}
static void drawMark(UInt16 i, Coord x, Coord y, Coord w) {   // under a cover: NEW, how far, or Done
  UInt16 st = statusOf(i);
  if (st == S_NEW) kText("NEW", x, y, boldFont, false);
  else if (st == S_DONE) {
    WinDrawLine(x + 1, y + 9, x + 5, y + 13); WinDrawLine(x + 1, y + 10, x + 5, y + 14);
    WinDrawLine(x + 5, y + 13, x + 13, y + 3); WinDrawLine(x + 5, y + 14, x + 13, y + 4);
    kText("Done", x + 18, y, boldFont, false);
  } else {
    UInt16 pc = pctOf(i);
    if (pc > 100) pc = 100;
    kFrame(x, y + 4, w, 11, 2);
    kFill(x + 2, y + 6, (Coord)((w - 4) * pc / 100), 7, true);
  }
}
#define TGAP 6
#define MARKH 16
static Coord tileRowH(void) {   // a row of tiles: the cover, the mark, the title in two lines
  return TCH + 4 + 4 + MARKH + 2 * fontH(boldFont) + 4 + TGAP;
}
static void drawTiles(void) {
  Coord cardH = TCH + 4 + 20, y = KTITLE + 8, rowH = tileRowH(), area = H - 48;
  Int16 card = (show == S_ALL || show == S_READING) ? contBook() : -1;   // not in the grid; shown on the first page
  UInt16 cols = W * 4 > H * 5 ? 5 : tilesPer, rows,   // clearly wider than tall: turned (upright with the dock is about square)
     per1, perN, n, first, k, pages = 1, col = 0;
  Coord cw = (W - 28) / cols, fit = (area - y + TGAP) / rowH, under = (area - (y + cardH + 10) + TGAP) / rowH;
  rows = fit > 1 ? fit : 1;
  if (card >= 0 && under < 1) card = -1;   // a turned screen: no room for the card and a row, so the book is a tile
  per1 = perN = cols * rows;
  if (card >= 0) per1 = cols * under;   // the first page holds the rows that fit under the card
  nmissing = 0;
  // the books in the order chosen, without the one on the card
  for (nshown = 0, n = 0; n < nbooks; n++) if ((show == S_ALL || statusOf(n) == show) && (Int16)n != card) shown[nshown++] = n;
  sortShown();
  if (nshown > per1) pages += (nshown - per1 + perN - 1) / perN;
  if (listPage >= pages) listPage = 0;
  if (card >= 0 && listPage == 0) {   // the book to go on with: its cover, title, author, how far, and a button that opens it
    char t[80], a[64], pc[12];
    Coord tx = 14 + 10 + TCW + 4 + 14, tw = W - 14 - 10 - tx, by = y + cardH - 10 - 32, lh = fontH(boldFont), n2;
    KButton *bt;
    roundBox(14, y, W - 28, cardH, false);
    drawCover(card, 14 + 10 + (TCW + 4) / 2, y + 10);
    fieldCopy(card, 2, t, sizeof(t)); fieldCopy(card, 3, a, sizeof(a));
    n2 = wrapText(t, tx, y + 8, tw, boldFont, 2);
    if (a[0]) fitText(a, tx, y + 8 + n2 * lh + 1, tw, stdFont);
    if (fieldAt(books[card], 1)[0] != '|') {
      Coord pw;
      StrPrintF(pc, "%u %%", pctOf(card));
      pw = kTextW(pc, boldFont) + 8;
      kText(pc, tx, by - 22, boldFont, false);
      drawMark(card, tx + pw, by - 22, tw - pw);
    }
    bt = kAdd(B_BOOK + card, "Continue", tx, by, tw, 32); bt->inv = true; kDrawButton(bt, boldFont);
    y += cardH + 10;
  }
  first = listPage == 0 ? 0 : per1 + (listPage - 1) * perN;
  n = listPage == 0 ? per1 : perN;
  for (k = first; k < nshown && k < first + n; k++) {
    UInt16 i = shown[k];
    Coord cx = 14 + col * cw + cw / 2, fw, ty;
    char t[80];
    fw = drawCover(i, cx, y);
    drawMark(i, cx - fw / 2, y + TCH + 4 + 4, fw);
    ty = y + TCH + 4 + 4 + MARKH;
    {
      Coord tw = 14 + (col + 1) * cw - (cx - fw / 2) - 2;
      fieldCopy(i, 2, t, sizeof(t));
      wrapText(t, cx - fw / 2, ty + 2, tw, boldFont, 2);
    }
    kAdd(B_BOOK + i, "", 14 + col * cw, y, cw, rowH - TGAP);
    if (++col == cols) { col = 0; y += rowH; }
  }
  if (noHelper) {
    kTextC("The Kindle helper did not answer.", W / 2, 130, boldFont);
    kTextC("System > About this device > Reboot OS", W / 2, 154, stdFont);
  } else if (!nbooks && !waiting) {
    kTextC("No books found.", W / 2, 130, boldFont);
    kTextC("TXT, HTML or EPUB in documents", W / 2, 154, stdFont);
  } else if (!nshown && card < 0 && !waiting) {
    kTextC(show == S_DONE ? "Nothing finished yet." : show == S_NEW ? "Nothing new." : "Nothing begun.", W / 2, 130, boldFont);
  }
  if (message[0] || (waiting && !noHelper)) line(message[0] ? message : "looking...", 10, H - 60, W - 20, boldFont);
  button(B_REFRESH, "Refresh", 8, H - 40, 92, false);
  button(B_GETBTN, "Free books", 112, H - 40, 104, false);
  if (pages > 1) {
    char pg[16];
    StrPrintF(pg, "%u / %u", listPage + 1, pages);
    kTextC(pg, W / 2 - 20, H - 32, boldFont);
    pager(B_LPREV, "<", W - 130, listPage > 0); pager(B_LNEXT, ">", W - 66, listPage + 1 < pages);
  }
  if (nmissing) coverNote();
}

static void drawList(void) {
  Coord y = KTITLE + 4;
  UInt16 i, k, x, per = (H - 46 - y) / 44;
  KButton *bt;
  kTitle("Reader", NULL);
  bt = kAdd(B_VIEW2, styleName(), W - 78, 4, 70, 26); bt->inv = style == M_TILES; kDrawButton(bt, boldFont);
  bt = kAdd(B_VIEW, showName[show], W - 218, 4, 132, 26); kDrawButton(bt, boldFont);
  for (x = 0; x < 5; x++) WinDrawLine(W - 108 + x, 14 + x - 2, W - 100 - x, 14 + x - 2);
  if (style == M_TILES) { drawTiles(); if (menuUp) drawMenu(); return; }
  for (nshown = 0, i = 0; i < nbooks; i++) if (show == S_ALL || statusOf(i) == show) shown[nshown++] = i;
  sortShown();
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
    kTextC("The Kindle helper did not answer.", W / 2, 130, boldFont);
    kTextC("System > About this device > Reboot OS", W / 2, 154, stdFont);
  } else if (!nbooks && !waiting) {
    kTextC("No books found.", W / 2, 130, boldFont);
    kTextC("TXT, HTML or EPUB in documents", W / 2, 154, stdFont);
  } else if (!nshown && !waiting) {
    kTextC(show == S_DONE ? "Nothing finished yet." : show == S_NEW ? "Nothing new." : "Nothing begun.", W / 2, 130, boldFont);
  }
  if (message[0] || (waiting && !noHelper)) line(message[0] ? message : "looking...", 10, H - 60, W - 20, boldFont);
  button(B_REFRESH, "Refresh", 8, H - 40, 92, false);
  button(B_GETBTN, "Free books", 112, H - 40, 104, false);
  if (nshown > per) { pager(B_LPREV, "<", W - 130, listPage > 0); pager(B_LNEXT, ">", W - 66, (listPage + 1) * per < nshown); }
  if (menuUp) drawMenu();
}

static Boolean linkOn, noteOn, centerOn;   // the lines being drawn belong to a link line
static UInt16 linkHead(const char *lab) {   // the chapter-list entry a link line goes to: its text equals the heading's (up to 59 characters), or nh
  UInt16 n = 0, j;
  while (lab[n] && lab[n] != '\n' && lab[n] != '\t' && n < 59) n++;
  if (lab[n] == '\t') { lab += n + 1; n = 0; while (lab[n] && lab[n] != '\n' && n < 59) n++; }   // "label<TAB>heading": the heading is after the tab
  if (!n) return nh;
  for (j = 0; j < nh; j++) if (!StrNCompare(heads[j].title, lab, n) && (heads[j].title[n] == 0 || heads[j].title[n] == '\n' || n == 59)) return j;
  return nh;
}
static Boolean linkRef(const char *lab) { return linkHead(lab) < nh; }
static void jumpTo(UInt16 j) {   // follow a link: remember where you were, go to the heading
  if (nhist == HIST) { MemMove(histAt, histAt + 1, (HIST - 1) * sizeof(UInt32)); nhist--; }
  histAt[nhist++] = here();
  goTo(heads[j].at);
  savePos();
}
static void jumpBack(void) { if (nhist) { goTo(histAt[--nhist]); savePos(); } }
static void splitTab(const char *s, char *a, UInt16 am, char *b, UInt16 bm, char *c, UInt16 cm) {   // "a<TAB>b<TAB>c" up to the end of the line
  char *to[3] = { a, b, c };
  UInt16 mx[3] = { am, bm, cm }, f = 0, n = 0;
  a[0] = b[0] = c[0] = 0;
  while (*s && *s != '\n') {
    if (*s == '\t') { to[f][n] = 0; if (f < 2) f++; n = 0; }
    else if (n + 1 < mx[f]) to[f][n++] = *s;
    s++;
  }
  to[f][n] = 0;
}
static void drawOpener(const char *s, Coord y) {   // "2. Home and the dock": a big number in a frame, CHAPTER, the title
  char num[8], t[80];
  UInt16 n = 0, k = 0;
  while (*s >= '0' && *s <= '9' && n < 3) num[n++] = *s++;
  num[n] = 0;
  if (*s == '.') s++;
  while (*s == ' ') s++;
  while (*s && *s != '\n' && k < sizeof(t) - 1) t[k++] = *s++;
  t[k] = 0;
  kFrame(12, y + 6, 84, 84, 5);
  kDigits(num, 54, y + 22, n > 1 ? 20 : 30, 52, 7);
  kText("CHAPTER", 112, y + 10, stdFont, false);
  wrapText(t, 112, y + 30, W - 124, largeBoldFont, 2);
  kFill(12, y + OPENH - 14, W - 24, 6, true);
  kFill(12, y + OPENH - 5, W - 24, 1, true);
}
static void drawKeys(const char *s, Coord y) {   // key caps, then what they do
  char keys[64], what[96], none[2];
  Coord x = 12, tx;
  const char *p;
  splitTab(s, keys, sizeof(keys), what, sizeof(what), none, sizeof(none));
  p = keys;
  while (*p) {
    char cap[16];
    UInt16 n = 0;
    Coord w;
    while (*p && !(p[0] == ' ' && p[1] == '+' && p[2] == ' ') && n < 15) cap[n++] = *p++;
    cap[n] = 0;
    w = kTextW(cap, boldFont) + 16;
    kFrame(x, y + 6, w, 32, 2);
    kText(cap, x + 8, y + 12, boldFont, false);
    x += w;
    if (p[0] == ' ' && p[1] == '+' && p[2] == ' ') { kText("+", x + 4, y + 12, boldFont, false); x += 20; p += 3; }
  }
  tx = x + 10 > W * 11 / 24 ? x + 10 : W * 11 / 24;
  fitText(what, tx, y + 12, W - 10 - tx, stdFont);
  rule(y + 43);
}
static void drawLetter(const char *s, Coord y) {
  char t[4] = { s[0], 0, 0, 0 };
  kFill(12, y + 4, 34, 30, true);
  kText(t, 12 + (34 - kTextW(t, boldFont)) / 2, y + 9, boldFont, true);
  kFill(52, y + 18, W - 64, 1, true);
}
static void drawAppButton(const char *s, Coord y) {   // "Want to see it?" and a black button that opens the app
  char before[80], label[40], name[32];
  KButton *bt;
  Coord bw;
  splitTab(s, before, sizeof(before), label, sizeof(label), name, sizeof(name));
  roundBox(10, y + 4, W - 20, BTNH - 8, false);
  if (!StrNCompare(label, "Open ", 5)) StrCopy(label, label + 5);   // the button says where it goes ("Settings ↗"), not what it does
  bw = kTextW(label, boldFont) + 44 + 20;   // + the arrow
  if (!before[0]) bw = W - 44;
  if (before[0]) fitText(before, 22, y + 17, W - 44 - bw - 8, boldFont);
  if (napp < MAXAPP) {
    Coord bx = W - 22 - bw, by = y + 11, bh = BTNH - 22, tw = kTextW(label, boldFont), ax, ay, i;
    StrNCopy(appName[napp], name, sizeof(appName[0]) - 1); appName[napp][sizeof(appName[0]) - 1] = 0;
    bt = kAdd(B_APP + napp, "", bx, by, bw, bh); bt->inv = true; kDrawButton(bt, boldFont);
    ax = bx + (bw - (tw + 20)) / 2;   // label and arrow, together centered
    kText(label, ax, by + (bh - 14) / 2, boldFont, true);
    ax += tw + 6; ay = by + (bh - 14) / 2;   // the arrow ↗, 14 x 14: a diagonal and the corner it points to, in white on the black button
    for (i = 0; i < 12; i++) kFill(ax + i, ay + 12 - i, 2, 2, false);
    kFill(ax + 4, ay, 10, 2, false);
    kFill(ax + 12, ay, 2, 10, false);
    napp++;
  }
}
enum { B_AA = 3300 };   // +0 smaller, +1 larger, +2..4 lines, +5..7 margins, +8..9 bold, +10 done
static const UInt8 aaSizes[4] = { 3, 0, 1, 2 };   // rfSize from the smallest to the largest
static const char *aaSizeName[4] = { "Small", "Normal", "Large", "Larger" };
static UInt16 aaSizeAt(void) { UInt16 i; for (i = 0; i < 4; i++) if (aaSizes[i] == rfSize) return i; return 1; }
static void aaSave(void) { char t[4]; t[0] = (char)('0' + rdLines); t[1] = (char)('0' + rdMargin); t[2] = (char)('0' + rdBold); kWriteFile(BASE, BASE "/look", t, 3); }
static void aaChips(const char *label, const char **names, UInt16 n, UInt16 sel, UInt16 id, Coord x, Coord y, Coord w) {
  Coord lw = 96, cw = (w - lw - 12 - 6 * (n - 1)) / n;
  UInt16 i;
  kText(label, x + 12, y + 12, boldFont, false);
  for (i = 0; i < n; i++) { KButton *bt = kAdd(id + i, names[i], x + lw + i * (cw + 6), y, cw, 38); bt->on = i == sel; kDrawButton(bt, boldFont); }
}
static void drawAa(void) {   // the sheet over the page: what the text looks like, one row each
  static const char *lines[3] = { "Tight", "Normal", "Loose" }, *margins[3] = { "Narrow", "Normal", "Wide" }, *bold[2] = { "Off", "On" };
  Coord h = 292, x = 8, w = W - 16, y0 = H - foot - h, ry = y0 + 58, lw = 96, cw;
  KButton *bt;
  kFill(x, y0, w, h, false);
  kFrame(x, y0, w, h, 3);
  kText("Reading", x + 12, y0 + 12, largeBoldFont, false);
  bt = kAdd(B_AA + 10, "Done", x + w - 98, y0 + 8, 86, 38); bt->inv = true; kDrawButton(bt, boldFont);
  kText("Size", x + 12, ry + 12, boldFont, false);
  cw = 66;
  bt = kAdd(B_AA, "A-", x + lw, ry, cw, 38); kDrawButton(bt, boldFont);
  bt = kAdd(B_AA + 1, "A+", x + w - 12 - cw, ry, cw, 38); kDrawButton(bt, boldFont);
  kTextC(aaSizeName[aaSizeAt()], x + lw + cw + (w - lw - 12 - 2 * cw - cw) / 2 + cw / 2 + 4, ry + 12, boldFont);
  ry += 56; aaChips("Lines", lines, 3, rdLines, B_AA + 2, x, ry, w);
  ry += 56; aaChips("Margins", margins, 3, rdMargin, B_AA + 5, x, ry, w);
  ry += 56; aaChips("Bold", bold, 2, rdBold, B_AA + 8, x, ry, w);
}
static UInt16 ansNo(const char *p) { UInt16 n = (UInt16)StrAToI(p + 1); return n > 0 && n < MAXID ? n : 0; }
static void ansWords(const char *p) {   // "\19" number [TAB chip TAB title]
  const char *q = p + 1;
  UInt16 k;
  while (*q && *q != '\t' && *q != '\n') q++;
  if (*q != '\t') return;
  q++;
  for (k = 0; *q && *q != '\t' && *q != '\n' && k < sizeof(ansChip) - 1; k++) ansChip[k] = *q++;
  ansChip[k] = 0;
  while (*q && *q != '\t' && *q != '\n') q++;
  if (*q == '\t') { q++; for (k = 0; *q && *q != '\n' && k < sizeof(ansTitle) - 1; k++) ansTitle[k] = *q++; if (k) ansTitle[k] = 0; }
}
static void drawAnswer(const char *p, Coord y) {
  UInt16 id = ansNo(p), r, rowH, n, cw;
  const char *t = id && ansBuf ? ansBuf + (UInt32)id * ANSMAX : "";
  Boolean empty = !*t;
  Coord w, x;
  ansWords(p);
  cw = kTextW(ansChip, boldFont) + 28;
  w = W - 2 * mgn() - (empty ? cw + 8 : 0);
  FntSetFont(rfFont(rdBold));
  rowH = FntLineHeight() + 10;
  for (r = 0; r < ANSROWS; r++) {
    Coord by = y + (r + 1) * rowH - 2;
    for (x = mgn(); x < W - mgn(); x += 6) kFill(x, by, 2, 2, true);
  }
  for (r = 0; r < ANSROWS && *t; r++) {
    n = FntWordWrap(t, w);
    if (!n) n = StrLen(t);
    { char ln[ANSMAX + 2]; UInt16 k = n < ANSMAX ? n : ANSMAX; MemMove(ln, t, k); while (k && (ln[k - 1] == ' ' || ln[k - 1] == '\n')) k--; ln[k] = 0;
      kText(ln, mgn(), y + r * rowH + 4, rfFont(rdBold), false); }
    t += n;
    while (*t == ' ') t++;
  }
  if (empty) { Coord cx = W - mgn() - cw; roundBox(cx, y + 4, cw, 30, false); kTextC(ansChip, cx + cw / 2, y + 10, boldFont); }
  if (id && nansb < MAXANSB) {
    KButton *bt = kAdd(B_ANS + nansb, "", mgn(), y, W - 2 * mgn(), ANSROWS * rowH);
    (void)bt;
    ansId[nansb++] = id;
  }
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
  nlink = 0; napp = 0; ntick = 0; nansb = 0; linkOn = noteOn = centerOn = false;
  while (*p && p < end) {
    Coord lh = lineFont(p), ly;
    FontID f = rfFont(inHead || rdBold);
    const char *s = *p == 1 || *p == 2 || *p == 5 || *p == 6 || *p == 16 || *p == 17 ? p + 1 : p;
    Boolean isLink = *p == 5 || (p > body && p[-1] != '\n' && inHead && linkOn);
    UInt16 from, to;
    Boolean first;
    if (*p == 3) { drawPicture(p, y); p = nextLine_(p, &len); y += lh; continue; }
    if (*p == 14) { p = nextLine_(p, &len); continue; }
    if (oneLine(p)) {
      if (*p == 8) drawOpener(p + 1, y);
      else if (*p == 4) drawLetter(p + 1, y);
      else if (*p == 7) drawAppButton(p + 1, y);
      else if (*p == 11) drawKeys(p + 1, y);
      else if (*p == 19) drawAnswer(p, y);
      else if (*p == 15) { char t[80]; UInt16 k = 0; const char *q = p + 1; while (*q && *q != '\n' && k < 79) t[k++] = *q++; t[k] = 0; kTextC(t, W / 2, y + 4, largeBoldFont); }
      p = nextLine_(p, &len); y += lh; continue;
    }
    if (*p == 2) centerOn = true; else if (p > body && p[-1] == '\n') centerOn = false;
    if (*p == 5) linkOn = true; else if (*p == 1 || (p > body && p[-1] == '\n')) linkOn = false;
    isLink = linkOn;
    if (*p == 6) noteOn = true; else if (*p == 1 || *p == 5 || (p > body && p[-1] == '\n')) noteOn = false;
    first = *p == 6;
    if ((*p == 16 || *p == 17) && ntick < MAXTICK) {   // a step: a box at the right edge, ticked or not
      Boolean on = *p == 17;
      kFrame(W - 52, y + (lh - 28) / 2, 28, 28, 3);
      if (on) { Coord by = y + (lh - 28) / 2; WinDrawLine(W - 46, by + 14, W - 40, by + 21); WinDrawLine(W - 46, by + 15, W - 40, by + 22); WinDrawLine(W - 40, by + 21, W - 29, by + 6); WinDrawLine(W - 40, by + 22, W - 29, by + 7); }
      tickAt[ntick] = (char *)p;
      kAdd(B_TICK + ntick, "", 0, y, W, lh);
      ntick++;
    }
    p = nextLine_(p, &len);
    { UInt16 k; for (k = 0; k < len; k++) if (s[k] == '\t') { len = k; break; } }   // a link's label ends at the tab
    if (noteOn) {   // a note (TIP, NOTE, CAUTION): a box, a thick bar at the left edge
      Boolean last = !*p || p[-1] == '\n';   // the paragraph ends where a new line of the text begins
      kFill(3, y, 7, lh, true); kFill(W - 4, y, 1, lh, true);
      if (first) kFill(3, y, W - 6, 1, true);
      if (last) kFill(3, y + lh - 1, W - 6, 1, true);
    }
    ly = y + (lh - FntLineHeight());
    ksLine(s, len, centerOn ? (W - FntCharsWidth(s, len)) / 2 : (noteOn ? mgn() + 6 : mgn()), ly, f);
    if (isLink && nlink < MAXLK) {   // underlined, a small arrow at the right edge, and the whole line is the tap target
      const char *lab = s;
      while (lab > body && lab[-1] != '\n') lab--;
      lab = *lab == 5 ? lab + 1 : lab;
      if (!linkRef(lab)) lab = linkRef(s) ? s : lab;
      linkAt[nlink] = lab;
      { Coord x = mgn() + FntCharsWidth(s, len) + 8; for (; x < W - 34; x += 6) kFill(x, ly + FntLineHeight() - 6, 2, 2, true); }
      kText(">", W - 16, ly, boldFont, false);
      kAdd(B_LINK + nlink, "", 0, y, W, lh);
      nlink++;
    }
    from = (UInt16)(s - body); to = from + len;
    for (i = 0; i < nr; i++) {   // underline what KOReader has highlighted
      UInt16 a = ra[i] > from ? ra[i] : from, b = rb[i] < to ? rb[i] : to;
      FontID old;
      Coord x, w, h;
      if (b <= a) continue;
      old = FntSetFont(f);
      x = mgn() + FntCharsWidth(s, a - from); w = FntCharsWidth(body + a, b - a); h = FntCharHeight();
      FntSetFont(old);
      kFill(x, ly + h - 2, w, 2, true);
    }
    y += lh;
  }
  if (aaUp && !ksActive()) { kClear(); drawAa(); }
  if (ksActive()) { ksBar(); return; }
  if (dockBar()) { if (nhist) button(B_JBACK, "Back", 8, H - 40, 70, false); return; }   // with the dock's bar, a chip of our own only while you have jumped
  if (nhist) button(B_JBACK, "Back", 8, H - 40, 70, false); else button(B_BACK, "Books", 8, H - 40, 70, false);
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

static void drawGet(void) {
  Coord y = KTITLE + 4;
  UInt16 k, per = (H - 46 - y - 44 - 20) / 44, pages;
  Boolean search = !catSel || canSearch;
  kTitle("Free books", NULL);
  kViewButton(B_CAT, catName[catSel]);
  if (search) button(B_FINDBTN, "Search", 8, y, 92, false);
  line(!catSel ? (getQ[0] ? getQ : "Project Gutenberg: the most read") : !StrNCompare(catUrl[catSel - 1], "http://", 7) ? "Not encrypted (no https)" : depth ? "Your catalogue: a folder" : "Your catalogue", search ? 108 : 10, y + 7, W - (search ? 118 : 20), stdFont);
  y += 44;
  pages = nfound ? (nfound + per - 1) / per : 1;
  if (getPage >= pages) getPage = 0;
  for (k = getPage * per; k < nfound && k < (getPage + 1) * per; k++) {
    char rec[360], *p = rec, *kind, *title;
    Boolean folder;
    StrNCopy(rec, foundAt[k], sizeof(rec) - 1); rec[sizeof(rec) - 1] = 0;
    kind = nextField(&p, '|');
    if (catSel) nextField(&p, '|');   // a feed line: kind, address, title, author
    title = nextField(&p, '|');
    folder = catSel && kind[0] == 'f';
    line(title, 10, folder ? y + 12 : y + 2, W - (folder ? 40 : 20), boldFont);
    if (!folder) line(p, 10, y + 21, W - 20, stdFont);
    else { UInt16 c; for (c = 0; c < 6; c++) { kFill(W - 26 + c * 2, y + 16 + c, 3, 2, true); kFill(W - 26 + c * 2, y + 27 - c, 3, 2, true); } }
    kAdd(B_GETROW + k, "", 0, y, W, 44);
    rule(y + 42);
    y += 44;
  }
  if (!nfound && !waiting && !message[0]) { kTextC("Nothing here.", W / 2, 130, boldFont); if (!catSel) kTextC("Try another title or author", W / 2, 154, stdFont); }
  if (message[0] || (waiting && !noHelper)) line(message[0] ? message : "looking...", 10, H - 60, W - 20, boldFont);
  else if (nfound) line(catSel ? "Tap a folder to open it, a book to download it" : "Tap a book to download it", 10, H - 60, W - 20, stdFont);
  button(B_BACK, catSel && depth ? "Back" : "Books", 8, H - 40, 80, false);
  if (pages > 1 || (catSel && nextUrl[0])) { pager(B_LPREV, "<", W - 130, getPage > 0); pager(B_LNEXT, ">", W - 66, getPage + 1 < pages || (catSel && nextUrl[0])); }
  if (catUp) {   // under the title: the catalogues, then Add, and Remove for the one shown
    const char *rows[MAXCAT + 3];
    UInt16 n = 0, i;
    for (i = 0; i <= ncat; i++) rows[n++] = catName[i];
    if (ncat < MAXCAT) rows[n++] = "Add\x85";
    if (catSel) rows[n++] = "Remove this one";
    kClear();
    kViewList(B_CAT + 1, rows, n, catSel, 230);
  }
}

static void draw(void) {
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  if (view == V_READ) drawRead(); else if (view == V_TOC) drawToc(); else if (view == V_GET) drawGet(); else drawList();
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
// books.sh makes the covers one at a time. While tiles are on screen and some of them wait for a cover, every 4 s the file
// coverbatch (how many are left) and those tiles' files are looked at; the page is drawn once more when one of them has come,
// and not while a finger is busy turning pages. Nothing is drawn for a cover that is not on this page, and the tiles' files
// are only looked at when the count has moved, so a page is drawn once for each batch of 10 at most.
static Boolean coversWanted(void) { return style == M_TILES && view == V_LIST && !menuUp && nmissing && coverLeft; }
static void pollCovers(void) {
  UInt16 i;
  char path[40];
  if (!coversWanted()) return;
  if (!coverDue) {
    UInt32 was = coverLeft;
    coverNote();
    if (coverLeft != was)   // books.sh moves it every 10 covers and at the end: look at the tiles only then
    for (i = 0; i < nmissing && !coverDue; i++) { StrPrintF(path, BASE "/covers/%s.kim", missing[i]); coverDue = fileThere(path); }
  }
  if (coverDue && TimGetSeconds() - lastTouch >= 3) { coverDue = false; draw(); }
}
static void poll(void) {   // what has the helper answered?
  char st[64], *nl;
  FileRef f;
  pollReadLater();
  pollCovers();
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
  if (!StrCompare(st, "ok find")) { waiting = 0; message[0] = 0; if (!catSel) loadFound(); if (view == V_GET) draw(); return; }
  if (!StrCompare(st, "ok opds")) { waiting = 0; message[0] = 0; getPage = 0; if (catSel) loadFeed();
    if (catSel && !feedAt[depth][0]) { char *nl; readFile(BASE "/cat.url", feedAt[depth], sizeof(feedAt[0])); if ((nl = StrChr(feedAt[depth], '\n')) != NULL) *nl = 0; }
    if (view == V_GET) draw(); return; }
  if (!StrNCompare(st, "ok get ", 7)) { waiting = 0; refresh(); StrCopy(message, "Added to your books."); if (view == V_GET) draw(); return; }   // the list is asked again: the new book shows in Books
  if (!StrNCompare(st, "error: ", 7)) { waiting = 0; StrNCopy(message, st + 7, sizeof(message) - 1); if (view != V_GET) view = V_LIST; draw(); return; }
  if (!StrNCompare(st, "busy ", 5)) { if (StrNCompare(message, st + 5, sizeof(message) - 1)) { StrNCopy(message, st + 5, sizeof(message) - 1); if (view == V_LIST || view == V_GET) draw(); } return; }
  // nobody has taken the request: the helper comes with the system update
  if (!noHelper && TimGetSeconds() - waiting > 15 && VFSFileOpen(vol, BASE "/request", vfsModeRead, &f) == errNone) {
    VFSFileClose(f);
    noHelper = true;
    draw();
  }
}

static void saveView(void) {
  char v[5];
  v[0] = '0' + show; v[1] = style == M_TILES ? 'T' : 'L'; v[2] = '0' + tilesPer; v[3] = sortBy == O_TITLE ? 'T' : sortBy == O_AUTHOR ? 'A' : 'L'; v[4] = 0;
  kWriteFile(BASE, BASE "/view", v, 4);
}
static void loadView(void) {
  char v[8];
  readFile(BASE "/view", v, sizeof(v));
  show = v[0] >= '0' && v[0] < '0' + NSHOW ? v[0] - '0' : S_ALL;
  style = v[0] && v[1] == 'T' ? M_TILES : M_LIST;
  tilesPer = v[0] && v[1] && v[2] == '4' ? 4 : 3;
  sortBy = v[0] && v[1] && v[2] && v[3] == 'T' ? O_TITLE : v[0] && v[1] && v[2] && v[3] == 'A' ? O_AUTHOR : O_LAST;
  menuUp = false;
}

static void tapped(KButton *b) {
  if (quietUntil && (Int32)(TimGetTicks() - quietUntil) < 0) return;   // just after the answer dialog closed
  if (b->id >= B_LINK && b->id < B_LINK + MAXLK) { UInt16 n = b->id - B_LINK, j = n < nlink ? linkHead(linkAt[n]) : nh; if (j < nh) jumpTo(j); }
  else if (b->id >= B_APP && b->id < B_APP + MAXAPP) {   // a button of the guide: open that app (this book stays where it is)
    UInt16 n = b->id - B_APP;
    LocalID id;
    if (n < napp && !StrCompare(appName[n], "@kindle")) {   // "Back to Kindle": Home ends Palm OS when it finds PALM/Update/go (the way System's Exit to Kindle does)
      EventType stop;
      savePos();
      kWriteFile("/PALM/Update", "/PALM/Update/go", "1", 1);
      MemSet(&stop, sizeof(stop), 0); stop.eType = appStopEvent; EvtAddEventToQueue(&stop);
      return;
    }
    id = n < napp ? DmFindDatabase(0, appName[n]) : 0;
    if (id) { savePos(); SysUIAppSwitch(0, id, sysAppLaunchCmdNormalLaunch, NULL); }
  }
  else if (b->id >= B_ANS && b->id < B_ANS + MAXANSB) { UInt16 n = b->id - B_ANS; if (n < nansb) answerEdit(ansId[n]); }
  else if (b->id >= B_TICK && b->id < B_TICK + MAXTICK) { UInt16 n = b->id - B_TICK; if (n < ntick && tickAt[n]) *tickAt[n] = *tickAt[n] == 16 ? 17 : 16; }
  else if (b->id == B_JBACK) jumpBack();
  else if (b->id >= B_DONE && b->id - B_DONE < nbooks) { char key[16]; keyOf(b->id - B_DONE, key); setDone(key, !doneLine(key)); }   // a tap behind a closing keyboard can carry an id no row has: ignore it
  else if (b->id == B_VIEW || b->id == B_VIEW2) menuUp = !menuUp;
  else if (b->id >= B_PICK && b->id < B_PICK + 40) {   // the menu stays open: several things can be changed
    UInt16 g = (b->id - B_PICK) / 10, v = (b->id - B_PICK) % 10;
    if (g == 0) show = showOrder[v]; else if (g == 1) style = v; else if (g == 2) tilesPer = perChoice[v]; else sortBy = v;
    listPage = 0;
    saveView();
  }
  else if (b->id == B_GETBTN) { view = V_GET; menuUp = false; catUp = false; message[0] = 0; loadCats(); if (!catSel) { getPage = 0; loadFound(); if (!nfound) request("find "); } else chooseCat(catSel); }
  else if (b->id == B_CAT) catUp = true;
  else if (b->id > B_CAT && b->id <= B_CAT + MAXCAT + 3) {
    UInt16 n = b->id - B_CAT - 1;
    catUp = false;
    if (n <= ncat) chooseCat(n);
    else if (ncat < MAXCAT && n == ncat + 1) {   // Add: the address, then who you are (empty: nobody)
      static char url[120], user[48], pass[64], full[140], rec[260];
      url[0] = 0; user[0] = 0; pass[0] = 0;
      if (dialogText("Catalogue address (OPDS)", url, sizeof(url) - 1) && url[0] && !StrChr(url, '|') && !StrChr(url, ' ')) {
        StrPrintF(full, "%s%s", StrStr(url, "://") ? "" : "https://", url);
        if (dialogText("User name, or leave empty", user, sizeof(user) - 1) && (!user[0] || dialogText("Password", pass, sizeof(pass) - 1)) && !StrChr(user, '|')) {
          StrPrintF(rec, "%s|%s|%s", full, user, pass);
          saveCats(rec, 0); loadCats(); chooseCat(ncat);
        }
      }
      quietUntil = TimGetTicks() + SysTicksPerSecond() / 2;
    }
    else if (catSel) { saveCats(NULL, catSel); catSel = 0; loadCats(); chooseCat(0); }
  }
  else if (b->id == B_FINDBTN) {
    if (dialogText("Title or author", getQ, sizeof(getQ) - 1)) {
      char req[64];
      StrPrintF(req, catSel ? "opds-search %s" : "find %s", getQ);
      getPage = 0;
      if (catSel) { if (depth + 1 < DEPTH) { depth++; feedAt[depth][0] = 0; } nfound = 0; }   // Back leaves the results
      request(req);
    }
    quietUntil = TimGetTicks() + SysTicksPerSecond() / 2;
  }
  else if (b->id >= B_GETROW && b->id < B_GETROW + MAXFOUND) {
    UInt16 k = b->id - B_GETROW;
    char req[20];
    if (catSel && k < nfound && foundAt[k][0] == 'f') {   // a folder
      char rec[360], *p = rec, *u;
      StrNCopy(rec, foundAt[k], sizeof(rec) - 1); rec[sizeof(rec) - 1] = 0;
      nextField(&p, '|'); u = nextField(&p, '|');
      if (depth + 1 < DEPTH) depth++;
      StrNCopy(feedAt[depth], u, sizeof(feedAt[0]) - 1); feedAt[depth][sizeof(feedAt[0]) - 1] = 0;
      openFeed(feedAt[depth]);
    } else {
      StrPrintF(req, catSel ? "opds-get %u" : "get %u", k + 1);
      request(req);
      StrCopy(message, "Downloading...");
    }
  }
  else if (b->id == B_REFRESH) { refresh(); syncReadLater(); }
  else if (b->id == B_BACK) {
    if (view == V_TOC) view = V_READ;
    else if (view == V_GET && catSel && depth) { depth--; message[0] = 0; openFeed(feedAt[depth]); }
    else { view = V_LIST; nhist = 0; reading(false); refresh(); }   // the order and the percent have changed
  }
  else if (b->id == B_PREV) turn(-1);
  else if (b->id == B_NEXT) turn(1);
  else if (b->id == B_SIZE) aaUp = !aaUp;
  else if (b->id >= B_AA && b->id <= B_AA + 10) {
    UInt32 at = here();
    UInt16 n = b->id - B_AA, i = aaSizeAt();
    if (n == 10) aaUp = false;
    else {
      if (n == 0 && i > 0) { rfSize = aaSizes[i - 1]; { char t[2] = { (char)('0' + rfSize), 0 }; kWriteFile("/PALM", RF_FILE, t, 1); } }
      else if (n == 1 && i < 3) { rfSize = aaSizes[i + 1]; { char t[2] = { (char)('0' + rfSize), 0 }; kWriteFile("/PALM", RF_FILE, t, 1); } }
      else if (n >= 2 && n <= 4) rdLines = n - 2;
      else if (n >= 5 && n <= 7) rdMargin = n - 5;
      else if (n >= 8 && n <= 9) rdBold = n - 8;
      aaSave();
      kScreen(); goTo(at);   // the same place, laid out again
    }
  }
  else if (b->id == B_TOC) { view = V_TOC; tocPage = 0; }
  else if (b->id == B_LPREV) { if (view == V_TOC) { if (tocPage) tocPage--; } else if (view == V_GET) { if (getPage) getPage--; } else if (listPage) listPage--; }
  else if (b->id == B_LNEXT) { if (view == V_TOC) tocPage++; else if (view == V_GET) {
    UInt16 per = (H - 46 - KTITLE - 4 - 44 - 20) / 44;
    if (getPage + 1 < (nfound + per - 1) / per) getPage++;
    else if (catSel && nextUrl[0]) { StrNCopy(feedAt[depth], nextUrl, sizeof(feedAt[0]) - 1); openFeed(feedAt[depth]); }   // the feed's next page
  } else listPage++; }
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
      if (menuUp) { menuUp = false; draw(); return true; }   // a tap beside the menu closes it
      if (catUp) { catUp = false; draw(); return true; }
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
  VFSDirCreate(vol, BASE "/answers");
  rfLoad();
  { char t[4]; UInt32 got = 0; FileRef f; MemSet(t, sizeof(t), 0);
    if (VFSFileOpen(vol, BASE "/look", vfsModeRead, &f) == errNone) { VFSFileRead(f, 3, t, &got); VFSFileClose(f); }
    if (got == 3 && t[0] >= '0' && t[0] <= '2' && t[1] >= '0' && t[1] <= '2' && t[2] >= '0' && t[2] <= '1') { rdLines = t[0] - '0'; rdMargin = t[1] - '0'; rdBold = t[2] - '0'; } }
  ksAway = backToBook;
  { // with the Unicode plug-in installed the books are UTF-8 (Asian scripts, Cyrillic, emoji); books.sh follows the file PALM/Reader/utf8
    language_t *ul = LanguageInit(langUTF8);
    if (ul) { LanguageSelect(ul); kWriteFile(BASE, BASE "/utf8", "1", 1); }
    else VFSFileDelete(vol, BASE "/utf8");
  }
  view = V_LIST; waiting = 0; message[0] = 0; noHelper = false; listPage = 0;
  listText = bookText = marksText = body = NULL;
  loadList();
  readFile(BASE "/done", doneKeys, sizeof(doneKeys));
  loadView();
  { char k[16], line[24];   // Search asks for a book it found
    readFile(BASE "/goto", k, sizeof(k));
    VFSFileDelete(vol, BASE "/goto");
    if (k[0]) { StrPrintF(line, "open %s", k); request(line); } else refresh();
  }
  FrmGotoForm(MainForm);
  do {
    kGetEvent(&e, waiting ? SysTicksPerSecond() : coversWanted() ? SysTicksPerSecond() * 4 : evtWaitForever);
    if (e.eType == nilEvent) { poll(); continue; }
    lastTouch = TimGetSeconds();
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
      if (e.eType == keyDownEvent && view == V_READ && (e.data.keyDown.chr == vchrPageUp || e.data.keyDown.chr == vchrPageDown ||
          e.data.keyDown.chr == ' ' || e.data.keyDown.chr == 0x1C || e.data.keyDown.chr == 0x1D)) {   // also space, left, right
        turn(e.data.keyDown.chr == vchrPageUp || e.data.keyDown.chr == 0x1C ? -1 : 1);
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
