// khtml.h: a lean HTML reader for the apps (mail, news, read later, wiki ...). It is not a browser: no CSS, no scripts, no images.
// It keeps what makes text readable on an e-ink screen: paragraphs, headings, lists, quotes, rules, bold, links (tappable, underlined),
// "[image: alt]" for pictures with an alt text, tables as lines. Black on white, generous line spacing, text only changes at a page.
//
//   KHtml *d = khtmlNew(html, len, u8);   // parse (html: UTF-8, ends with a NUL); u8: the Unicode plug-in is on, so the text stays UTF-8 (else Windows-1252)
//   khtmlLayout(d, width, largeFont);     // wrap for this width and body font; returns the number of lines
//   n = khtmlFit(d, first, height);       // how many lines from `first` fit in `height` (never 0; keeps a heading with its text)
//   khtmlDraw(d, first, n, x, y);         // draw them; link places are remembered for khtmlLinkAt
//   url = khtmlLinkAt(d, penX, penY);     // the address of the link under the pen, or NULL
//   khtmlFree(d);
// The decoded plain text (blocks separated by NUL) is d->txt, for search or copying. Include after kui.h.
#ifndef KHTML_H
#define KHTML_H

#define KH_MAXBLK 3000
#define KH_MAXLN  7000
#define KH_MAXCHG 5000
#ifndef KH_MAXURL
#define KH_MAXURL 160
#endif
#ifndef KH_URLBUF
#define KH_URLBUF 9000
#endif
#define KH_HITS   96
enum { KH_P, KH_H1, KH_H2, KH_H3, KH_LI, KH_Q, KH_PRE, KH_HR };

typedef struct { UInt32 off, len; UInt8 kind, ind; } KBlk;
typedef struct { UInt32 pos; UInt8 style; UInt16 link; } KChg;   // style: 1 bold, 2 link; link: index into the addresses
typedef struct { UInt32 off; UInt16 len, c0; Int16 x; UInt8 gap, lh, kind, ind; FontID font; } KLine;
typedef struct { Coord x, y, w, h; UInt16 link; } KHit;
typedef struct {
  char *txt; UInt32 nt, capT;
  KBlk *blk; UInt16 nb;
  KChg *chg; UInt16 nc;
  char *url; UInt32 nu; UInt32 urlAt[KH_MAXURL]; UInt16 nurl;
  KLine *ln; UInt16 nl;
  KHit hit[KH_HITS]; UInt16 nhit;
  Boolean u8, pre, open;
  UInt8 kind, ind, bold, linkd, style, lastNl;
  UInt16 link;
  UInt8 lstK[6], depth; UInt16 lstN[6];
  Coord w; FontID body;
} KHtml;

// ------------------------------------------------------------------ characters
static UInt8 khCp1252(UInt32 u) {
  static const UInt16 hi[] = { 0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
                               0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178 };
  UInt16 i;
  if (u < 0x80 || (u >= 0xA0 && u <= 0xFF)) return (UInt8)u;
  for (i = 0; i < 32; i++) if (hi[i] == u) return (UInt8)(0x80 + i);
  if (u == 0x2212) return '-';
  return '?';
}
// text stops short of the end by one byte per block, so that the NUL closing each block always has room
static void khPut1(KHtml *d, char c) { if (d->nt + KH_MAXBLK + 2 < d->capT) d->txt[d->nt++] = c; }
static void khPutU(KHtml *d, UInt32 u) {
  if (u == 0xAD || u == 0x34F || (u >= 0x200B && u <= 0x200F) || u == 0x2060 || u == 0xFEFF || (u >= 0xD800 && u < 0xE000) || u == 0xFE0F) return;
  if (u == 0xA0 || (u >= 0x2000 && u <= 0x200A) || u == 0x202F || u == 0x3000) u = ' ';
  if (!d->u8) { khPut1(d, (char)khCp1252(u)); return; }
  if (u < 0x80) khPut1(d, (char)u);
  else if (u < 0x800) { khPut1(d, (char)(0xC0 | (u >> 6))); khPut1(d, (char)(0x80 | (u & 0x3F))); }
  else if (u < 0x10000) { khPut1(d, (char)(0xE0 | (u >> 12))); khPut1(d, (char)(0x80 | ((u >> 6) & 0x3F))); khPut1(d, (char)(0x80 | (u & 0x3F))); }
  else khPut1(d, '?');   // beyond the BMP (emoji): the Unicode plug-in's pictures are not reachable from here
}

