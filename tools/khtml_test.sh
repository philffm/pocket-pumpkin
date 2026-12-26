#!/bin/sh
# The shared HTML reader (apps/khtml.h) on the computer, under AddressSanitizer: hostile markup as Mail and Web may get
# it, then random markup. Palm OS calls are stood in for; nothing is drawn. Needs a C compiler with -fsanitize.
set -e
here=$(cd "$(dirname "$0")/.." && pwd)
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
cat > "$T/t.c" <<'C'
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <stdarg.h>
typedef uint8_t UInt8; typedef uint16_t UInt16; typedef uint32_t UInt32; typedef int16_t Int16; typedef int32_t Int32;
typedef int16_t Coord; typedef unsigned char Boolean; typedef int FontID;
#define true 1
#define false 0
enum { stdFont, boldFont, largeFont, symbolFont, largeBoldFont = 7 };
typedef enum { winPaint } WinDrawOperation;
typedef enum { noUnderline, solidUnderline, grayUnderline } UnderlineModeType;
#define MemPtrNew(n) malloc(n)
#define MemPtrFree(p) free(p)
#define MemSet(p, n, v) memset(p, v, n)
#define MemMove(d, s, n) memmove(d, s, n)
#define StrLen(s) strlen(s)
#define StrCopy strcpy
#define StrCompare strcmp
#define StrNCompare(a, b, n) strncmp(a, b, n)
#define StrNCaselessCompare(a, b, n) strncasecmp(a, b, n)
#define StrStr strstr
#define StrChr strchr
#define StrAToI atoi
#define StrPrintF sprintf
static void FntSetFont(FontID f) { (void)f; }
static FontID FntGetFont(void) { return 0; }
static Int16 FntCharsWidth(const char *s, Int16 n) { (void)s; return (Int16)(n * 8); }
static Int16 FntLineHeight(void) { return 16; }
static Int16 FntCharHeight(void) { return 16; }
static UInt16 FntWordWrap(const char *s, UInt16 w) {
  UInt16 i = 0, sp = 0, max = w / 8;
  while (s[i] && s[i] != '\n' && i < max) { if (s[i] == ' ') sp = (UInt16)(i + 1); i++; }
  if (s[i] == '\n') return (UInt16)(i + 1);
  return !s[i] ? i : sp;
}
static void WinDrawChars(const char *s, Int16 n, Coord x, Coord y) { volatile char c = 0; Int16 i; (void)x; (void)y; for (i = 0; i < n; i++) c ^= s[i]; }
static void WinDrawTruncChars(const char *s, Int16 n, Coord x, Coord y, Coord w) { (void)w; WinDrawChars(s, n, x, y); }
static void WinDrawLine(Coord a, Coord b, Coord c, Coord d) { (void)a; (void)b; (void)c; (void)d; }
static void WinDrawGrayLine(Coord a, Coord b, Coord c, Coord d) { (void)a; (void)b; (void)c; (void)d; }
static UnderlineModeType WinSetUnderlineMode(UnderlineModeType m) { return m; }
static void kFill(Coord x, Coord y, Coord w, Coord h, Boolean on) { (void)x; (void)y; (void)w; (void)h; (void)on; }
#include KHTML

static void run(const char *s, size_t n, Boolean u8) {   // the input in a block of exactly its size, as the apps have it
  char *in = malloc(n + 1);
  KHtml *d;
  memcpy(in, s, n); in[n] = 0;
  d = khtmlNew(in, (UInt32)n, u8);
  if (d) {
    UInt16 at = 0, k;
    khtmlLayout(d, 500, stdFont);
    while (at < d->nl) { k = khtmlFit(d, at, 500); khtmlDraw(d, at, k, 0, 0); at = (UInt16)(at + (k ? k : 1)); }
    khtmlFree(d);
  }
  free(in);
}

int main(void) {
  static char b[200000];
  static const char *part[] = { "<p>", "</p>", "<hr>", "<br>", "<b>", "</b>", "<li>", "<ul>", "</ul>", "<ol>", "<blockquote>", "</blockquote>",
    "<pre>", "</pre>", "<h1>", "</h3>", "<a href=\"http://x.y/z\">", "</a>", "<img alt=\"a &amp; b\">", "<td>", "<th>", "<div style=\"display:none\">",
    "</div>", "<script>", "</script>", "<!--", "-->", "&", "&#x10FFFF;", "&#8230;", "&nbsp;", " ", "\n", "word", "ß", "\x80", "\xE2\x80", "\xF0", "<", ">",
    "\"", "'", "=", "<a ", "</" };
  size_t n = 0;
  int u8, i, r;
  for (u8 = 0; u8 < 2; u8++) {
    n = 0;                                        // stray high bytes (two bytes each in UTF-8), then many rules
    memset(b, 0x80, 40000); n = 40000;
    for (i = 0; i < 1900; i++) { memcpy(b + n, "<hr>", 4); n += 4; }
    run(b, n, (Boolean)u8);
    for (n = 0, i = 0; i < 20000; i++) { memcpy(b + n, "<hr>", 4); n += 4; }
    run(b, n, (Boolean)u8);
    for (n = 0, i = 0; i < 5000; i++) { memcpy(b + n, "<p>\x80<li>&#8364;", 15); n += 15; }
    run(b, n, (Boolean)u8);
  }
  srand(1);
  for (r = 0; r < 20000; r++) {
    int parts = rand() % (r % 100 ? 80 : 4000);
    for (n = 0, i = 0; i < parts; i++) {
      const char *p = part[rand() % (int)(sizeof(part) / sizeof(part[0]))];
      memcpy(b + n, p, strlen(p)); n += strlen(p);
    }
    run(b, n, (Boolean)(r & 1));
  }
  puts("khtml: ok");
  return 0;
}
C
cc -g -w -fsanitize=address,undefined -fno-sanitize-recover=all -DKHTML="\"${KHTML:-$here/apps/khtml.h}\"" -o "$T/t" "$T/t.c"
"$T/t"
