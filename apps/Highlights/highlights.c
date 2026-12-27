// Highlights: what you marked in books on this Kindle, by book, and the words you looked up. highlights.sh turns
// the Kindle's own files into PALM/Highlights/ (formats there); this app only reads them, and the words kept in Dict
// (PALM/Dict/words).
#include <PalmOS.h>
#include <VFSMgr.h>
#include "../kui.h"
#include "resource.h"

#define BASE "/PALM/Highlights"
#define TOP (KTITLE + 4)
#define ROWH 46
#define TEXTX 12
#define MAXLINES 7000

enum { V_BOOKS, V_BOOK, V_WORDS, V_WORD };
static UInt8 view;
static UInt16 vol;
static char *books, *words, *entries;   // the files as read, split into lines in place
static char **bookAt, **wordAt;
static char *palm, *palmRows;            // what was marked in Palm OS apps (PALM/Highlights/palm), and its list rows
static UInt16 nbooks, nwords, page, cur;   // page of the list or the text; the book or word that is open
static UInt16 *uniq, nunique;              // the rows of wordAt where a word comes first
static UInt16 listPage[2];                 // where the two lists were left
static Boolean waiting, noHelper;   // noHelper: the system is too old to have highlights.sh
static char seenStatus[48];          // what was loaded: a new status means new files
static UInt32 since;

// the open book or word, wrapped to the screen once: each line is a piece of the text or a gap
typedef struct { const char *s; UInt16 len; UInt8 style; } Line;   // style 0 text, 1 small (place, book), 2 rule
static Line *lines;
static UInt16 nlines, *starts, npages;

