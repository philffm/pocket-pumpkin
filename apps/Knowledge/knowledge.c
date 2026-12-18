// Knowledge: notes that link to each other (kindle-palmos). One text file a note in PALM/Knowledge/<title>.txt.
// [[Title]] in a note links to another note. A note shows its links and the notes that link to it (backlinks);
// the graph draws a note with its neighbours in one or two steps. ELSEWHERE lists where the same title is in Wiki,
// Highlights, Travel and the memos (squares in the graph). The items of those apps are nodes too: a memo that names
// three notes joins them, so the graph reaches from a note through a memo to the notes next to it. Design: the "Knowledge" board.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#include "../lockart.h"   // the sine table: artS, artC

#define DIR "/PALM/Knowledge"
#define MAXN 60
#define MAXX 40                   // items of other apps: memos, books, kept articles, the country
#define MAXV (MAXN + MAXX)
#define VNAME 36
#define TEXTMAX 2000
#define MAXROWS 160
#define MAXG 22
#define XTXT 360

static UInt16 vol;
static char nm[MAXN][VNAME];
static UInt32 mt[MAXN];
static UInt8 adj[MAXV][(MAXV + 7) / 8];   // bit j of adj[i]: node i links to node j (notes 0..nn-1, then the items of other apps)
static UInt8 outN[MAXN], inN[MAXN];
static UInt16 nn;
static char text[TEXTMAX + 4];

enum { V_LIST, V_NOTE, V_GRAPH };
static UInt8 view = V_LIST;
static UInt16 cur, listTop, rowTop, gc, gsteps = 1;
static char filter[VNAME];
static UInt16 shown[MAXN], nshown;     // the notes the list shows (the filter applied)

enum { B_NEW = 1, B_SEARCH, B_CLEAR, B_UP, B_DOWN, B_BACK, B_EDIT, B_GRAPH, B_OPEN, B_STEPS, B_NOTE = 100, B_ROW = 300, B_NODE = 500 };

#define ADJ(i, j) (adj[i][(j) >> 3] & (1 << ((j) & 7)))

// ------------------------------------------------------------------ files
static void notePath(const char *title, char *path) { StrPrintF(path, DIR "/%s.txt", title); }

static UInt32 readFileAt(const char *path, char *buf, UInt32 max) {
  UInt32 got = 0;
  FileRef f;
  buf[0] = 0;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return 0;
  VFSFileRead(f, max - 1, buf, &got);
  VFSFileClose(f);
  buf[got] = 0;
  return got;
}
static void readNote(UInt16 i) { char p[80]; notePath(nm[i], p); readFileAt(p, text, TEXTMAX + 1); }
static void writeNote(const char *title, const char *body) { char p[80]; notePath(title, p); kWriteFile(DIR, p, body, StrLen(body)); }

static Int16 findNote(const char *name) {
  UInt16 i;
  for (i = 0; i < nn; i++) if (!StrCaselessCompare(nm[i], name)) return i;
  return -1;
}
// the next [[Title]] at or after *p (on one line); *p moves past it
static Boolean nextLink(const char **p, char *out) {
  const char *s = *p;
  while (*s) {
    if (s[0] == '[' && s[1] == '[') {
      const char *e = s + 2;
      UInt16 n = 0;
      while (*e && *e != '\n' && !(e[0] == ']' && e[1] == ']')) e++;
      if (e[0] == ']' && e[1] == ']') {
        const char *a = s + 2, *z = e;
        while (a < z && *a == ' ') a++;
        while (z > a && z[-1] == ' ') z--;
        for (; a < z && n < VNAME - 1; a++) out[n++] = *a;
        out[n] = 0;
        *p = e + 2;
        if (n) return true;
        s = e + 2; continue;
      }
    }
    s++;
  }
  *p = s;
  return false;
}

// ------------------------------------------------------------------ other apps: their items are nodes too
// Wiki (kept articles and what is related to them), Highlights (a book or article with passages marked in Palm OS apps),
// Travel (the country) and Memo Pad (each memo). A node joins another when its text names the other's title.
typedef struct { char app[12]; char label[VNAME]; UInt32 creator; UInt16 txt; } Ext;   // txt: offset of its words in xpool
static Ext ext[MAXX];
static UInt16 nx;
static char xpool[MAXX * XTXT / 2 + 2000];
static UInt16 xused;
static char xbuf[12000];
#define NV (nn + nx)

