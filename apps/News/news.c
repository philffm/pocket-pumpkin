// News: headlines and articles from FreshRSS, Miniflux or another Fever API server (design "RSS A").
// The network side is rss.sh (started by run.sh); the password stays in /mnt/us/rss.conf.
// Files in /PALM/News: request (commands, written here), done, status, feeds.json, unread.json, saved.json.
// The JSON is read here with a small scanner: Fever answers are flat lists of objects.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#include "language.h"   // from PumpkinOS libpumpkin: the Unicode plug-in (apps/Unicode), when it is installed

#define CREATOR 'Knws'
#define BASE "/PALM/News"
#define MAXI 80
#define MAXF 64

typedef struct { UInt32 id, feed, time; Boolean read, saved; char title[100]; const char *html; } Item;   // html: in the file buffer, still JSON-escaped
typedef struct { UInt32 id; char title[32]; } Feed;
static Item items[MAXI];
static Feed feeds[MAXF];
static UInt16 nitems, nfeeds, tab, page, pages, shown[MAXI], nshown;
static char *bufs[3];
static UInt16 vol = 0xffff;
static char status[64];
static const char *tabs[3] = { "Unread", "Starred", "All" };
static Coord rowH = 62, listTop;

// ------------------------------------------------------------------ text: JSON strings, UTF-8, HTML
static UInt8 cp1252(UInt32 u) {   // a Unicode letter to Windows-1252, '?' when Palm has none
  static const UInt16 hi[] = { 0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
                               0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178 };
  UInt16 i;
  if (u < 0x80 || (u >= 0xA0 && u <= 0xFF)) return (UInt8)u;
  for (i = 0; i < 32; i++) if (hi[i] == u) return (UInt8)(0x80 + i);
  return '?';
}
static Boolean u8;   // the Unicode plug-in is on: texts stay UTF-8 (Asian scripts, Cyrillic, ...)
// the text for one Unicode character at w: Windows-1252 without the plug-in, else UTF-8 (beyond the BMP only '?', joiners and surrogates go); returns the bytes written
static UInt16 putU(char *w, UInt32 u) {
  if (!u8) { w[0] = (char)cp1252(u); return 1; }
  if (u < 0x80) { w[0] = (char)u; return 1; }
  if (u < 0x800) { w[0] = (char)(0xC0 | (u >> 6)); w[1] = (char)(0x80 | (u & 0x3F)); return 2; }
  if (u >= 0xD800 && u < 0xDC00) { w[0] = '?'; return 1; }   // the first half of a pair: an emoji, or another character beyond the BMP
  if ((u >= 0xDC00 && u < 0xE000) || u == 0x200B || u == 0x200C || u == 0x200D || u == 0xFE0F || u == 0xFEFF) return 0;
  if (u >= 0x10000) { w[0] = '?'; return 1; }
  w[0] = (char)(0xE0 | (u >> 12)); w[1] = (char)(0x80 | ((u >> 6) & 0x3F)); w[2] = (char)(0x80 | (u & 0x3F)); return 3;
}
// a JSON string at p (just after the opening quote) into out, as Windows-1252; returns the char after the closing quote
static const char *jstr(const char *p, char *out, UInt32 max) {
  UInt32 n = 0, u;
  while (*p && *p != '"') {
    if (*p == '\\' && p[1]) {
      p++;
      switch (*p) {
        case 'n': u = '\n'; p++; break;
        case 't': u = ' '; p++; break;
        case 'r': u = ' '; p++; break;
        case 'u': { UInt16 k; u = 0; p++; for (k = 0; k < 4 && *p; k++, p++) u = u * 16 + (*p >= 'a' ? *p - 'a' + 10 : *p >= 'A' ? *p - 'A' + 10 : *p - '0'); break; }
        default: u = (UInt8)*p++; break;
      }
    } else if (((UInt8)*p & 0xE0) == 0xC0 && p[1]) { u = (((UInt8)p[0] & 0x1F) << 6) | ((UInt8)p[1] & 0x3F); p += 2; }
    else if (((UInt8)*p & 0xF0) == 0xE0 && p[1] && p[2]) { u = (((UInt8)p[0] & 0x0F) << 12) | (((UInt8)p[1] & 0x3F) << 6) | ((UInt8)p[2] & 0x3F); p += 3; }
    else if (((UInt8)*p & 0xF8) == 0xF0) { u = '?'; p += 4; }
    else u = (UInt8)*p++;
    { char b[4]; UInt16 k = putU(b, u), j; if (n + k < max) for (j = 0; j < k; j++) out[n++] = b[j]; }
  }
  if (max) out[n] = 0;
  return *p == '"' ? p + 1 : p;
}
// HTML to plain text in place: tags dropped, paragraphs and line breaks as blank lines, entities decoded
static void htmlText(char *s) {
  char *r = s, *w = s;
  Boolean nl = true;
  while (*r) {
    if (*r == '<') {
      Boolean block = !StrNCaselessCompare(r, "<p", 2) || !StrNCaselessCompare(r, "<br", 3) || !StrNCaselessCompare(r, "</p", 3) ||
                      !StrNCaselessCompare(r, "<li", 3) || !StrNCaselessCompare(r, "<h", 2) || !StrNCaselessCompare(r, "</h", 3) || !StrNCaselessCompare(r, "<div", 4);
      if (!StrNCaselessCompare(r, "<li", 3)) { if (!nl) *w++ = '\n'; if (u8) { *w++ = '\xC2'; *w++ = '\xB7'; } else *w++ = '\x95'; *w++ = ' '; nl = false; }
      else if (block && !nl) { *w++ = '\n'; nl = true; }
      while (*r && *r != '>') r++;
      if (*r) r++;
      continue;
    }
    if (*r == '&') {
      const char *e = r + 1;
      char c = 0;
      if (!StrNCompare(e, "amp;", 4)) { c = '&'; r += 5; } else if (!StrNCompare(e, "lt;", 3)) { c = '<'; r += 4; }
      else if (!StrNCompare(e, "gt;", 3)) { c = '>'; r += 4; } else if (!StrNCompare(e, "quot;", 5)) { c = '"'; r += 6; }
      else if (!StrNCompare(e, "nbsp;", 5)) { c = ' '; r += 6; } else if (!StrNCompare(e, "#39;", 4)) { c = '\''; r += 5; }
      else if (*e == '#') { UInt32 u = 0; e++; if (*e == 'x') { e++; while ((*e >= '0' && *e <= '9') || (*e >= 'a' && *e <= 'f')) { u = u * 16 + (*e >= 'a' ? *e - 'a' + 10 : *e - '0'); e++; } }
                            else while (*e >= '0' && *e <= '9') u = u * 10 + (*e++ - '0');
                            if (*e == ';') { UInt16 k = putU(w, u); w += k; if (k) nl = false; r = (char *)e + 1; continue; } }
      if (c) { *w++ = c; nl = false; continue; }
    }
    if (*r == '\n' || *r == '\r' || *r == '\t') { if (!nl && w > s && w[-1] != ' ') *w++ = ' '; r++; continue; }
    *w++ = *r++;
    nl = false;
  }
  *w = 0;
}