static char *readAll(const char *p) {
  FileRef f;
  UInt32 size = 0, got = 0;
  char *b;
  if (VFSFileOpen(vol, p, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if ((b = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, b, &got); b[got] = 0; }
  VFSFileClose(f);
  return b;
}
static char **split(char *b, UInt16 *n) {   // the lines of b, ended in place
  char *p, **at;
  UInt16 c = 0, i = 0;
  *n = 0;
  if (!b) return NULL;
  for (p = b; *p; p++) if (*p == '\n' && c < 4000) c++;
  if (!c || (at = MemPtrNew(c * sizeof(char *))) == NULL) return NULL;
  for (p = b; *p && i < c; i++) {
    at[i] = p;
    while (*p && *p != '\n') p++;
    if (*p) *p++ = 0;
  }
  *n = i;
  return at;
}
// text cut to fit w, with ".." (WinDrawTruncChars does not cut in double density)
static void fitted(const char *s, Coord x, Coord y, Coord w, FontID f) {
  char cut[104];
  UInt16 len = StrLen(s);
  FntSetFont(f);
  if (FntCharsWidth(s, len) > w) {
    if (len > sizeof(cut) - 3) len = sizeof(cut) - 3;
    while (len && FntCharsWidth(s, len) + FntCharsWidth("..", 2) > w) len--;
    MemMove(cut, s, len); StrCopy(cut + len, "..");
    s = cut; len = StrLen(cut);
  }
  WinDrawChars(s, len, x, y);
}

static void drop(void **p) { if (*p) MemPtrFree(*p); *p = NULL; }
// field k of a line whose fields are separated by |, copied to out; returns out
static char *field(const char *s, UInt16 k, char *out, UInt16 max) {
  UInt16 i = 0;
  while (k && *s) if (*s++ == '|') k--;
  while (*s && *s != '|' && i + 1 < max) out[i++] = *s++;
  out[i] = 0;
  return out;
}
static Boolean requested(void) {
  FileRef f;
  if (VFSFileOpen(vol, BASE "/request", vfsModeRead, &f) != errNone) return false;
  VFSFileClose(f);
  return true;
}
// true when the helper has written something that is not loaded yet
static Boolean fresh(void) {
  char *s = readAll(BASE "/status");
  Boolean is = s && StrNCompare(s, seenStatus, sizeof(seenStatus) - 1);
  if (s) MemPtrFree(s);
  return is;
}
// Texts marked in Palm OS apps: "source|title|sentence" lines. One list row per title, in front of the books,
// as "p|count|title|source".
static void addPalm(void) {
  char **at, *out;
  char src[40], title[80], s2[40], t2[80];
  UInt16 n = 0, i, k, count, extra = 0;
  char **all;
  drop((void **)&palm); drop((void **)&palmRows);
  if ((palm = readAll(BASE "/palm")) == NULL) return;
  { char *copy = readAll(BASE "/palm"); at = split(copy, &n);
    if (!n || (palmRows = MemPtrNew(n * 140)) == NULL) { if (at) MemPtrFree(at); if (copy) MemPtrFree(copy); return; }
    if ((all = MemPtrNew((n + nbooks) * sizeof(char *))) != NULL) {
      out = palmRows;
      for (i = 0; i < n; i++) {
        field(at[i], 0, src, sizeof(src)); field(at[i], 1, title, sizeof(title));
        for (k = 0; k < i; k++) if (!StrCompare(field(at[k], 1, t2, sizeof(t2)), title) && !StrCompare(field(at[k], 0, s2, sizeof(s2)), src)) break;
        if (k < i) continue;   // counted with its first line
        for (count = 0, k = i; k < n; k++) if (!StrCompare(field(at[k], 1, t2, sizeof(t2)), title) && !StrCompare(field(at[k], 0, s2, sizeof(s2)), src)) count++;
        all[extra++] = out;
        StrPrintF(out, "p|%u|%s|%s", count, title, src);
        out += StrLen(out) + 1;
      }
      for (i = 0; i < nbooks; i++) all[extra + i] = bookAt[i];
      if (bookAt) MemPtrFree(bookAt);
      bookAt = all; nbooks += extra;
    }
    MemPtrFree(at); MemPtrFree(copy); }
}
// The words kept in Dict (PALM/Dict/words, "word|source|sentence", appended: the last is the newest) go in front of
// the Kindle's (newest first), newest first themselves. A word looked up in Dict itself has the source "Dict": it
// shows as "Palm OS".
static char *withDict(char *kindle) {
  char *d = readAll("/PALM/Dict/words"), *out, *o, *e;
  UInt32 dl, kl = kindle ? StrLen(kindle) : 0, lines = 0;
  if (!d || !*d) { if (d) MemPtrFree(d); return kindle; }
  dl = StrLen(d);
  for (e = d; *e; e++) if (*e == '\n') lines++;
  if ((out = MemPtrNew(dl + kl + 8 * (lines + 1) + 2)) == NULL) { MemPtrFree(d); return kindle; }
  o = out;
  for (e = d + dl; e > d; ) {   // from the end, a line at a time
    char *s, *bar, *bar2;
    UInt32 len;
    while (e > d && (e[-1] == '\n' || e[-1] == '\r')) e--;
    for (s = e; s > d && s[-1] != '\n'; s--) ;
    len = e - s;
    if (len) {
      bar = StrChr(s, '|');
      bar2 = bar && bar < e ? StrChr(bar + 1, '|') : NULL;
      if (bar2 && bar2 < e && (bar2 - bar - 1 == 4 && !StrNCompare(bar + 1, "Dict", 4))) {
        MemMove(o, s, bar + 1 - s); o += bar + 1 - s;
        StrCopy(o, "Palm OS"); o += 7;
        MemMove(o, bar2, e - bar2); o += e - bar2;
      } else { MemMove(o, s, len); o += len; }
      *o++ = '\n';
    }
    e = s;
  }
  if (kl) { MemMove(o, kindle, kl); o += kl; }
  *o = 0;
  MemPtrFree(d);
  if (kindle) MemPtrFree(kindle);
  return out;
}
static void load(void) {
  char *st = readAll(BASE "/status");
  MemSet(seenStatus, sizeof(seenStatus), 0);
  if (st) { StrNCopy(seenStatus, st, sizeof(seenStatus) - 1); MemPtrFree(st); }
  drop((void **)&bookAt); drop((void **)&wordAt); drop((void **)&books); drop((void **)&words);
  books = readAll(BASE "/books"); bookAt = split(books, &nbooks);
  words = withDict(readAll(BASE "/words")); wordAt = split(words, &nwords);
  addPalm();
  nunique = 0;
  if (uniq) MemPtrFree(uniq);
  uniq = nwords ? MemPtrNew(nwords * sizeof(UInt16)) : NULL;
  if (uniq) {
    UInt16 i, k;
    for (i = 0; i < nwords; i++) {
      char a[64], b[64];
      field(wordAt[i], 0, a, sizeof(a));
      for (k = 0; k < nunique && StrCompare(field(wordAt[uniq[k]], 0, b, sizeof(b)), a); k++);
      if (k == nunique) uniq[nunique++] = i;
    }
  }
}

// ------------------------------------------------------------------ one book or word as pages of lines
static void addLine(const char *s, UInt16 len, UInt8 style) {
  if (nlines >= MAXLINES) return;
  lines[nlines].s = s; lines[nlines].len = len; lines[nlines].style = style; nlines++;
}
static void addText(const char *s, UInt8 style) {
  FontID old = FntSetFont(style ? stdFont : largeFont);
  while (*s) {
    UInt16 n = FntWordWrap(s, W - 2 * TEXTX), len;
    if (!n) n = 1;
    for (len = n; len && (s[len - 1] == ' ' || s[len - 1] == '\n'); len--);
    addLine(s, len, style);
    s += n;
    while (*s == ' ') s++;
  }
  FntSetFont(old);
}
static Coord lineH(UInt8 style) {
  FontID old = FntSetFont(style == 1 ? stdFont : largeFont);
  Coord h = style == 2 ? 14 : FntCharHeight() + 2;
  FntSetFont(old);
  return h;
}
static void paginate(void) {   // page starts, by the height of the lines
  Coord y = 0, room = H - 46 - TOP - 34;
  UInt16 i;
  npages = 0; page = 0;
  starts[npages++] = 0;
  for (i = 0; i < nlines; i++) {
    Coord h = lineH(lines[i].style);
    if (y + h > room && npages < 1000) { starts[npages++] = i; y = 0; }
    y += h;
  }
}
// Knowledge: what is open becomes a note (PALM/Knowledge/<title>.txt): its sentences, one a line. Built while
// the page is opened; an existing note with that title is left alone.
static char noteBuf[1900], noteTitle[36], noteLabel[8] = "Note";
static void noteStart(const char *title) {
  UInt16 n = 0;
  for (; title[n] && n < 34; n++) noteTitle[n] = (title[n] == '/' || title[n] == '\\' || title[n] == ':') ? ' ' : title[n];
  while (n && noteTitle[n - 1] == ' ') n--;
  noteTitle[n] = 0; noteBuf[0] = 0; StrCopy(noteLabel, "Note");
}
static void noteAdd(const char *text, const char *place) {
  UInt16 have = StrLen(noteBuf), need = StrLen(text) + StrLen(place) + 8;
  if (have + need >= sizeof(noteBuf)) return;
  StrPrintF(noteBuf + have, "- %s%s%s%s\n", text, *place ? " (" : "", place, *place ? ")" : "");
}
static void noteSave(void) {
  char path[80];
  FileRef f;
  if (!noteTitle[0] || !noteBuf[0]) return;
  StrPrintF(path, "/PALM/Knowledge/%s.txt", noteTitle);
  if (VFSFileOpen(vol, path, vfsModeRead, &f) == errNone) { VFSFileClose(f); StrCopy(noteLabel, "Exists"); return; }
  VFSDirCreate(vol, "/PALM");
  kWriteFile("/PALM/Knowledge", path, noteBuf, StrLen(noteBuf));
  StrCopy(noteLabel, "Saved");
}
static void openBook(UInt16 i) {
  char path[40], n[8];
  char *p;
  drop((void **)&entries);
  field(bookAt[i], 0, n, sizeof(n));
  if (n[0] == 'p') {   // marked in Palm OS: its sentences, made into the same "place|text" lines
    char title[80], src[40], t2[80], s2[40];
    const char *q = palm;
    char *o;
    field(bookAt[i], 2, title, sizeof(title)); field(bookAt[i], 3, src, sizeof(src));
    o = entries = MemPtrNew(StrLen(palm) + 2);
    while (o && *q) {
      const char *e = StrChr(q, '\n'), *text = q;
      UInt16 len = e ? (UInt16)(e - q) : StrLen(q), bars = 0;
      if (!StrCompare(field(q, 1, t2, sizeof(t2)), title) && !StrCompare(field(q, 0, s2, sizeof(s2)), src)) {
        while (text < q + len && bars < 2) if (*text++ == '|') bars++;
        *o++ = '|';
        MemMove(o, text, q + len - text); o += q + len - text;
        *o++ = '\n';
      }
      q = e ? e + 1 : q + len;
    }
    if (o) *o = 0;
  } else {
    StrPrintF(path, BASE "/b%s", n);
    entries = readAll(path);
  }
  nlines = 0; cur = i; view = V_BOOK;
  { char bt[80]; noteStart(field(bookAt[i], 2, bt, sizeof(bt))); }
  for (p = entries; p && *p; ) {   // place|text, one per line
    char *place = p, *text;
    while (*p && *p != '\n') p++;
    if (*p) *p++ = 0;
    if ((text = StrChr(place, '|')) == NULL) continue;
    *text++ = 0;
    noteAdd(text, place);
    if (nlines) addLine("", 0, 2);
    addText(text, 0);
    if (*place) addText(place, 1);
  }
  paginate();
}
// a word: every sentence it was looked up in, each with its book
static void openWord(UInt16 i) {
  char word[64], other[64];
  UInt16 k;
  drop((void **)&entries);
  field(wordAt[i], 0, word, sizeof(word));
  // the sentences and book names are copied, so each can end where its field ends
  { UInt32 size = 1;
    for (k = i; k < nwords; k++) if (!StrCompare(field(wordAt[k], 0, other, sizeof(other)), word)) size += StrLen(wordAt[k]) + 2;
    entries = MemPtrNew(size); }
  nlines = 0; cur = i; view = V_WORD;
  noteStart(word);
  if (entries) {
    char *o = entries;
    for (k = i; k < nwords; k++) {
      char *book, *sentence;
      if (StrCompare(field(wordAt[k], 0, other, sizeof(other)), word)) continue;
      book = o; field(wordAt[k], 1, book, StrLen(wordAt[k]) + 1); o += StrLen(book) + 1;
      sentence = o; field(wordAt[k], 2, sentence, StrLen(wordAt[k]) + 1); o += StrLen(sentence) + 1;
      if (*sentence) noteAdd(sentence, book);
      if (nlines) addLine("", 0, 2);
      if (*sentence) addText(sentence, 0);
      if (*book) addText(book, 1);
    }
  }
  paginate();
}

// ------------------------------------------------------------------ drawing
static UInt16 perPage(void) { return (H - 46 - TOP) / ROWH; }
static void pager(Coord by, UInt16 p, UInt16 of) {
  KButton *k;
  char t[16];
  if (of < 2) return;
  k = kAdd(3, "<", W - 150, by, 40, 34); kDrawButton(k, boldFont);
  StrPrintF(t, "%u/%u", p + 1, of); kTextC(t, W - 76, by + 9, stdFont);
  k = kAdd(4, ">", W - 46, by, 40, 34); kDrawButton(k, boldFont);
}
static void draw(void) {
  Coord by = H - 42, y;
  UInt16 i, n, per;
  KButton *k;
  char t[120], a[104], b[40];
  kClear();
  kFill(0, 0, W, H, false);
  if (noHelper && !nbooks && !nwords) {   // highlights made and words kept in Palm OS show without the helper
    kTitle("Highlights", NULL);
    kTextC("The Kindle helper did not answer.", W / 2, H / 2 - 20, boldFont);
    kTextC("System > About this device > Reboot OS", W / 2, H / 2 + 4, stdFont);
    return;
  }
  if (waiting) {
    kTitle("Highlights", NULL);
    kTextC("Reading what you marked...", W / 2, H / 2 - 10, boldFont);
    return;
  }
  if (view == V_BOOKS || view == V_WORDS) {
    n = view == V_BOOKS ? nbooks : nunique;
    per = perPage();
    if (page * per >= n) page = 0;
    StrPrintF(t, view == V_BOOKS ? "%u titles" : "%u words", n);
    kTitle("Highlights", t);
    if (!n) kTextC(view == V_BOOKS ? "Nothing marked yet." : "No looked-up words yet.", W / 2, TOP + 40, stdFont);
    for (i = 0; i < per && page * per + i < n; i++) {
      char *row = view == V_BOOKS ? bookAt[page * per + i] : wordAt[uniq[page * per + i]];
      y = TOP + i * ROWH;
      if (view == V_BOOKS) {   // n|highlights|title|author
        fitted(field(row, 2, a, sizeof(a)), TEXTX, y + 4, W - 2 * TEXTX, boldFont);
        field(row, 3, a, sizeof(a)); field(row, 1, b, sizeof(b));
        if (*a) StrPrintF(t, "%s \x95 %s", b, a); else StrCopy(t, b);
        fitted(t, TEXTX, y + 24, W - 2 * TEXTX, stdFont);
      } else {                 // word|book|sentence
        fitted(field(row, 0, a, sizeof(a)), TEXTX, y + 4, W - 2 * TEXTX, boldFont);
        fitted(field(row, 2, a, sizeof(a)), TEXTX, y + 24, W - 2 * TEXTX, stdFont);
      }
      kFill(TEXTX, y + ROWH - 2, W - 2 * TEXTX, 1, true);
      kAdd(100 + i, "", 0, y, W, ROWH);
    }
    k = kAdd(1, "Books", 6, by, 74, 34); k->on = view == V_BOOKS; kDrawButton(k, boldFont);
    k = kAdd(2, "Words", 88, by, 74, 34); k->on = view == V_WORDS; kDrawButton(k, boldFont);
    pager(by, page, (n + per - 1) / per);
    return;
  }
  if (view == V_BOOK) field(bookAt[cur], 2, a, sizeof(a)); else field(wordAt[cur], 0, a, sizeof(a));
  kTitle("Highlights", NULL);
  fitted(a, TEXTX, TOP + 4, W - 2 * TEXTX, boldFont);
  kFill(TEXTX, TOP + 26, W - 2 * TEXTX, 2, true);
  y = TOP + 34;
  for (i = starts[page]; i < (page + 1 < npages ? starts[page + 1] : nlines); i++) {
    Line *l = &lines[i];
    if (l->style == 2) kFill(W / 2 - 30, y + 6, 60, 2, true);
    else if (l->len) { FontID old = FntSetFont(l->style ? stdFont : largeFont); WinDrawChars(l->s, l->len, TEXTX, y); FntSetFont(old); }
    y += lineH(l->style);
  }
  k = kAdd(5, "Back", 6, by, 74, 34); kDrawButton(k, boldFont);
  k = kAdd(6, noteLabel, 88, by, 74, 34); kDrawButton(k, boldFont);
  pager(by, page, npages);
}

// ------------------------------------------------------------------ taps, the helper, the loop
static void leave(void) { view = view == V_BOOK ? V_BOOKS : V_WORDS; page = listPage[view == V_WORDS]; }
static void turn(Int16 d) {
  UInt16 of = view == V_BOOKS || view == V_WORDS ? ((view == V_BOOKS ? nbooks : nunique) + perPage() - 1) / perPage() : npages;
  if (of < 2) return;
  if (d < 0 ? page > 0 : page + 1 < of) page += d; else return;
  draw();
}
static void tap(Coord x, Coord y) {
  KButton *k = kHit(x, y);
  if (!k || waiting) return;
  switch (k->id) {
    case 1: if (view == V_WORDS) { listPage[1] = page; view = V_BOOKS; page = listPage[0]; } break;
    case 2: if (view == V_BOOKS) { listPage[0] = page; view = V_WORDS; page = listPage[1]; } break;
    case 3: turn(-1); return;
    case 4: turn(1); return;
    case 5: leave(); break;
    case 6: noteSave(); break;
    default:
      if (k->id >= 100) {
        UInt16 i = page * perPage() + k->id - 100;
        if (view == V_BOOKS && i < nbooks) { listPage[0] = page; openBook(i); }
        else if (view == V_WORDS && i < nunique) { listPage[1] = page; openWord(uniq[i]); }
      }
  }
  draw();
}
static Boolean handler(EventType *e) {
  if (e->eType == frmOpenEvent || e->eType == winDisplayChangedEvent || e->eType == frmUpdateEvent) {
    kScreen(); if (view == V_BOOK) openBook(cur); else if (view == V_WORD) openWord(cur); draw(); return true;
  }
  if (e->eType == penDownEvent && e->screenY < H) { tap(e->screenX, e->screenY); return true; }
  return false;
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 err;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  lines = MemPtrNew(MAXLINES * sizeof(Line));
  starts = MemPtrNew(1000 * sizeof(UInt16));
  if (!lines || !starts) return 0;
  view = V_BOOKS; page = 0; listPage[0] = listPage[1] = 0; entries = books = words = NULL; bookAt = wordAt = NULL; uniq = NULL; palm = palmRows = NULL;
  kWriteFile(BASE, BASE "/request", "read\n", 5);   // the helper looks whether there is something new
  load();
  noHelper = false;
  waiting = !seenStatus[0] && !nbooks && !nwords;
  since = TimGetSeconds();
  FrmGotoForm(MainForm);
  do {
    // the first two minutes: the helper may be bringing something new (a large clippings file takes a while)
    kGetEvent(&e, waiting || TimGetSeconds() - since < 120 ? SysTicksPerSecond() : evtWaitForever);
    if (e.eType == nilEvent) {
      // lists only: an open book keeps pointing at what it was opened from
      if (!kMenuOpen() && (waiting || view == V_BOOKS || view == V_WORDS)) {
        Boolean pending = requested();
        if (pending && TimGetSeconds() - since > 10 && !noHelper) { noHelper = true; waiting = false; draw(); }   // nobody takes it
        else if (!pending && fresh()) { load(); waiting = false; noHelper = false; draw(); }
        else if (waiting && TimGetSeconds() - since > 300) { waiting = false; draw(); }
      }
      continue;
    }
    if (kMenuOpen()) { if (SysHandleEvent(&e) || kMenu(&e)) continue; }
    else {
      if (e.eType == keyDownEvent && (e.data.keyDown.chr == vchrPageUp || e.data.keyDown.chr == vchrPageDown)) {
        turn(e.data.keyDown.chr == vchrPageUp ? -1 : 1);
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
  drop((void **)&entries); drop((void **)&bookAt); drop((void **)&wordAt); drop((void **)&books); drop((void **)&words); drop((void **)&uniq); drop((void **)&palm); drop((void **)&palmRows);
  MemPtrFree(lines); MemPtrFree(starts);
  FrmCloseAllForms();
  return 0;
}