// ------------------------------------------------------------------ blocks and text
static void khChange(KHtml *d) {   // the style at this place, when it is not the one before
  UInt8 st = (d->bold ? 1 : 0) | (d->linkd ? 2 : 0);
  if (d->nc && d->chg[d->nc - 1].pos == d->nt) d->nc--;   // two changes at one place: the last one counts
  if (st == (d->nc ? d->chg[d->nc - 1].style : 0) && (!(st & 2) || !d->nc || d->chg[d->nc - 1].link == d->link)) { d->style = st; return; }
  if (d->nc < KH_MAXCHG) { d->chg[d->nc].pos = d->nt; d->chg[d->nc].style = st; d->chg[d->nc].link = d->link; d->nc++; }
  d->style = st;
}
static void khClose(KHtml *d) {   // end the open block: trim, terminate; empty ones go (a rule has no text)
  KBlk *b;
  if (!d->open) return;
  b = &d->blk[d->nb];
  while (d->nt > b->off && (d->txt[d->nt - 1] == ' ' || d->txt[d->nt - 1] == '\n')) d->nt--;
  b->len = d->nt - b->off;
  d->open = false;
  // an empty block leaves no trace, and neither does one past the last there is room for
  if ((b->len || b->kind == KH_HR) && d->nb + 1 < KH_MAXBLK && d->nt < d->capT) { d->txt[d->nt++] = 0; d->nb++; }
  else { d->nt = b->off; if (d->nt < d->capT) d->txt[d->nt] = 0; b->len = 0; }
}
static void khBlock(KHtml *d, UInt8 kind, UInt8 ind) {
  KBlk *b;
  khClose(d);
  d->bold = 0; d->linkd = 0; khChange(d);   // a tag left open does not run on into the next block
  d->kind = kind; d->lastNl = 2;
  b = &d->blk[d->nb];
  b->off = d->nt; b->len = 0; b->kind = kind; b->ind = ind;
  d->open = true;
  if (kind == KH_HR) khClose(d);
}
static void khBreak(KHtml *d) {   // <br>: a line break (one blank line at most)
  if (!d->open || d->lastNl > 1) return;
  d->lastNl++;
  khPut1(d, '\n');
}
static void khChar(KHtml *d, UInt32 u) {   // one decoded character into the open block; white space runs become one space
  if (!d->open) khBlock(d, d->ind ? KH_Q : KH_P, d->ind);
  if (d->pre) {
    if (u == '\r') return;
    if (u == '\t') { khPut1(d, ' '); khPut1(d, ' '); khPut1(d, ' '); khPut1(d, ' '); return; }
    if (u == '\n') { khPut1(d, '\n'); return; }
  } else if (u == ' ' || u == '\n' || u == '\r' || u == '\t' || u == 0xA0) {
    if (d->nt > d->blk[d->nb].off && d->txt[d->nt - 1] != ' ' && d->txt[d->nt - 1] != '\n') khPut1(d, ' ');
    return;
  }
  d->lastNl = 0;
  khPutU(d, u);
}
static void khStr(KHtml *d, const char *s) { while (*s) khChar(d, (UInt8)*s++); }