// ------------------------------------------------------------------ files
static char *readAll(const char *path) {
  FileRef f;
  UInt32 size = 0, got = 0;
  char *p;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if ((p = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, p, &got); p[got] = 0; }
  VFSFileClose(f);
  return p;
}
static void writeText(const char *path, const char *t) {
  FileRef f;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  VFSFileDelete(vol, path);
  if (VFSFileCreate(vol, path) == errNone && VFSFileOpen(vol, path, vfsModeWrite, &f) == errNone) { VFSFileWrite(f, StrLen(t), t, NULL); VFSFileClose(f); }
}
static Boolean exists(const char *path) { FileRef f; if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return false; VFSFileClose(f); return true; }

// the value after "key" (spaces and the colon skipped) inside one object, from p to end, or NULL
static const char *jval(const char *p, const char *end, const char *key) {
  char k[24];
  const char *q;
  StrPrintF(k, "\"%s\"", key);
  for (q = p; (q = StrStr(q, k)) != NULL && q < end; q += StrLen(k)) {
    const char *v = q + StrLen(k);
    while (*v == ' ') v++;
    if (*v != ':') continue;   // the same word as a value, not a key
    v++;
    while (*v == ' ') v++;
    return v;
  }
  return NULL;
}
// a number after "key": inside one object (from p to end)
static UInt32 jnum(const char *p, const char *end, const char *key) {
  const char *q = jval(p, end, key);
  UInt32 v = 0;
  if (!q) return 0;
  while (*q == '"') q++;
  while (*q >= '0' && *q <= '9') v = v * 10 + (*q++ - '0');
  return v;
}
static const char *jfind(const char *p, const char *end, const char *key) {   // just after "key":" or NULL
  const char *q = jval(p, end, key);
  return q && *q == '"' ? q + 1 : NULL;
}
static const char *objEnd(const char *p) {   // the closing brace of the object starting at p (strings skipped)
  Int16 depth = 0;
  for (; *p; p++) {
    if (*p == '"') { for (p++; *p && *p != '"'; p++) if (*p == '\\' && p[1]) p++; continue; }
    if (*p == '{') depth++;
    else if (*p == '}' && --depth == 0) return p;
  }
  return p;
}