static Boolean ciContains(const char *hay, const char *needle) {
  UInt16 n = StrLen(needle), l = StrLen(hay);
  if (n < 3) return false;
  for (; l >= n; hay++, l--) if (!StrNCaselessCompare(hay, needle, n)) return true;
  return false;
}
// the field `want` (0 first) of the line at p, up to the separator sep or the end of the line, into out
static void field(const char *p, char sep, UInt16 want, char *out, UInt16 room) {
  UInt16 n = 0;
  while (want && *p && *p != '\n') { if (*p == sep) want--; p++; }
  while (*p && *p != '\n' && *p != sep && n < room - 1) out[n++] = *p++;
  out[n] = 0;
}
static UInt16 xAdd(const char *app, const char *label, UInt32 creator) {   // a new item; its words start with its title
  Ext *x;
  UInt16 room, l;
  if (nx >= MAXX) return 0xFFFF;
  x = &ext[nx];
  StrNCopy(x->app, app, sizeof(x->app) - 1); x->app[sizeof(x->app) - 1] = 0;
  StrNCopy(x->label, label, VNAME - 1); x->label[VNAME - 1] = 0;
  x->creator = creator;
  l = StrLen(x->label);
  if (nx > 0 && xused < sizeof(xpool) - 1) xused++;   // the words of each item end with a zero
  room = sizeof(xpool) - xused;
  if (room < l + 3) { x->txt = sizeof(xpool) - 1; return nx++; }
  x->txt = xused;
  MemMove(xpool + xused, x->label, l); xused += l; xpool[xused++] = '\n'; xpool[xused] = 0;
  return nx++;
}
static void xMore(UInt16 x, const char *more) {   // more words for the last item added (up to XTXT)
  UInt16 have = StrLen(xpool + ext[x].txt), l = StrLen(more), room = sizeof(xpool) - xused - 2;
  if (x != nx - 1 || have >= XTXT) return;
  if (l > XTXT - have) l = XTXT - have;
  if (l > room) l = room;
  MemMove(xpool + xused, more, l); xused += l; xpool[xused] = 0;
}
static void loadExt(void) {
  const char *p;
  char f[VNAME + 4], f2[VNAME + 4];
  DmOpenRef db;
  UInt16 x;
  nx = 0; xused = 0; xpool[0] = 0;
  // Wiki: "number<TAB>source<TAB>language<TAB>title" a line; art/<n>.meta: "l<TAB>related title" lines
  readFileAt("/PALM/Wiki/list", xbuf, sizeof(xbuf));
  { char seen[14][14];   // the Wikidata items of the kept articles: the same thing kept twice (two languages, Wikipedia and the city guide) is one item
    UInt16 ns = 0;
    for (p = xbuf; *p && nx < 14; ) {
      field(p, '\t', 3, f, sizeof(f));
      if (f[0]) {
        char num[8], path[48], lg[8], qid[14];
        static char meta[1800];
        const char *q;
        Boolean dup = false;
        field(p, '\t', 0, num, sizeof(num)); field(p, '\t', 2, lg, sizeof(lg));
        StrPrintF(path, "/PALM/Wiki/art/%s.meta", num);
        readFileAt(path, meta, sizeof(meta));
        qid[0] = 0;
        for (q = meta; *q; ) {   // "q<TAB>Q123", "f<TAB>label<TAB>value" (infobox facts), "c<TAB>category", "l<TAB>related title"
          if (q[0] == 'q' && q[1] == '\t') { field(q + 2, '\n', 0, qid, sizeof(qid)); break; }
          while (*q && *q != '\n') q++;
          if (*q) q++;
        }
        if (qid[0]) { UInt16 k; for (k = 0; k < ns; k++) if (!StrCompare(seen[k], qid)) dup = true; if (!dup && ns < 14) StrCopy(seen[ns++], qid); }
        x = dup ? 0xFFFF : xAdd("Wiki", f, 'Kwik');
        if (x != 0xFFFF) {
          char f3[40];
          for (q = meta; *q; ) {
            if (q[0] == 'f' && q[1] == '\t') { field(q + 2, '\t', 0, f2, sizeof(f2)); field(q + 2, '\t', 1, f3, sizeof(f3)); xMore(x, f2); xMore(x, ": "); xMore(x, f3); xMore(x, "\n"); }
            else if (q[0] == 'l' && q[1] == '\t') { field(q + 2, '\n', 0, f2, sizeof(f2)); xMore(x, f2); xMore(x, "\n"); }
            while (*q && *q != '\n') q++;
            if (*q) q++;
          }
        }
      }
      while (*p && *p != '\n') p++;
      if (*p) p++;
    }
  }
  // Highlights: "Kind|Title|text" a line; the lines of one title make one item
  readFileAt("/PALM/Highlights/palm", xbuf, sizeof(xbuf));
  for (p = xbuf; *p; ) {
    field(p, '|', 1, f, sizeof(f));
    if (f[0]) {
      UInt16 k;
      for (k = 0; k < nx; k++) if (!StrCompare(ext[k].app, "Highlights") && !StrCaselessCompare(ext[k].label, f)) break;
      if (k == nx) k = xAdd("Highlights", f, 'Khlt');
      if (k != 0xFFFF) {
        char one[100];
        field(p, '|', 2, one, sizeof(one));
        if (k == nx - 1) { xMore(k, one); xMore(k, "\n"); }
      }
    }
    while (*p && *p != '\n') p++;
    if (*p) p++;
  }
  // Travel: the country that is open
  readFileAt("/PALM/Travel/country", xbuf, 64);
  field(xbuf, '\n', 0, f, sizeof(f));
  if (f[0]) {
    x = xAdd("Travel", f, 'Ktrv');
    if (x != 0xFFFF) { readFileAt("/PALM/Travel/trip", xbuf, XTXT); xMore(x, xbuf); }
  }
  // Memo Pad: each memo, its title is the first line
  db = DmOpenDatabaseByTypeCreator('DATA', 'memo', dmModeReadOnly);
  if (db) {
    UInt16 k, n = DmNumRecords(db);
    for (k = 0; k < n && nx < MAXX; k++) {
      MemHandle h = DmQueryRecord(db, k);
      if (h) {
        const char *m = (const char *)MemHandleLock(h);
        if (m) {
          UInt16 c = 0, l = StrLen(m);
          char lab[VNAME], cut[XTXT + 2];
          while (m[c] && m[c] != '\n' && c < 30) { lab[c] = m[c]; c++; }
          lab[c] = 0;
          x = xAdd("Memo", lab, 'memo');
          if (x != 0xFFFF) { UInt16 n2 = l < XTXT ? l : XTXT; MemMove(cut, m, n2); cut[n2] = 0; xMore(x, cut); }
        }
        MemHandleUnlock(h);
      }
    }
    DmCloseDatabase(db);
  }
}
// who names whom: node a's words mention the title of node b
static const char *nodeTitle(UInt16 v) { return v < nn ? nm[v] : ext[v - nn].label; }
static void mentions(UInt16 a, const char *words) {
  UInt16 b;
  for (b = 0; b < NV; b++) if (b != a && !(a < nn && b < nn) && ciContains(words, nodeTitle(b))) adj[a][b >> 3] |= 1 << (b & 7);
}
static void launchApp(UInt32 creator) {
  UInt16 card;
  LocalID id;
  DmSearchStateType st;
  if (DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, creator, true, &card, &id) == errNone)
    SysUIAppSwitch(card, id, sysAppLaunchCmdNormalLaunch, NULL);
}