static Boolean khTagIs(const char *n, const char *a) { return !StrCompare(n, a); }
static Boolean khIn(const char *n, const char *list) {   // n is one of the space separated words in list
  UInt16 l = StrLen(n);
  const char *p = list;
  while (*p) {
    const char *e = p;
    while (*e && *e != ' ') e++;
    if ((UInt16)(e - p) == l && !StrNCompare(p, n, l)) return true;
    p = *e ? e + 1 : e;
  }
  return false;
}
static const char *khAttr(const char *start, const char *name, char *out, UInt16 max) {   // the value of name="..." in the tag's attributes, or NULL
  UInt16 l = StrLen(name);
  const char *a = start;
  while (*a) {
    if ((a == start || a[-1] == ' ') && !StrNCaselessCompare(a, name, l) && a[l] == '=') {
      const char *v = a + l + 1;
      char q = (*v == '"' || *v == '\'') ? *v++ : 0;
      UInt16 n = 0;
      while (*v && (q ? *v != q : (*v != ' ' && *v != '>')) && n + 1 < max) out[n++] = *v++;
      out[n] = 0;
      return out;
    }
    a++;
  }
  return NULL;
}
static void khEntity(KHtml *d, const char **pp) {   // *pp is just after the &; leaves it after the ; (or after the & when it is not an entity)
  static const struct { const char *n; UInt16 u; } T[] = {
    { "amp", '&' }, { "lt", '<' }, { "gt", '>' }, { "quot", '"' }, { "apos", '\'' }, { "nbsp", ' ' }, { "ndash", 0x2013 }, { "mdash", 0x2014 },
    { "hellip", 0x2026 }, { "lsquo", 0x2018 }, { "rsquo", 0x2019 }, { "ldquo", 0x201C }, { "rdquo", 0x201D }, { "sbquo", 0x201A }, { "bdquo", 0x201E },
    { "bull", 0x2022 }, { "middot", 0xB7 }, { "euro", 0x20AC }, { "copy", 0xA9 }, { "reg", 0xAE }, { "trade", 0x2122 }, { "laquo", 0xAB }, { "raquo", 0xBB },
    { "auml", 0xE4 }, { "ouml", 0xF6 }, { "uuml", 0xFC }, { "Auml", 0xC4 }, { "Ouml", 0xD6 }, { "Uuml", 0xDC }, { "szlig", 0xDF }, { "eacute", 0xE9 },
    { "egrave", 0xE8 }, { "ecirc", 0xEA }, { "aacute", 0xE1 }, { "agrave", 0xE0 }, { "acirc", 0xE2 }, { "iacute", 0xED }, { "oacute", 0xF3 }, { "uacute", 0xFA },
    { "ccedil", 0xE7 }, { "ntilde", 0xF1 }, { "times", 0xD7 }, { "deg", 0xB0 }, { "plusmn", 0xB1 }, { "sect", 0xA7 }, { "para", 0xB6 }, { "pound", 0xA3 },
    { "yen", 0xA5 }, { "cent", 0xA2 }, { "frac12", 0xBD }, { "larr", 0x2190 }, { "rarr", 0x2192 }, { "shy", 0xAD }, { "zwnj", 0x200C }, { "ensp", ' ' }, { "emsp", ' ' }, { "thinsp", ' ' }
  };
  const char *e = *pp;
  char nm[10];
  UInt16 n = 0, i;
  if (*e == '#') {
    UInt32 u = 0;
    e++;
    if (*e == 'x' || *e == 'X') { e++; while ((*e >= '0' && *e <= '9') || (*e >= 'a' && *e <= 'f') || (*e >= 'A' && *e <= 'F')) { u = u * 16 + (*e >= 'a' ? *e - 'a' + 10 : *e >= 'A' ? *e - 'A' + 10 : *e - '0'); e++; } }
    else while (*e >= '0' && *e <= '9') u = u * 10 + (*e++ - '0');
    if (*e == ';' && u) { khChar(d, u); *pp = e + 1; return; }
  } else {
    while (n < 9 && ((*e >= 'a' && *e <= 'z') || (*e >= 'A' && *e <= 'Z') || (*e >= '0' && *e <= '9'))) nm[n++] = *e++;
    nm[n] = 0;
    if (*e == ';') for (i = 0; i < sizeof(T) / sizeof(T[0]); i++) if (!StrCompare(T[i].n, nm)) { khChar(d, T[i].u); *pp = e + 1; return; }
  }
  khChar(d, '&');
}
static UInt16 khAddUrl(KHtml *d, const char *u) {   // an address kept for the link; 0xFFFF when it is not one to follow
  UInt16 n = StrLen(u);
  if (!(StrNCaselessCompare(u, "http", 4) == 0 || StrNCaselessCompare(u, "mailto:", 7) == 0 || StrNCaselessCompare(u, "tel:", 4) == 0)) return 0xFFFF;
  if (d->nurl >= KH_MAXURL || d->nu + n + 1 > KH_URLBUF) return 0xFFFF;
  d->urlAt[d->nurl] = d->nu;
  MemMove(d->url + d->nu, u, n + 1);
  d->nu += n + 1;
  return d->nurl++;
}