static void parseItems(char *buf, Boolean saved) {
  const char *p = jval(buf, buf + StrLen(buf), "items");
  if (!p || *p != '[') return;
  for (p++; *p && *p != ']'; ) {
    const char *e, *t;
    UInt32 id;
    UInt16 i;
    while (*p && *p != '{' && *p != ']') p++;
    if (*p != '{') break;
    e = objEnd(p);
    id = jnum(p, e, "id");
    for (i = 0; i < nitems && items[i].id != id; i++) ;
    if (i == nitems && nitems < MAXI) {
      Item *it = &items[nitems++];
      it->id = id; it->feed = jnum(p, e, "feed_id"); it->time = jnum(p, e, "created_on_time");
      it->read = jnum(p, e, "is_read") != 0; it->saved = jnum(p, e, "is_saved") != 0;
      if ((t = jfind(p, e, "title")) != NULL) jstr(t, it->title, sizeof(it->title)); else it->title[0] = 0;
      it->html = jfind(p, e, "html");
    } else if (i < nitems && saved) items[i].saved = true;
    p = e + 1;
  }
}

static void load(void) {
  char *p;
  UInt16 i;
  for (i = 0; i < 3; i++) if (bufs[i]) { MemPtrFree(bufs[i]); bufs[i] = NULL; }
  nitems = nfeeds = 0;
  if ((bufs[0] = readAll(BASE "/feeds.json")) != NULL && (p = (char *)jval(bufs[0], bufs[0] + StrLen(bufs[0]), "feeds")) != NULL && *p == '[') {
    for (p++; *p && *p != ']' && nfeeds < MAXF; ) {
      const char *e, *t;
      while (*p && *p != '{' && *p != ']') p++;
      if (*p != '{') break;
      e = objEnd(p);
      feeds[nfeeds].id = jnum(p, e, "id");
      if ((t = jfind(p, e, "title")) != NULL) jstr(t, feeds[nfeeds].title, sizeof(feeds[nfeeds].title)); else feeds[nfeeds].title[0] = 0;
      nfeeds++;
      p = (char *)e + 1;
    }
  }
  if ((bufs[1] = readAll(BASE "/unread.json")) != NULL) parseItems(bufs[1], false);
  if ((bufs[2] = readAll(BASE "/saved.json")) != NULL) parseItems(bufs[2], true);
  { char *st = readAll(BASE "/status");
    status[0] = 0;
    if (st) { Char *nl = StrChr(st, '\n'); if (nl) *nl = 0; StrNCopy(status, st, sizeof(status) - 1); status[sizeof(status) - 1] = 0; MemPtrFree(st); } }
}