static void loadIndex(void) {
  FileRef dir;
  FileInfoType info;
  char fn[VNAME + 8];
  UInt32 it = vfsIteratorStart;
  UInt16 i, j, k;
  nn = 0;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, DIR);
  if (VFSFileOpen(vol, DIR, vfsModeRead, &dir) == errNone) {
    info.nameP = fn; info.nameBufLen = sizeof(fn);
    while (it != vfsIteratorStop && nn < MAXN && VFSDirEntryEnumerate(dir, &it, &info) == errNone) {
      UInt16 l = StrLen(fn);
      FileRef f;
      char p[80];
      if (l < 5 || l - 4 >= VNAME || StrCompare(fn + l - 4, ".txt")) continue;
      StrNCopy(nm[nn], fn, l - 4); nm[nn][l - 4] = 0;
      mt[nn] = 0;
      StrPrintF(p, DIR "/%s", fn);
      if (VFSFileOpen(vol, p, vfsModeRead, &f) == errNone) { VFSFileGetDate(f, vfsFileDateModified, &mt[nn]); VFSFileClose(f); }
      nn++;
    }
    VFSFileClose(dir);
  }
  // newest first, then by name (insertion sort: few notes)
  for (i = 1; i < nn; i++) {
    char n[VNAME];
    UInt32 t = mt[i];
    StrCopy(n, nm[i]);
    for (j = i; j > 0 && (mt[j - 1] < t || (mt[j - 1] == t && StrCaselessCompare(nm[j - 1], n) > 0)); j--) { mt[j] = mt[j - 1]; StrCopy(nm[j], nm[j - 1]); }
    mt[j] = t; StrCopy(nm[j], n);
  }
  // who links to whom
  loadExt();
  MemSet(adj, sizeof(adj), 0);
  for (i = 0; i < nn; i++) {
    const char *p;
    char name[VNAME];
    readNote(i);
    p = text;
    while (nextLink(&p, name)) {
      Int16 t = findNote(name);
      if (t >= 0 && t != i) adj[i][t >> 3] |= 1 << (t & 7);
    }
    if (StrLen(text) > 800) text[800] = 0;
    mentions(i, text);
  }
  for (i = 0; i < nx; i++) mentions(nn + i, xpool + ext[i].txt);
  for (i = 0; i < nn; i++) {
    outN[i] = inN[i] = 0;
    for (k = 0; k < nn; k++) { if (ADJ(i, k)) outN[i]++; if (ADJ(k, i)) inN[i]++; }
  }
}