// one tag: name (lower case), attributes, closing or opening
static void khTag(KHtml *d, const char *nm, const char *attr, Boolean close) {
  if (khIn(nm, "p")) khBlock(d, d->ind ? KH_Q : KH_P, d->ind);
  else if (khIn(nm, "div section article header footer main nav aside figure figcaption table tbody thead tr address details summary form center fieldset legend dl dd dt")) {
    if (!StrCompare(nm, "dd")) { if (!close) khBlock(d, KH_P, d->ind); } else khBlock(d, d->ind ? KH_Q : KH_P, d->ind);
  }
  else if (nm[0] == 'h' && nm[1] >= '1' && nm[1] <= '6' && !nm[2]) { khBlock(d, close ? KH_P : (nm[1] <= '1' ? KH_H1 : nm[1] == '2' ? KH_H2 : KH_H3), d->ind); if (close) return; }
  else if (khTagIs(nm, "br")) khBreak(d);
  else if (khTagIs(nm, "hr")) { khBlock(d, KH_HR, 0); khBlock(d, KH_P, d->ind); }
  else if (khTagIs(nm, "blockquote")) {
    UInt8 ni = close ? (d->ind ? d->ind - 1 : 0) : (d->ind < 3 ? d->ind + 1 : 3);
    d->ind = ni;
    khBlock(d, ni ? KH_Q : KH_P, ni);
  }
  else if (khTagIs(nm, "pre")) { khBlock(d, KH_PRE, d->ind); d->pre = !close; if (close) khBlock(d, KH_P, d->ind); }
  else if (khIn(nm, "ul ol")) {
    khBlock(d, KH_P, d->ind);
    if (!close) { if (d->depth < 6) { d->lstK[d->depth] = nm[0] == 'o'; d->lstN[d->depth] = 0; d->depth++; } }
    else if (d->depth) d->depth--;
  }
  else if (khTagIs(nm, "li")) {
    if (!close) {
      char b[12];
      khBlock(d, KH_LI, d->ind + (d->depth > 1 ? d->depth - 1 : 0));
      if (d->depth && d->lstK[d->depth - 1]) { StrPrintF(b, "%u. ", ++d->lstN[d->depth - 1]); khStr(d, b); }
      else { khPutU(d, 0x2022); khPut1(d, ' '); }
      d->lastNl = 0;
    }
  }
  else if (khIn(nm, "td th")) { if (close && d->open) khPut1(d, ' '); else if (!close && d->open && d->nt > d->blk[d->nb].off && d->txt[d->nt - 1] != ' ') khPut1(d, ' '); if (nm[1] == 'h' && !close) { d->bold++; khChange(d); } if (nm[1] == 'h' && close && d->bold) { d->bold--; khChange(d); } }
  else if (khIn(nm, "b strong em i cite dfn mark")) { if (!close) d->bold++; else if (d->bold) d->bold--; khChange(d); }
  else if (khTagIs(nm, "a")) {
    if (!close) {
      char v[400], *h = NULL;
      if (khAttr(attr, "href", v, sizeof(v))) h = v;
      d->link = h ? khAddUrl(d, h) : 0xFFFF;
      if (d->link != 0xFFFF) { d->linkd++; khChange(d); }
    } else if (d->linkd) { d->linkd--; khChange(d); }
  }
  else if (khTagIs(nm, "img")) {
    char alt[120], w[12];
    if (!close && khAttr(attr, "alt", alt, sizeof(alt)) && alt[0] && !(khAttr(attr, "width", w, sizeof(w)) && StrAToI(w) <= 2)) {
      UInt8 ob = d->bold;
      d->bold = 1; khChange(d);
      khStr(d, "[image: ");
      { const char *a = alt; while (*a) { if (*a == '&') { a++; khEntity(d, &a); } else khChar(d, (UInt8)*a++); } }
      khStr(d, "]");
      d->bold = ob; khChange(d);
    }
  }
}

static Boolean khSkipTag(const char *nm) { return khIn(nm, "script style head title svg noscript template iframe object select textarea button"); }