static const char *feedName(UInt32 id) { UInt16 i; for (i = 0; i < nfeeds; i++) if (feeds[i].id == id) return feeds[i].title; return ""; }

static void age(UInt32 t, char *out) {   // Fever times are Unix seconds
  Int32 off = (Int32)PrefGetPreference(prefTimeZone) * 60 + (Int32)PrefGetPreference(prefDaylightSavingAdjustment) * 60;   // minutes east of UTC
  UInt32 now = (UInt32)((Int32)(TimGetSeconds() - 2082844800UL) - off), d;
  d = now > t ? now - t : 0;
  if (d < 3600) StrPrintF(out, "%lu min", d / 60);
  else if (d < 86400) StrPrintF(out, "%lu h", d / 3600);
  else StrPrintF(out, "%lu d", d / 86400);
}

// ------------------------------------------------------------------ talking to rss.sh
static void queue(const char *line) {   // one more line for rss.sh, behind the ones it has not taken yet (a refresh must not wipe queued read marks)
  char *old = readAll(BASE "/request"), *all;
  if ((all = MemPtrNew((old ? StrLen(old) : 0) + StrLen(line) + 1)) == NULL) { if (old) MemPtrFree(old); return; }
  StrCopy(all, old ? old : ""); StrCat(all, line);
  writeText(BASE "/request", all);
  MemPtrFree(all);
  if (old) MemPtrFree(old);
}
static void request(const char *cmd, Boolean wait) {
  queue(cmd);
  if (!wait) return;
  { UInt32 t0 = TimGetSeconds();
    VFSFileDelete(vol, BASE "/done");
    while (!exists(BASE "/done") && TimGetSeconds() - t0 < 90) {
      kFill(0, H - 40, W, 40, false);
      kText("Fetching the news...", 12, H - 34, stdFont, false);
      SysTaskDelay(SysTicksPerSecond() / 2);
    }
    VFSFileDelete(vol, BASE "/done"); }
}
static void mark(Item *it, const char *as) {   // queued for rss.sh, which handles it when it next looks
  char cmd[40];
  StrPrintF(cmd, "%s %lu\n", as, it->id);
  queue(cmd);
}

// ------------------------------------------------------------------ list
static void filter(void) {
  UInt16 i, j, k;
  nshown = 0;
  for (i = 0; i < nitems; i++)
    if (tab == 2 || (tab == 0 && !items[i].read) || (tab == 1 && items[i].saved)) shown[nshown++] = i;
  for (i = 1; i < nshown; i++) {   // newest first
    k = shown[i];
    for (j = i; j > 0 && items[shown[j - 1]].time < items[k].time; j--) shown[j] = shown[j - 1];
    shown[j] = k;
  }
}
static UInt16 perPage(void) { return (UInt16)((H - listTop - 48) / rowH); }