static void applyFilter(void) {
  UInt16 i;
  nshown = 0;
  for (i = 0; i < nn; i++) {
    if (filter[0]) {   // the title, or the text, holds the words
      char p[80];
      Boolean hit = false;
      UInt16 n = StrLen(filter), l;
      const char *t;
      notePath(nm[i], p);
      readFileAt(p, text, TEXTMAX + 1);
      for (t = nm[i], l = StrLen(t); l >= n && !hit; t++, l--) if (!StrNCaselessCompare(t, filter, n)) hit = true;
      for (t = text, l = StrLen(t); l >= n && !hit; t++, l--) if (!StrNCaselessCompare(t, filter, n)) hit = true;
      if (!hit) continue;
    }
    shown[nshown++] = i;
  }
  if (listTop >= nshown) listTop = 0;
}

// ------------------------------------------------------------------ dialogs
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
    for (; s && *s && n < room - 1; s++) out[n++] = (*s == '\n' || *s == '/' || *s == '\\' || *s == ':') ? ' ' : *s;
    while (n && out[n - 1] == ' ') n--;
    out[n] = 0;
  }
  FrmDeleteForm(frm);
  FrmSetActiveForm(old);
  WinSetCoordinateSystem(prev);
  return ok;
}

// the editor: the whole screen, the text in one field with a scroll bar. Returns 1 saved (text in buf),
// 2 delete, 0 cancelled.
static char *editBuf;
static void editBar(FormType *frm) {
  FieldType *f = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, EditField));
  UInt16 pos, h, fh;
  FldGetScrollValues(f, &pos, &h, &fh);
  SclSetScrollBar(FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, EditBar)), pos, 0, h > fh ? h - fh : 0, fh > 1 ? fh - 1 : 1);
}
static void editFit(FormType *frm) {
  RectangleType r;
  Coord gw, gh;
  UInt16 i;
  FieldType *f;
  WinGetDisplayExtent(&gw, &gh);
  RctSetRectangle(&r, 0, 0, gw, gh);
  WinSetBounds(FrmGetWindowHandle(frm), &r);
  f = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, EditField));
  FldGetBounds(f, &r);
  r.extent.x = gw - r.topLeft.x - 11;
  r.extent.y = (gh - 16 - r.topLeft.y) / 11 * 11;
  FldSetBounds(f, &r);
  i = FrmGetObjectIndex(frm, EditBar);
  r.topLeft.x = gw - 8; r.extent.x = 7;
  FrmSetObjectBounds(frm, i, &r);
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, EditOK), 1, gh - 13);
  FrmGetObjectBounds(frm, FrmGetObjectIndex(frm, EditOK), &r);
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, EditCancel), r.topLeft.x + r.extent.x + 5, gh - 13);
  FrmGetObjectBounds(frm, FrmGetObjectIndex(frm, EditCancel), &r);
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, EditDelete), r.topLeft.x + r.extent.x + 5, gh - 13);
}
static Boolean editHandler(EventType *e) {
  FormType *frm = FrmGetActiveForm();
  switch (e->eType) {
    case frmOpenEvent:
      editFit(frm);
      FrmDrawForm(frm);
      FrmSetFocus(frm, FrmGetObjectIndex(frm, EditField));
      editBar(frm);
      return true;
    case winDisplayChangedEvent:
      editFit(frm); FrmDrawForm(frm); editBar(frm);
      return true;
    case fldChangedEvent: editBar(frm); break;
    case sclRepeatEvent: {
      FieldType *f = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, EditField));
      Int16 d = e->data.sclRepeat.newValue - e->data.sclRepeat.value;
      if (d > 0) FldScrollField(f, d, winDown); else if (d < 0) FldScrollField(f, -d, winUp);
      return false;
    }
    default: break;
  }
  return false;
}
static UInt16 editNote(const char *title, Boolean canDelete) {
  FormType *frm, *old = FrmGetActiveForm();
  FieldType *fld;
  MemHandle h;
  UInt16 button, res = 0, prev = WinSetCoordinateSystem(kCoordinatesStandard);
  frm = FrmInitForm(EditForm);
  FrmSetActiveForm(frm);
  FrmSetEventHandler(frm, editHandler);
  FrmSetTitle(frm, (char *)title);
  if (!canDelete) FrmHideObject(frm, FrmGetObjectIndex(frm, EditDelete));
  fld = (FieldType *)FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, EditField));
  h = MemHandleNew(TEXTMAX + 2);
  { char *p = (char *)MemHandleLock(h);
    StrNCopy(p, editBuf, TEXTMAX); p[TEXTMAX] = 0;
    MemHandleUnlock(h); }
  FldSetTextHandle(fld, h);
  button = FrmDoDialog(frm);
  if (button == EditOK) {
    const char *s = FldGetTextPtr(fld);
    StrNCopy(editBuf, s ? s : "", TEXTMAX); editBuf[TEXTMAX] = 0;
    res = 1;
  } else if (button == EditDelete) res = 2;
  FrmDeleteForm(frm);
  FrmSetActiveForm(old);
  WinSetCoordinateSystem(prev);
  return res;
}