// what the sender hides (preview text, the copy for phones) would show up here as junk
static Boolean khHidden(const char *attr) {
  char v[200], t[200];
  UInt16 i, n = 0;
  if (!khAttr(attr, "style", v, sizeof(v))) return false;
  for (i = 0; v[i]; i++) if (v[i] != ' ') t[n++] = (v[i] >= 'A' && v[i] <= 'Z') ? v[i] + 32 : v[i];
  t[n] = 0;
  return StrStr(t, "display:none") != NULL || StrStr(t, "visibility:hidden") != NULL;
}
// the end of the element whose start tag ends at p (the same tag may sit inside it); NULL when it is never closed
static const char *khElementEnd(const char *p, const char *end, const char *nm) {
  UInt16 l = StrLen(nm), depth = 1;
  while (p < end) {
    const char *f = StrStr(p, "<"), *q;
    Boolean close;
    if (!f || f >= end) break;
    close = f[1] == '/';
    q = f + (close ? 2 : 1);
    p = f + 1;
    if (StrNCaselessCompare(q, nm, l) || (q[l] != '>' && q[l] != ' ' && q[l] != '/' && q[l] != '\n' && q[l] != '\r' && q[l] != '\t')) continue;
    if (!close) { depth++; continue; }
    if (--depth) continue;
    while (f < end && *f != '>') f++;
    return f < end ? f + 1 : end;
  }
  return NULL;
}