static void drawList(void) {
  UInt16 i, pp;
  Coord y, x, w;
  char top[32], sub[64], a[12];
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  filter();
  { UInt16 un = 0; for (i = 0; i < nitems; i++) if (!items[i].read) un++; StrPrintF(top, "%u new", un); }
  kTitle("News", top);
  w = (W - 16) / 3;
  for (i = 0; i < 3; i++) { KButton *b = kAdd(100 + i, tabs[i], 8 + i * w, KTITLE + 8, w - 6, 30); b->on = i == tab; kDrawButton(b, boldFont); }
  listTop = KTITLE + 48;
  pp = perPage();
  pages = nshown ? (nshown + pp - 1) / pp : 1;
  if (page >= pages) page = pages - 1;
  y = listTop;
  if (nshown == 0) kText(nitems ? "Nothing here." : "Tap Refresh to fetch the news.", 12, y + 10, stdFont, false);
  for (i = page * pp; i < nshown && i < (page + 1) * pp; i++) {
    Item *it = &items[shown[i]];
    x = 12;
    if (!it->read) { kFill(12, y + 12, 10, 10, true); x = 30; }
    FntSetFont(boldFont);
    WinDrawTruncChars(it->title, StrLen(it->title), x, y + 6, W - x - 12);
    age(it->time, a);
    StrPrintF(sub, "%s \xB7 %s%s", feedName(it->feed), a, it->saved ? " \xB7 \x95 starred" : "");
    kText(sub, x, y + 32, stdFont, false);
    for (x = 8; x < W - 8; x += 6) WinDrawPixel(x, y + rowH - 3);
    y += rowH;
  }
  { KButton *b = kAdd(200, "Refresh", 8, H - 42, 100, 34); kDrawButton(b, boldFont); }
  if (pages > 1) {
    KButton *b;
    char pg[12];
    b = kAdd(201, "<", W - 170, H - 42, 40, 34); kDrawButton(b, boldFont);
    StrPrintF(pg, "%u/%u", page + 1, pages); kText(pg, W - 122, H - 36, boldFont, false);
    b = kAdd(202, ">", W - 56, H - 42, 40, 34); kDrawButton(b, boldFont);
  }
  if (!StrNCompare(status, "error", 5)) kText("Server error", 120, H - 36, stdFont, false);
}

// ------------------------------------------------------------------ reader
static char *text;            // the open article as plain text
static Item *openItem;
static UInt16 rpage, rpages, rstart[200];

static void paginate(Coord top) {
  const char *p = text;
  Coord y = top, lh;
  FntSetFont(largeFont);
  lh = FntLineHeight();
  rpages = 1; rstart[0] = 0;
  while (*p && rpages < 200) {
    UInt16 n = FntWordWrap(p, W - 32);
    if (n == 0) n = 1;
    if (y + lh > H - 50) { rstart[rpages++] = (UInt16)(p - text); y = KTITLE + 12; }
    y += lh;
    p += n;
    while (*p == ' ') p++;
  }
}

static void drawReader(void) {
  const char *p;
  Coord y, lh, end;
  char top[16], meta[64], a[12];
  KButton *b;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  StrPrintF(top, "%u / %u", rpage + 1, rpages);
  kTitle(feedName(openItem->feed)[0] ? feedName(openItem->feed) : "News", top);
  y = KTITLE + 12;
  if (rpage == 0) {   // the title and its line on the first page
    const char *t = openItem->title;
    FntSetFont(largeBoldFont);
    while (*t) { UInt16 n = FntWordWrap(t, W - 32); WinDrawChars(t, n, 16, y); y += FntLineHeight(); t += n ? n : 1; while (*t == ' ') t++; }
    age(openItem->time, a);
    StrPrintF(meta, "%s ago%s", a, openItem->saved ? " \xB7 starred" : "");
    kText(meta, 16, y + 4, stdFont, false);
    y += 34;
  }
  FntSetFont(largeFont);
  lh = FntLineHeight();
  p = text + rstart[rpage];
  end = rpage + 1 < rpages ? rstart[rpage + 1] : StrLen(text);
  while (*p && p < text + end && y + lh <= H - 50) {
    UInt16 n = FntWordWrap(p, W - 32), k = n;
    while (k > 0 && (p[k - 1] == '\n' || p[k - 1] == ' ')) k--;
    WinDrawChars(p, k, 16, y);
    y += lh;
    p += n ? n : 1;
    while (*p == ' ') p++;   // a wrapped line starts at its word
  }
  b = kAdd(300, "Back", 8, H - 42, 80, 34); kDrawButton(b, boldFont);
  b = kAdd(301, openItem->saved ? "Starred" : "Star", 96, H - 42, 100, 34); b->inv = openItem->saved; kDrawButton(b, boldFont);
  b = kAdd(302, "<", W - 130, H - 42, 50, 34); kDrawButton(b, boldFont);
  b = kAdd(303, ">", W - 66, H - 42, 50, 34); b->inv = true; kDrawButton(b, boldFont);
}