// ------------------------------------------------------------------ actions
static void openNote(UInt16 i) { cur = i; rowTop = 0; view = V_NOTE; }
static Int16 indexAfterReload(const char *title) { Int16 i = findNote(title); return i; }

static void editCurrent(void) {
  static char body[TEXTMAX + 4];
  char title[VNAME];
  UInt16 r;
  StrCopy(title, nm[cur]);
  readNote(cur);
  StrCopy(body, text);
  editBuf = body;
  r = editNote(title, true);
  if (r == 1) { writeNote(title, body); }
  else if (r == 2) {
    if (FrmCustomAlert(DeleteAlert, "", "", "") == 0) {
      char p[80];
      notePath(title, p);
      VFSFileDelete(vol, p);
      loadIndex(); applyFilter();
      view = V_LIST;
      return;
    }
  }
  loadIndex(); applyFilter();
  { Int16 i = indexAfterReload(title); if (i >= 0) cur = i; else view = V_LIST; }
}
static void newNote(const char *title0) {
  char title[VNAME], body[4];
  Int16 i;
  StrNCopy(title, title0, VNAME - 1); title[VNAME - 1] = 0;
  if (!title[0]) return;
  i = findNote(title);
  if (i >= 0) { openNote(i); return; }
  if (nn >= MAXN) { FrmAlert(FullAlert); return; }
  body[0] = 0;
  writeNote(title, body);
  loadIndex(); applyFilter();
  i = findNote(title);
  if (i >= 0) { openNote(i); editCurrent(); }
}
static void askNew(void) {
  char t[VNAME];
  if (askText("Title of the new note", "", t, VNAME - 2)) newNote(t);
}

// ------------------------------------------------------------------ the note page: text, links, backlinks
typedef struct { UInt8 kind; UInt16 a, b; } Row;   // 0 text (a offset, b length), 1 header (a: 0 links, 1 backlinks), 2 note (a index), 3 new note (a: missing[]), 4 hit in another app (a: ext[])
static Row rows[MAXROWS];
static UInt16 nrows;
static char missing[8][VNAME];
static UInt16 nmissing;

static void addRow(UInt8 kind, UInt16 a, UInt16 b) { if (nrows < MAXROWS) { rows[nrows].kind = kind; rows[nrows].a = a; rows[nrows].b = b; nrows++; } }

static void buildRows(void) {
  UInt16 i, start = 0, n = StrLen(text), limit = W - 24, pos, lastSp = 0;
  Boolean hasSp = false, any;
  Coord w = 0;
  const char *p;
  char name[VNAME];
  FontID old = FntSetFont(stdFont);
  nrows = 0; nmissing = 0;
  for (pos = 0; pos <= n; pos++) {
    char c = text[pos];
    if (pos == n || c == '\n') { addRow(0, start, pos - start); start = pos + 1; w = 0; hasSp = false; continue; }
    w += FntCharWidth(c);
    if (c == ' ') { lastSp = pos; hasSp = true; }
    if (w > limit) {
      UInt16 brk = hasSp && lastSp > start ? lastSp : pos;
      addRow(0, start, brk - start);
      start = (hasSp && lastSp > start) ? lastSp + 1 : pos;
      pos = start - 1; w = 0; hasSp = false;
    }
  }
  FntSetFont(old);
  while (nrows > 0 && rows[nrows - 1].kind == 0 && rows[nrows - 1].b == 0) nrows--;   // blank lines at the end
  // links: the notes this one links to, and the titles that don't exist yet
  any = false;
  for (i = 0; i < nn; i++) if (ADJ(cur, i)) any = true;
  p = text;
  while (nextLink(&p, name)) if (findNote(name) < 0 && nmissing < 8) {
    UInt16 k;
    for (k = 0; k < nmissing; k++) if (!StrCaselessCompare(missing[k], name)) break;
    if (k == nmissing) { StrCopy(missing[nmissing++], name); any = true; }
  }
  if (any) {
    addRow(1, 0, 0);
    for (i = 0; i < nn; i++) if (ADJ(cur, i)) addRow(2, i, 0);
    for (i = 0; i < nmissing; i++) addRow(3, i, 0);
  }
  any = false;
  for (i = 0; i < nn; i++) if (ADJ(i, cur)) any = true;
  if (any) {
    addRow(1, 1, 0);
    for (i = 0; i < nn; i++) if (ADJ(i, cur)) addRow(2, i, 0);
  }
  any = false;
  for (i = 0; i < nx; i++) if (ADJ(cur, nn + i) || ADJ(nn + i, cur)) any = true;
  if (any) {
    addRow(1, 2, 0);
    for (i = 0; i < nx; i++) if (ADJ(cur, nn + i) || ADJ(nn + i, cur)) addRow(4, i, 0);
  }
}