// the parse: html (len bytes) into blocks of text, style changes and link addresses
static KHtml *khtmlNew(const char *html, UInt32 len, Boolean u8) {
  KHtml *d = MemPtrNew(sizeof(KHtml));
  const char *p = html, *end = html + len;
  if (!d) return NULL;
  MemSet(d, sizeof(KHtml), 0);
  d->u8 = u8;
  d->capT = 2 * len + KH_MAXBLK + 256;   // a stray high byte becomes two in UTF-8; then the NULs and a margin
  d->txt = MemPtrNew(d->capT); d->blk = MemPtrNew(sizeof(KBlk) * (KH_MAXBLK + 1)); d->chg = MemPtrNew(sizeof(KChg) * (KH_MAXCHG + 1));
  d->url = MemPtrNew(KH_URLBUF); d->ln = MemPtrNew(sizeof(KLine) * (KH_MAXLN + 1));
  if (!d->txt || !d->blk || !d->chg || !d->url || !d->ln) { if (d->txt) MemPtrFree(d->txt); if (d->blk) MemPtrFree(d->blk); if (d->chg) MemPtrFree(d->chg); if (d->url) MemPtrFree(d->url); if (d->ln) MemPtrFree(d->ln); MemPtrFree(d); return NULL; }
  d->link = 0xFFFF;
  khBlock(d, KH_P, 0);
  while (p < end && *p) {
    if (*p == '<') {
      char nm[16], attr[600];
      UInt16 n = 0, a = 0;
      Boolean close = false, selfEnd;
      const char *q = p + 1;
      if (!StrNCompare(q, "!--", 3)) { const char *e = StrStr(q + 3, "-->"); p = e ? e + 3 : end; continue; }   // a comment, conditional ones too
      if (*q == '!' || *q == '?') { while (q < end && *q != '>') q++; p = q < end ? q + 1 : end; continue; }
      if (*q == '/') { close = true; q++; }
      if (!((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z'))) { khChar(d, '<'); p++; continue; }   // a lone <
      while (q < end && n < 15 && ((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9'))) { nm[n++] = (*q >= 'A' && *q <= 'Z') ? *q + 32 : *q; q++; }
      nm[n] = 0;
      while (q < end && *q != '>') {   // the attributes; quotes may hold a >
        char c = *q++;
        if ((c == '"' || c == '\'') ) { if (a + 1 < sizeof(attr)) attr[a++] = c; while (q < end && *q != c) { if (a + 1 < sizeof(attr)) attr[a++] = *q; q++; } if (q < end) { if (a + 1 < sizeof(attr)) attr[a++] = *q; q++; } }
        else if (a + 1 < sizeof(attr)) attr[a++] = (c == '\n' || c == '\r' || c == '\t') ? ' ' : c;
      }
      attr[a] = 0;
      selfEnd = a > 0 && attr[a - 1] == '/';
      p = q < end ? q + 1 : end;
      if (!close && khSkipTag(nm) && !selfEnd) {   // everything up to the closing tag is not text
        char cl[20];
        const char *e = p;
        StrPrintF(cl, "</%s", nm);
        while (e < end) { const char *f = StrStr(e, "</"); if (!f || f >= end) { e = end; break; } if (!StrNCaselessCompare(f, cl, StrLen(cl))) { while (f < end && *f != '>') f++; e = f < end ? f + 1 : end; break; } e = f + 2; }
        p = e;
        continue;
      }
      if (!close && !selfEnd && !khIn(nm, "br hr img input meta link area col wbr source") && khHidden(attr)) {
        const char *e = khElementEnd(p, end, nm);
        if (e) { p = e; continue; }
      }
      khTag(d, nm, attr, close);
      continue;
    }
    if (*p == '&') { const char *e = p + 1; khEntity(d, &e); p = e; continue; }
    if (((UInt8)*p & 0xE0) == 0xC0 && p[1]) { khChar(d, (((UInt8)p[0] & 0x1F) << 6) | ((UInt8)p[1] & 0x3F)); p += 2; continue; }
    if (((UInt8)*p & 0xF0) == 0xE0 && p[1] && p[2]) { khChar(d, (((UInt8)p[0] & 0x0F) << 12) | (((UInt8)p[1] & 0x3F) << 6) | ((UInt8)p[2] & 0x3F)); p += 3; continue; }
    if (((UInt8)*p & 0xF8) == 0xF0) { khChar(d, '?'); p += 4; continue; }
    khChar(d, (UInt8)*p++);
  }
  khClose(d);
  return d;
}
static void khtmlFree(KHtml *d) {
  if (!d) return;
  MemPtrFree(d->txt); MemPtrFree(d->blk); MemPtrFree(d->chg); MemPtrFree(d->url); MemPtrFree(d->ln); MemPtrFree(d);
}

// ------------------------------------------------------------------ layout
#define KH_IND 22
static FontID khBoldOf(FontID f) { return f == largeFont ? largeBoldFont : f == stdFont ? boldFont : f; }
static UInt16 khtmlLayout(KHtml *d, Coord w, FontID body) {
  UInt16 b, c = 0;
  UInt8 prev = 255;
  d->w = w; d->body = body; d->nl = 0;
  for (b = 0; b < d->nb && d->nl < KH_MAXLN; b++) {
    KBlk *k = &d->blk[b];
    const char *p = d->txt + k->off, *start = p;
    FontID f = (k->kind == KH_H1 || k->kind == KH_H2) ? khBoldOf(largeFont) : k->kind == KH_H3 ? khBoldOf(body) : body;
    Coord ind = k->ind * KH_IND, hang = 0, avail;
    UInt8 gap = k->kind == KH_H1 ? 16 : k->kind == KH_H2 ? 14 : k->kind == KH_H3 ? 10 : k->kind == KH_LI ? (prev == KH_LI ? 4 : 8) : k->kind == KH_HR ? 6 : 9;
    Boolean first = true;
    FntSetFont(f);
    if (k->kind == KH_HR) {
      KLine *L = &d->ln[d->nl++];
      L->off = k->off; L->len = 0; L->c0 = 0xFFFF; L->x = ind; L->gap = gap; L->lh = 14; L->kind = KH_HR; L->ind = k->ind; L->font = f;
      prev = k->kind; continue;
    }
    if (k->kind == KH_LI) { UInt16 n = 0; while (p[n] && p[n] != ' ') n++; hang = FntCharsWidth(p, n + 1); }
    {   // a block with bold words is wrapped by the bold width, so that no line runs off the screen
      UInt32 end = k->off + StrLen(p);
      UInt16 i;
      Boolean bold = false;
      for (i = 0; i < d->nc && d->chg[i].pos < end; i++) {
        if (d->chg[i].pos < k->off) bold = (d->chg[i].style & 1) != 0;   // still bold where the block begins
        else if (d->chg[i].style & 1) bold = true;
      }
      if (bold) FntSetFont(khBoldOf(f));
    }
    while (*p && d->nl < KH_MAXLN) {
      UInt16 n, len;
      KLine *L = &d->ln[d->nl];
      avail = w - ind - 6 - (first ? 0 : hang);
      n = FntWordWrap(p, avail);
      if (!n) {   // one word wider than the line (an address): cut where it is full, never inside a UTF-8 character
        UInt16 j = 1, m = StrLen(p), last = 0;
        while (j <= m) {
          if (j < m && ((UInt8)p[j] & 0xC0) == 0x80) { j++; continue; }
          if (FntCharsWidth(p, j) > avail) break;
          last = j; j++;
        }
        n = last ? last : 1;
      }
      while (n > 1 && p[n] && ((UInt8)p[n] & 0xC0) == 0x80) n--;
      len = n;
      while (len > 0 && (p[len - 1] == '\n' || p[len - 1] == ' ')) len--;
      L->off = (UInt32)(p - d->txt); L->len = len; L->font = f; L->kind = k->kind; L->ind = k->ind;
      L->x = ind + (first ? 0 : hang); L->gap = first ? gap : (k->kind == KH_PRE ? 0 : 1); L->lh = FntLineHeight() + 3;
      L->c0 = 0xFFFF;
      d->nl++;
      p += n;
      while (*p == ' ') p++;
      first = false;
    }
    (void)start;
    prev = k->kind;
  }
  { UInt16 i;   // the style in force at the start of each line
    for (i = 0; i < d->nl; i++) {
      while (c < d->nc && d->chg[c].pos <= d->ln[i].off) c++;
      d->ln[i].c0 = c ? c - 1 : 0xFFFF;
    } }
  FntSetFont(stdFont);
  return d->nl;
}
static Coord khLineH(KHtml *d, UInt16 i, Boolean top) { return d->ln[i].lh + (top ? 0 : d->ln[i].gap); }
// how many lines from first fit in h (at least one); a heading is not left alone at the bottom
static UInt16 khtmlFit(KHtml *d, UInt16 first, Coord h) {
  UInt16 n = 0, i = first;
  Coord used = 0;
  while (i < d->nl) {
    Coord lh = khLineH(d, i, n == 0);
    if (used + lh > h && n) break;
    used += lh; n++; i++;
  }
  if (n > 1 && i < d->nl) { UInt8 k = d->ln[first + n - 1].kind; if (k == KH_H1 || k == KH_H2 || k == KH_H3) n--; }
  return n ? n : 1;
}

// ------------------------------------------------------------------ drawing
// draws n lines from `first` with the top left at x,y; returns the y after the last one
static Coord khtmlDraw(KHtml *d, UInt16 first, UInt16 n, Coord x, Coord y) {
  UInt16 i;
  d->nhit = 0;
  for (i = first; i < first + n && i < d->nl; i++) {
    KLine *L = &d->ln[i];
    UInt32 at = L->off, end = L->off + L->len;
    UInt16 ci = L->c0;
    Coord cx = x + L->x;
    if (i > first) y += L->gap;
    if (L->kind == KH_HR) { kFill(x + L->x, y + 6, d->w - L->x - 6, 2, true); y += L->lh; continue; }
    if (L->kind == KH_Q) kFill(x + (L->ind ? (L->ind - 1) * KH_IND : 0) + 6, y, 3, L->lh, true);
    while (at < end) {   // runs of one style
      UInt16 nx = ci == 0xFFFF ? 0 : ci + 1;
      UInt32 segEnd = (nx < d->nc && d->chg[nx].pos < end) ? d->chg[nx].pos : end;
      UInt8 st;
      UInt16 link;
      FontID f;
      Coord sw;
      if (segEnd <= at) { ci = nx; continue; }   // a change already in force here
      st = ci == 0xFFFF ? 0 : d->chg[ci].style;
      link = ci == 0xFFFF ? 0xFFFF : d->chg[ci].link;
      f = (st & 1) ? khBoldOf(L->font) : L->font;
      FntSetFont(f);
      sw = FntCharsWidth(d->txt + at, segEnd - at);
      WinDrawChars(d->txt + at, segEnd - at, cx, y);
      if ((st & 2) && link != 0xFFFF) {
        kFill(cx, y + L->lh - 3, sw, 1, true);
        if (d->nhit < KH_HITS) { KHit *h = &d->hit[d->nhit++]; h->x = cx; h->y = y; h->w = sw; h->h = L->lh; h->link = link; }
      }
      cx += sw; at = segEnd;
      if (at < end) ci = nx;
    }
    y += L->lh;
  }
  FntSetFont(stdFont);
  return y;
}
// the address of the link at the pen, with some room around the text for a finger
static const char *khtmlLinkAt(KHtml *d, Coord px, Coord py) {
  UInt16 i;
  for (i = 0; i < d->nhit; i++) {
    KHit *h = &d->hit[i];
    if (px >= h->x - 6 && px < h->x + h->w + 6 && py >= h->y - 4 && py < h->y + h->h + 4) return d->url + d->urlAt[h->link];
  }
  return NULL;
}

#endif