static void openArticle(Item *it) {
  UInt32 n;
  char *tmp;
  const char *q;
  openItem = it;
  if (!it->html) return;
  for (q = it->html, n = 0; *q && *q != '"'; q++, n++) if (*q == '\\' && q[1]) { q++; n++; }   // its JSON length
  if (text) MemPtrFree(text);
  if ((text = MemPtrNew(n + 2)) == NULL) return;
  jstr(it->html, text, n + 1);
  htmlText(text);
  tmp = text;
  while (*tmp == '\n' || *tmp == ' ') tmp++;
  if (tmp != text) MemMove(text, tmp, StrLen(tmp) + 1);
  rpage = 0;
  paginate(KTITLE + 12 + 120);   // the first page starts lower, under the title (an estimate is enough)
  if (!it->read) { it->read = true; mark(it, "read"); }
  drawReader();
}

// ------------------------------------------------------------------ feeds (no server): PALM/News/feeds.txt
// One address a line; rss.sh writes three to start with. The menu shows them in a list with "Add a feed..."
// at the end; picking one offers to remove it.
#define MAXFEEDS 24
static void feedsMenu(void) {
  char *data = readAll(BASE "/feeds.txt"), *lines[MAXFEEDS + 1], *labels[MAXFEEDS + 1], *p, url[200];
  UInt16 n = 0, i, prev;
  Int16 sel;
  FormType *frm = FrmGetActiveForm();
  ListType *l = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, FeedList));
  for (p = data; p && *p && n < MAXFEEDS; ) {   // the lines, and short labels: host and path, without https://
    char *e = p;
    while (*e && *e != '\n') e++;
    if (*e) *e++ = 0;
    if (!StrNCompare(p, "http", 4)) {
      char *lab = StrStr(p, "://") ? StrStr(p, "://") + 3 : p;
      lines[n] = p; labels[n] = lab; n++;
    }
    p = e;
  }
  labels[n] = "Add a feed...";
  LstSetListChoices(l, labels, n + 1);
  prev = WinSetCoordinateSystem(kCoordinatesStandard);
  { RectangleType r; Coord sw, sh;   // nearly the screen's width, below the title
    WinGetDisplayExtent(&sw, &sh);
    FrmGetObjectBounds(frm, FrmGetObjectIndex(frm, FeedList), &r);
    r.topLeft.x = 8; r.topLeft.y = 22; r.extent.x = sw - 16;
    FrmSetObjectBounds(frm, FrmGetObjectIndex(frm, FeedList), &r); }
  LstSetHeight(l, n + 1 < 9 ? n + 1 : 9);   // after the bounds: it sets the list's height
  sel = LstPopupList(l);
  WinSetCoordinateSystem(prev);
  if (sel == (Int16)n) {   // add: type its address
    url[0] = 0;
    prev = WinSetCoordinateSystem(kCoordinatesStandard);
    if (FrmCustomResponseAlert(AddFeedAlert, "", "", "", url, sizeof(url) - 1, NULL) == 0 && url[0]) {
      char *all;
      UInt16 k;
      if (StrNCompare(url, "http", 4)) { MemMove(url + 8, url, StrLen(url) + 1 > sizeof(url) - 9 ? sizeof(url) - 9 : StrLen(url) + 1); MemMove(url, "https://", 8); }
      if ((all = MemPtrNew((n + 1) * 204 + 8)) != NULL) {
        all[0] = 0;
        for (k = 0; k < n; k++) { StrCat(all, lines[k]); StrCat(all, "\n"); }
        StrCat(all, url); StrCat(all, "\n");
        writeText(BASE "/feeds.txt", all);
        MemPtrFree(all);
      }
    }
    WinSetCoordinateSystem(prev);
  } else if (sel >= 0 && sel < (Int16)n) {   // remove one
    prev = WinSetCoordinateSystem(kCoordinatesStandard);
    if (FrmCustomAlert(RemoveFeedAlert, labels[sel], "", "") == 0) {
      char *all;
      UInt16 k;
      if ((all = MemPtrNew((n + 1) * 204 + 8)) != NULL) {
        all[0] = 0;
        for (k = 0; k < n; k++) if (k != (UInt16)sel) { StrCat(all, lines[k]); StrCat(all, "\n"); }
        writeText(BASE "/feeds.txt", all);
        MemPtrFree(all);
      }
    }
    WinSetCoordinateSystem(prev);
  }
  if (data) MemPtrFree(data);
  if (sel >= 0) { request("refresh\n", true); load(); }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev, size = sizeof(tab), i;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  if (PrefGetAppPreferences(CREATOR, 0, &tab, &size, true) == noPreferenceFound || tab > 2) tab = 0;
  { language_t *ul = LanguageInit(langUTF8); if (ul) { LanguageSelect(ul); u8 = true; } }
  load();
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, evtWaitForever);
    if (kMenuOpen() && kMenu(&e)) continue;
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);   // reading: all the room for the text
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent) {
      drawList();
      if (nitems == 0) { request("refresh\n", true); load(); drawList(); }   // the first visit: fetch at once
      continue;
    }
    if (e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) { if (openItem) { paginate(KTITLE + 132); drawReader(); } else drawList(); continue; }
    if (e.eType == penDownEvent) {
      KButton *b = kHit(e.screenX, e.screenY);
      if (openItem) {   // reader: buttons, or a tap on the right / left half turns the page
        if (b && b->id == 300) { openItem = NULL; drawList(); continue; }
        if (b && b->id == 301) { openItem->saved = !openItem->saved; mark(openItem, openItem->saved ? "saved" : "unsaved"); drawReader(); continue; }
        if ((b && b->id == 303) || (!b && e.screenX > W / 2)) { if (rpage + 1 < rpages) { rpage++; drawReader(); } continue; }
        if ((b && b->id == 302) || (!b && e.screenX <= W / 2)) { if (rpage) { rpage--; drawReader(); } continue; }
        continue;
      }
      if (b && b->id >= 100 && b->id < 103) { tab = b->id - 100; page = 0; drawList(); continue; }
      if (b && b->id == 200) { request("refresh\n", true); load(); drawList(); continue; }
      if (b && b->id == 201) { if (page) page--; drawList(); continue; }
      if (b && b->id == 202) { if (page + 1 < pages) page++; drawList(); continue; }
      if (e.screenY >= listTop && e.screenY < listTop + perPage() * rowH) {
        i = page * perPage() + (e.screenY - listTop) / rowH;
        if (i < nshown) openArticle(&items[shown[i]]);
      }
      continue;
    }
    if (e.eType == keyDownEvent && openItem && (e.data.keyDown.chr == vchrPageDown || e.data.keyDown.chr == vchrPageUp)) {
      if (e.data.keyDown.chr == vchrPageDown && rpage + 1 < rpages) rpage++;
      if (e.data.keyDown.chr == vchrPageUp && rpage) rpage--;
      drawReader();
      continue;
    }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      if (e.data.menu.itemID == setupCmd) kAlert(SetupAlert);
      if (e.data.menu.itemID == feedsCmd && !openItem) feedsMenu();
      if (e.data.menu.itemID == refreshCmd) { request("refresh\n", true); load(); }
      if (e.data.menu.itemID == readAllCmd && !openItem) {
        UInt16 pp = perPage();
        for (i = page * pp; i < nshown && i < (page + 1) * pp; i++) if (!items[shown[i]].read) { items[shown[i]].read = true; mark(&items[shown[i]], "read"); }
      }
      if (openItem) drawReader(); else drawList();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  PrefSetAppPreferences(CREATOR, 0, 1, &tab, sizeof(tab), true);
  if (text) MemPtrFree(text);
  for (i = 0; i < 3; i++) if (bufs[i]) MemPtrFree(bufs[i]);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