static void dateText(UInt32 t, char *out) {
  static const char *mon[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
  DateTimeType d;
  if (!t) { StrCopy(out, ""); return; }
  TimSecondsToDateTime(t, &d);
  StrPrintF(out, "%d %s", d.day, mon[(d.month + 11) % 12]);
}

static void rule(Coord y) { Coord x; for (x = 8; x < W - 8; x += 4) WinDrawPixel(x, y); }

static void drawList(void) {
  UInt16 i, per, shownRows;
  Coord y, rowH = 54, by = H - 40;
  char s[64], d[16];
  const char *labels[3];
  UInt16 ids[3];
  StrPrintF(s, "%u notes", nn);
  kTitle("Knowledge", filter[0] ? filter : s);
  per = (by - 6 - (KTITLE + 4)) / rowH;
  if (per < 1) per = 1;
  if (listTop + per > nshown && nshown > per) listTop = nshown - per;
  y = KTITLE + 4;
  shownRows = 0;
  for (i = listTop; i < nshown && shownRows < per; i++, shownRows++) {
    UInt16 k = shown[i];
    kText(nm[k], 12, y + 5, boldFont, false);
    dateText(mt[k], d);
    StrPrintF(s, "%s  %u links, %u linked here", d, outN[k], inN[k]);
    kText(s, 12, y + 28, stdFont, false);
    rule(y + rowH - 3);
    kAdd(B_ROW + shownRows, "", 0, y, W, rowH);
    y += rowH;
  }
  if (!nshown) kText(filter[0] ? "No note has these words." : "No notes yet. Tap New.", 12, KTITLE + 14, stdFont, false);
  ids[0] = B_NEW; labels[0] = "New";
  ids[1] = filter[0] ? B_CLEAR : B_SEARCH; labels[1] = filter[0] ? "Clear" : "Search";
  kRow(8, by, 32, boldFont, ids, labels, 2);
  if (nshown > per) {
    kAdd(B_UP, "^", W - 8 - 44 - KGAP - 44, by, 44, 32); kAdd(B_DOWN, "v", W - 8 - 44, by, 44, 32);
  }
  { UInt16 k; for (k = 0; k < nkb; k++) if (kb[k].id >= B_NEW && kb[k].id < B_NOTE) kDrawButton(&kb[k], boldFont); }
}

static void drawNote(void) {
  UInt16 i;
  Coord y = KTITLE + 6, by = H - 40;
  const char *labels[3] = { "Back", "Edit", "Graph" };
  UInt16 ids[3] = { B_BACK, B_EDIT, B_GRAPH };
  kTitle(nm[cur], NULL);
  for (i = rowTop; i < nrows; i++) {
    Row *r = &rows[i];
    Coord h = r->kind == 1 ? 30 : r->kind == 0 ? 24 : 36;
    if (y + h > by - 4) break;
    if (r->kind == 0) {
      char line[80];
      UInt16 n = r->b < sizeof(line) - 1 ? r->b : sizeof(line) - 1;
      MemMove(line, text + r->a, n); line[n] = 0;
      kText(line, 12, y + 2, stdFont, false);
    } else if (r->kind == 1) {
      kFill(8, y + 4, W - 16, 2, true);
      kText(r->a == 2 ? "ELSEWHERE" : r->a ? "LINKED FROM" : "LINKS TO", 12, y + 8, boldFont, false);
    } else if (r->kind == 4) {
      Ext *x = &ext[r->a];
      kText(x->app, 20, y + 6, boldFont, false);
      kText(x->label, 20 + kTextW(x->app, boldFont) + 10, y + 8, stdFont, false);
      rule(y + h - 2);
      kAdd(B_NOTE + i, "", 0, y, W, h);
    } else {
      const char *t = r->kind == 2 ? nm[r->a] : missing[r->a];
      kText(t, 20, y + 6, boldFont, false);
      if (r->kind == 3) kText("(new)", W - 12 - kTextW("(new)", stdFont), y + 8, stdFont, false);
      else { char c[24]; StrPrintF(c, "%u links", outN[r->a]); kText(c, W - 12 - kTextW(c, stdFont), y + 8, stdFont, false); }
      rule(y + h - 2);
      kAdd(B_NOTE + i, "", 0, y, W, h);
    }
    y += h;
  }
  if (!nrows) kText("Empty. Tap Edit, and write [[Title]] to link to another note.", 12, y + 4, stdFont, false);
  kRow(8, by, 32, boldFont, ids, labels, 3);
  if (rowTop > 0 || i < nrows) { kAdd(B_UP, "^", W - 8 - 44 - KGAP - 44, by, 44, 32); kAdd(B_DOWN, "v", W - 8 - 44, by, 44, 32); }
  { UInt16 k; for (k = 0; k < nkb; k++) if (kb[k].id < B_NOTE) kDrawButton(&kb[k], boldFont); }
}

// ------------------------------------------------------------------ the graph: one note and its neighbours in one or two steps
static UInt16 gnode[MAXG], gring[MAXG], gpar[MAXG], ng;
static Coord gx[MAXG], gy[MAXG];

static Boolean gHas(UInt16 n) { UInt16 i; for (i = 0; i < ng; i++) if (gnode[i] == n) return true; return false; }
static void gPlace(void) {
  UInt16 i, n1 = 0, n2 = 0, a1 = 0, a2 = 0;
  Coord cx = W / 2, cy = (KTITLE + (H - 48)) / 2, aw = W / 2 - 56, ah = (H - 48 - KTITLE) / 2 - 36;
  Coord rmax = aw < ah ? aw : ah;
  Coord r1 = gsteps == 1 ? rmax * 3 / 4 : rmax * 8 / 15, r2 = rmax;
  ng = 0;
  gnode[ng] = gc; gring[ng] = 0; gpar[ng] = 0; ng++;
  for (i = 0; i < NV && ng < 9; i++) if (i != gc && (ADJ(gc, i) || ADJ(i, gc))) { gnode[ng] = i; gring[ng] = 1; gpar[ng] = 0; ng++; }
  n1 = ng - 1;
  if (gsteps == 2) {
    UInt16 k, j;
    for (k = 1; k <= n1; k++)
      for (j = 0; j < NV && ng < MAXG; j++)
        if (!gHas(j) && (ADJ(gnode[k], j) || ADJ(j, gnode[k]))) { gnode[ng] = j; gring[ng] = 2; gpar[ng] = k; ng++; }
  }
  n2 = ng - 1 - n1;
  gx[0] = cx; gy[0] = cy;
  for (i = 1; i < ng; i++) {
    Int32 ang;
    if (gring[i] == 1) { ang = -64 + (Int32)(a1++) * 256 / (n1 ? n1 : 1); gx[i] = cx + (Int32)r1 * artC(ang) / 127; gy[i] = cy + (Int32)r1 * artS(ang) / 127; }
    else { ang = -64 + 128 / (n2 ? n2 : 1) + (Int32)(a2++) * 256 / (n2 ? n2 : 1); gx[i] = cx + (Int32)r2 * artC(ang) / 127; gy[i] = cy + (Int32)r2 * artS(ang) / 127; }
  }
}
static void dot(Coord x, Coord y, Coord r, Boolean solid) {
  RectangleType o, in;
  RctSetRectangle(&o, x - r, y - r, 2 * r, 2 * r);
  WinDrawRectangle(&o, r);
  if (!solid) { RctSetRectangle(&in, x - r + 3, y - r + 3, 2 * r - 6, 2 * r - 6); WinEraseRectangle(&in, r - 3); }
}
static void box(Coord x, Coord y, Coord r, Boolean solid) {   // a square with soft corners: a place in another app
  RectangleType o, in;
  RctSetRectangle(&o, x - r, y - r, 2 * r, 2 * r);
  WinDrawRectangle(&o, 3);
  if (!solid) { RctSetRectangle(&in, x - r + 3, y - r + 3, 2 * r - 6, 2 * r - 6); WinEraseRectangle(&in, 1); }
}
static void drawGraph(void) {
  UInt16 i;
  Coord by = H - 40;
  const char *labels[3];
  UInt16 ids[3] = { B_BACK, B_OPEN, B_STEPS };
  kTitle("Graph", gsteps == 1 ? "1 step" : "2 steps");
  gPlace();
  for (i = 1; i < ng; i++) {   // lines first
    Coord x1 = gring[i] == 1 ? gx[0] : gx[gpar[i]], y1 = gring[i] == 1 ? gy[0] : gy[gpar[i]];
    WinDrawLine(x1, y1, gx[i], gy[i]);
    if (gring[i] == 1) { WinDrawLine(x1 + 1, y1, gx[i] + 1, gy[i]); WinDrawLine(x1, y1 + 1, gx[i], gy[i] + 1); }
  }
  for (i = 0; i < ng; i++) {
    Coord r = i == 0 ? 20 : gring[i] == 1 ? 14 : 9;
    char lab[20];
    Boolean other = gnode[i] >= nn;
    char full[VNAME + 14];
    const char *name = nodeTitle(gnode[i]);
    if (other) { StrPrintF(full, "%s %s", ext[gnode[i] - nn].app, name); name = full; }
    UInt16 n = StrLen(name);
    if (other) box(gx[i], gy[i], r - 2, false); else dot(gx[i], gy[i], r, i == 0);
    StrNCopy(lab, name, 17); lab[17] = 0; if (n > 17) { lab[15] = '.'; lab[16] = '.'; }
    { FontID f = gring[i] == 2 ? stdFont : boldFont;
      Coord tw = kTextW(lab, f), tx = gx[i] - tw / 2;
      if (tx < 4) tx = 4;
      if (tx + tw > W - 4) tx = W - 4 - tw;
      Coord ty = (i && gy[i] < gy[0]) ? gy[i] - r - 24 : gy[i] + r + 2;
      { RectangleType bg; RctSetRectangle(&bg, tx - 2, ty - 1, tw + 4, 22); WinEraseRectangle(&bg, 0); }
      kText(lab, tx, ty, f, false); }
    kAdd(B_NODE + i, "", gx[i] - 36, gy[i] - 36, 72, 72);
  }
  if (ng == 1) kText("No links yet. Write [[Title]] in a note.", 12, KTITLE + 12, stdFont, false);
  labels[0] = "Back"; labels[1] = "Open"; labels[2] = gsteps == 1 ? "2 steps" : "1 step";
  kRow(8, by, 32, boldFont, ids, labels, 3);
  { UInt16 k; for (k = 0; k < nkb; k++) if (kb[k].id < B_NOTE) kDrawButton(&kb[k], boldFont); }
}

static void draw(void) {
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  if (view == V_LIST) drawList();
  else if (view == V_NOTE) { readNote(cur); buildRows(); drawNote(); }
  else drawGraph();
}

static Boolean handler(EventType *e) {
  switch (e->eType) {
    case frmOpenEvent: FrmDrawForm(FrmGetActiveForm()); draw(); return true;
    case frmUpdateEvent: case winDisplayChangedEvent: draw(); return true;
    case penDownEvent: {
      KButton *b = kHit(e->screenX, e->screenY);
      UInt16 id;
      if (!b) return false;
      id = b->id;
      if (id == B_NEW) { askNew(); }
      else if (id == B_SEARCH) {
        char t[VNAME];
        if (askText("Find in titles and text", filter, t, VNAME - 2)) { StrCopy(filter, t); listTop = 0; applyFilter(); }
      }
      else if (id == B_CLEAR) { filter[0] = 0; listTop = 0; applyFilter(); }
      else if (id == B_UP) { if (view == V_LIST) listTop = listTop > 5 ? listTop - 5 : 0; else rowTop = rowTop > 5 ? rowTop - 5 : 0; }
      else if (id == B_DOWN) { if (view == V_LIST) listTop += 5; else if (rowTop + 5 < nrows) rowTop += 5; }
      else if (id == B_BACK) { view = view == V_GRAPH ? V_NOTE : V_LIST; rowTop = 0; }
      else if (id == B_EDIT) { editCurrent(); }
      else if (id == B_GRAPH) { gc = cur; view = V_GRAPH; }
      else if (id == B_OPEN) { if (gc < nn) { cur = gc; rowTop = 0; view = V_NOTE; } else launchApp(ext[gc - nn].creator); }
      else if (id == B_STEPS) gsteps = gsteps == 1 ? 2 : 1;
      else if (id >= B_NODE) {
        if (id - B_NODE < ng) gc = gnode[id - B_NODE];
      }
      else if (id >= B_ROW) { UInt16 k = listTop + (id - B_ROW); if (k < nshown) openNote(shown[k]); }
      else if (id >= B_NOTE) {
        Row *r = &rows[id - B_NOTE];
        if (id - B_NOTE < nrows) {
          if (r->kind == 2) openNote(r->a);
          else if (r->kind == 4) { if (r->a < nx) launchApp(ext[r->a].creator); }
          else if (r->kind == 3) { char t[VNAME]; StrCopy(t, missing[r->a]); newNote(t); }
        }
      }
      draw();
      return true;
    }
    default: return false;
  }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 err;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  loadIndex();
  applyFilter();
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
