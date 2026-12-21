// mapbuild: an OpenStreetMap extract to an Offgrid map pack, made on the Kindle itself (no pack is ever uploaded by us).
// Static, libc and libm only; built for the Kindle by build.sh. Started by pumpkinos-kindle/maps.sh ("build <id>").
//
//   gzip -dc REGION.osm.gz | mapbuild OUTDIR WORKDIR [--name NAME] [--date YYYY-MM-DD] [--source TEXT]
//                                    [--progress FILE] [--no-graph] [--no-places]
//
// Reads the OSM XML (as osmium writes it: one element per line, nodes sorted by id, then ways, then relations) from
// stdin, once, and writes into OUTDIR (made if missing) the same files as tools/osmpack/osmpack.py extract + build and
// tools/osmpack/graph.py build would: info, l0.idx l0.dat l1.* l2.* (the map's three levels), places (the places list)
// and graph (the bike routes). The formats are described in those two files; the rules (what is drawn, what a bike may
// use, how lines are thinned and cut) are ported from them line by line, so the bytes are the same (docs/OFFGRID.md,
// "Maps made on the Kindle", says where they can differ: the last bit of cos() of two numbers, and graph.py's order of
// nodes in the same 10 m cell, which comes from Python's set order). Tests: tools/mapbuild_test.sh.
// NAME and TEXT are written as given (Windows-1252, as the catalog). The input must end with </osm>: a cut download or
// a broken gzip gives no pack (exit status 1, nothing left in WORKDIR).
//
// Memory (Frankfurt's BBBike extract: 6.2 M nodes, 1.2 M ways, 1.6 GB of XML): every node's position stays in memory
// (8 bytes) with its id packed in blocks (about 2.5 bytes); the map's tiles are made while the ways stream by. The refs of
// every way (for relations: a lake's outline is an untagged way named only later) and the ways for bikes go to two files
// in WORKDIR, which is made and removed again. Exit status 0 only when every file was written.
#define _FILE_OFFSET_BITS 64
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <math.h>
#include <time.h>
#include <errno.h>
#include <ctype.h>
#include <signal.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>

typedef int64_t i64;
typedef uint64_t u64;
typedef int32_t i32;
typedef uint32_t u32;
typedef uint8_t u8;
typedef uint16_t u16;

// ------------------------------------------------------------------------------------------------ odds and ends
static char wd[512], refsPath[600], bikePath[600], progPath[512], outdir[512];
static int wdMade, outMade, ok;
static void cleanup(void) {   // the work files always; on a failure also what was written of the pack
  static const char *pack[] = { "info", "l0.idx", "l0.dat", "l1.idx", "l1.dat", "l2.idx", "l2.dat", "places", "graph", NULL };
  char p[700];
  int i;
  if (refsPath[0]) unlink(refsPath);
  if (bikePath[0]) unlink(bikePath);
  if (wdMade) rmdir(wd);
  if (ok) return;
  for (i = 0; pack[i]; i++) {
    snprintf(p, sizeof p, "%s/%s", outdir, pack[i]); unlink(p);
    snprintf(p, sizeof p, "%s/%s.tmp", outdir, pack[i]); unlink(p);
  }
  if (outMade) rmdir(outdir);
}
static void die(const char *fmt, ...) {
  va_list ap;
  fputs("mapbuild: ", stderr);
  va_start(ap, fmt); vfprintf(stderr, fmt, ap); va_end(ap);
  fputc('\n', stderr);
  cleanup();
  exit(1);
}
static void *xrealloc(void *p, size_t n) { p = realloc(p, n ? n : 1); if (!p) die("out of memory (%lu bytes more)", (unsigned long)n); return p; }
static void *xmalloc(size_t n) { return xrealloc(NULL, n); }
static double t0;
static double now(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec + ts.tv_nsec / 1e9; }
static void progress(const char *stage, int pct) {   // one line "stage percent" for maps.sh, replaced whole
  static char last[64];
  char line[64], tmp[600];
  FILE *f;
  if (!progPath[0]) return;
  snprintf(line, sizeof line, "%s %d\n", stage, pct);
  if (!strcmp(line, last)) return;
  strcpy(last, line);
  snprintf(tmp, sizeof tmp, "%s.tmp", progPath);
  if (!(f = fopen(tmp, "w"))) return;
  fputs(line, f); fclose(f); rename(tmp, progPath);
}
static long peakKB(void) {   // VmHWM: the most this process had in memory
  FILE *f = fopen("/proc/self/status", "r");
  char l[256]; long kb = -1;
  if (!f) return -1;
  while (fgets(l, sizeof l, f)) if (!strncmp(l, "VmHWM:", 6)) kb = atol(l + 6);
  fclose(f);
  return kb;
}

typedef struct { u8 *p; size_t n, cap; } Buf;
static void bgrow(Buf *b, size_t add) {
  if (b->n + add <= b->cap) return;
  size_t c = b->cap ? b->cap : 4096;
  while (c < b->n + add) c += c / 2 + 4096;
  b->p = xrealloc(b->p, c); b->cap = c;
}
static void bput(Buf *b, const void *s, size_t n) { bgrow(b, n); memcpy(b->p + b->n, s, n); b->n += n; }
static void bbyte(Buf *b, u8 c) { bgrow(b, 1); b->p[b->n++] = c; }
static void bvar(Buf *b, u64 v) { bgrow(b, 10); while (v >= 0x80) { b->p[b->n++] = (u8)(v | 0x80); v >>= 7; } b->p[b->n++] = (u8)v; }
static u64 zz(i64 v) { return ((u64)v << 1) ^ (u64)(v >> 63); }
static void bfree(Buf *b) { free(b->p); b->p = NULL; b->n = b->cap = 0; }

typedef struct { i32 *p; size_t n, cap; } Iv;
static void ipush(Iv *v, i32 x) { if (v->n == v->cap) { v->cap = v->cap ? v->cap * 2 : 64; v->p = xrealloc(v->p, v->cap * sizeof(i32)); } v->p[v->n++] = x; }

static i64 fdiv(i64 a, i64 b) { i64 q = a / b; return (a % b != 0 && (a < 0) != (b < 0)) ? q - 1 : q; }   // Python's //
static i64 pyround(double x) { return (i64)nearbyint(x); }   // Python's round(): half to even

// ------------------------------------------------------------------------------------------------ text
// Python reads the file as UTF-8 with errors="replace"; names are written as Windows-1252 with "replace" ('?').
static const unsigned short cp_hi[32] = {   // Windows-1252 0x80..0x9F; 0: not defined there
  0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
  0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178 };
static int cp1252(u32 c) {
  int i;
  if (c < 0x80 || (c >= 0xA0 && c <= 0xFF)) return (int)c;
  for (i = 0; i < 32; i++) if (cp_hi[i] && cp_hi[i] == c) return 0x80 + i;
  return '?';
}
// UTF-8 to code points; an invalid sequence is one U+FFFD per maximal part (as Python's decoder)
static size_t utf8cps(const char *s, size_t n, u32 *out) {
  const u8 *p = (const u8 *)s, *e = p + n;
  size_t k = 0;
  while (p < e) {
    u8 c = *p;
    if (c < 0x80) { out[k++] = c; p++; continue; }
    int need; u32 v; u8 lo = 0x80, hi = 0xBF;
    if (c >= 0xC2 && c <= 0xDF) { need = 1; v = c & 0x1F; }
    else if (c >= 0xE0 && c <= 0xEF) { need = 2; v = c & 0x0F; if (c == 0xE0) lo = 0xA0; if (c == 0xED) hi = 0x9F; }
    else if (c >= 0xF0 && c <= 0xF4) { need = 3; v = c & 0x07; if (c == 0xF0) lo = 0x90; if (c == 0xF4) hi = 0x8F; }
    else { out[k++] = 0xFFFD; p++; continue; }
    p++;
    int j;
    for (j = 0; j < need; j++) {
      if (p >= e || *p < lo || *p > hi) break;
      v = v << 6 | (*p & 0x3F); p++; lo = 0x80; hi = 0xBF;
    }
    out[k++] = j == need ? v : 0xFFFD;
  }
  return k;
}
static int pyspace(u32 c) {   // str.isspace()
  return (c >= 9 && c <= 13) || (c >= 0x1C && c <= 0x20) || c == 0x85 || c == 0xA0 || c == 0x1680 ||
         (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
}
static u32 cpbuf[1 << 16];
// s.encode("cp1252", "replace")[:max]
static int enc_cut(const char *s, u8 *out, int max) {
  size_t n = strlen(s), k, i;
  int m = 0;
  if (n > 4 * (size_t)max + 16) n = 4 * (size_t)max + 16;   // enough for max bytes; a cut sequence counts as one
  k = utf8cps(s, n, cpbuf);
  for (i = 0; i < k && m < max; i++) out[m++] = (u8)cp1252(cpbuf[i]);
  return m;
}
// osmpack's cut_cp(s, n): control characters to spaces, stripped, Windows-1252, at most n bytes cut at a space
static int cut_cp(const char *s, u8 *out, int n) {
  size_t len = strlen(s), k, a, b, i;
  static u8 tmp[1 << 16];
  int m = 0;
  if (len > sizeof tmp / 2) len = sizeof tmp / 2;
  k = utf8cps(s, len, cpbuf);
  for (i = 0; i < k; i++) if (cpbuf[i] < 0x20) cpbuf[i] = 0x20;
  for (a = 0; a < k && pyspace(cpbuf[a]); a++) ;
  for (b = k; b > a && pyspace(cpbuf[b - 1]); b--) ;
  for (i = a; i < b; i++) tmp[m++] = (u8)cp1252(cpbuf[i]);
  if (m <= n) { memcpy(out, tmp, m); return m; }
  m = n;
  int sp = -1;
  for (i = 0; i < (size_t)m; i++) if (tmp[i] == ' ') sp = (int)i;
  if (sp > n / 2) m = sp;
  while (m > 0 && (tmp[m - 1] == ' ' || tmp[m - 1] == ',' || tmp[m - 1] == ';')) m--;
  memcpy(out, tmp, m);
  return m;
}
static size_t put_utf8(char *o, u32 c) {
  if (c < 0x80) { o[0] = (char)c; return 1; }
  if (c < 0x800) { o[0] = (char)(0xC0 | c >> 6); o[1] = (char)(0x80 | (c & 63)); return 2; }
  if (c < 0x10000) { o[0] = (char)(0xE0 | c >> 12); o[1] = (char)(0x80 | (c >> 6 & 63)); o[2] = (char)(0x80 | (c & 63)); return 3; }
  o[0] = (char)(0xF0 | c >> 18); o[1] = (char)(0x80 | (c >> 12 & 63)); o[2] = (char)(0x80 | (c >> 6 & 63)); o[3] = (char)(0x80 | (c & 63)); return 4;
}
static int bad_cp(u32 n) {   // html's _invalid_codepoints: the reference gives nothing
  if ((n >= 0x1 && n <= 0x8) || (n >= 0xE && n <= 0x1F) || (n >= 0x7F && n <= 0x9F) || (n >= 0xFDD0 && n <= 0xFDEF) || n == 0xB) return 1;
  return (n & 0xFFFE) == 0xFFFE && n <= 0x10FFFF;
}
// html.unescape for what osmium writes (&amp; &lt; &gt; &quot; &apos; and numbers); others stay as they are
static size_t unescape(const char *s, size_t n, char *o) {
  size_t i = 0, k = 0;
  while (i < n) {
    if (s[i] != '&') { o[k++] = s[i++]; continue; }
    static const char *nm[5] = { "amp;", "lt;", "gt;", "quot;", "apos;" };
    static const char ch[5] = { '&', '<', '>', '"', '\'' };
    int j, done = 0;
    for (j = 0; j < 5; j++) {
      size_t l = strlen(nm[j]);
      if (i + 1 + l <= n && !memcmp(s + i + 1, nm[j], l)) { o[k++] = ch[j]; i += 1 + l; done = 1; break; }
    }
    if (done) continue;
    if (i + 2 < n && s[i + 1] == '#') {
      size_t p = i + 2; int hex = 0; u64 v = 0; int dig = 0;
      if (s[p] == 'x' || s[p] == 'X') { hex = 1; p++; }
      while (p < n && (hex ? isxdigit((u8)s[p]) : isdigit((u8)s[p]))) {
        int d = isdigit((u8)s[p]) ? s[p] - '0' : (tolower((u8)s[p]) - 'a' + 10);
        if (v < 0x1000000) v = v * (hex ? 16 : 10) + d;
        p++; dig++;
      }
      if (dig) {
        if (p < n && s[p] == ';') p++;
        u32 c = (u32)v;
        if (v == 0) c = 0xFFFD;
        else if (v == 0x0D) c = 0x0D;
        else if (v >= 0x80 && v <= 0x9F) c = cp_hi[v - 0x80] ? cp_hi[v - 0x80] : (u32)v;
        else if ((v >= 0xD800 && v <= 0xDFFF) || v > 0x10FFFF) c = 0xFFFD;
        else if (bad_cp((u32)v)) { i = p; continue; }
        k += put_utf8(o + k, c);
        i = p;
        continue;
      }
    }
    o[k++] = s[i++];
  }
  return k;
}

// ------------------------------------------------------------------------------------------------ sorted id tables
// Ids that only grow, packed: blocks of 64, each its first id and the gaps as varints. Value i belongs to the i-th id.
typedef struct { u64 *first; u32 *off; u32 nblk, cap; Buf b; u32 n; u64 last; u32 hint; } Ids;
static void ids_add(Ids *t, u64 id) {
  if (t->n && id <= t->last) die("the extract is not sorted by id (%llu after %llu): use one from osmium or BBBike", (unsigned long long)id, (unsigned long long)t->last);
  if (t->n % 64 == 0) {
    if (t->nblk == t->cap) { t->cap = t->cap ? t->cap * 2 : 1024; t->first = xrealloc(t->first, t->cap * sizeof(u64)); t->off = xrealloc(t->off, t->cap * sizeof(u32)); }
    t->first[t->nblk] = id; t->off[t->nblk] = (u32)t->b.n; t->nblk++;
  } else bvar(&t->b, id - t->last);
  t->last = id; t->n++;
}
static i64 ids_find(Ids *t, u64 id) {
  u32 lo, hi, k;
  if (!t->n || id < t->first[0] || id > t->last) return -1;
  k = t->hint;
  if (!(k < t->nblk && t->first[k] <= id && (k + 1 == t->nblk || t->first[k + 1] > id))) {
    lo = 0; hi = t->nblk;   // the last block whose first id is <= id
    while (hi - lo > 1) { u32 m = (lo + hi) / 2; if (t->first[m] <= id) lo = m; else hi = m; }
    k = t->hint = lo;
  }
  u64 v = t->first[k];
  u32 i = k * 64, end = (k + 1) * 64 < t->n ? (k + 1) * 64 : t->n;
  const u8 *p = t->b.p + t->off[k];
  if (v == id) return i;
  for (i++; i < end; i++) {
    u64 d = 0; int s = 0;
    for (;;) { u8 c = *p++; d |= (u64)(c & 0x7F) << s; s += 7; if (!(c & 0x80)) break; }
    v += d;
    if (v == id) return i;
    if (v > id) return -1;
  }
  return -1;
}
static void ids_free(Ids *t) { free(t->first); free(t->off); bfree(&t->b); memset(t, 0, sizeof *t); }

// ------------------------------------------------------------------------------------------------ nodes, ways
static Ids nodeIds, wayIds;
static i32 *nla, *nlo;          // degrees x 1e7, by node index (the order of the ids)
static u32 ncap;
static i64 minla = INT64_MAX, maxla = INT64_MIN, minlo = INT64_MAX, maxlo = INT64_MIN;
static u32 *wayOff; static u32 wcap;   // way index i: its refs are refs[wayOff[i] .. wayOff[i+1])
static u32 nrefs;
static FILE *refsF, *bikeF;
static int refsFd = -1;
// a node missing from the extract (a way cut at its edge) gets a code below 0, the same for the same id
static u64 *missId; static i32 *missCode; static u32 missCap, missN;
static i32 miss_code(u64 id) {
  u32 h, i;
  if (missN * 2 >= missCap) {
    u32 oc = missCap, nc = oc ? oc * 2 : 1024;
    u64 *oi = missId; i32 *ocd = missCode;
    missId = xmalloc(nc * sizeof(u64)); missCode = xmalloc(nc * sizeof(i32)); missCap = nc;
    for (i = 0; i < nc; i++) missCode[i] = 0;
    for (i = 0; i < oc; i++) if (ocd[i]) {
      h = (u32)(oi[i] * 0x9E3779B97F4A7C15ull >> 40) & (nc - 1);
      while (missCode[h]) h = (h + 1) & (nc - 1);
      missId[h] = oi[i]; missCode[h] = ocd[i];
    }
    free(oi); free(ocd);
  }
  h = (u32)(id * 0x9E3779B97F4A7C15ull >> 40) & (missCap - 1);
  while (missCode[h]) { if (missId[h] == id) return missCode[h]; h = (h + 1) & (missCap - 1); }
  missId[h] = id; missCode[h] = -(i32)(++missN);
  return missCode[h];
}
static i32 node_code(u64 id) { i64 i = ids_find(&nodeIds, id); return i >= 0 ? (i32)i : miss_code(id); }

// ------------------------------------------------------------------------------------------------ the element being read
#define E_NONE 0
#define E_NODE 1
#define E_WAY 2
#define E_REL 3
static int cur;
static u64 curId;
static i32 curLa, curLo;
static Buf tagb;                                   // key \0 value \0 ...
static u32 tagk[4096], tagv[4096]; static int ntag;
static u64 *nds; static size_t nnds, ndscap;
static u64 *mem; static size_t nmem, memcap;       // relation members that are ways
static char unbuf[1 << 17];

static const char *T(const char *k) {   // t.get(k): the last one of that key wins, NULL if there is none
  int i;
  for (i = ntag - 1; i >= 0; i--) if (!strcmp((char *)tagb.p + tagk[i], k)) return (char *)tagb.p + tagv[i];
  return NULL;
}
static const char *S(const char *k) { const char *v = T(k); return v ? v : ""; }   // t.get(k, "")
static int is(const char *k, const char *v) { const char *x = T(k); return x && !strcmp(x, v); }
static int in(const char *v, const char *const *set) { for (; *set; set++) if (!strcmp(v, *set)) return 1; return 0; }
static int map(const char *v, const char *const *names, const int *vals) { int i; if (!v) return 0; for (i = 0; names[i]; i++) if (!strcmp(v, names[i])) return vals[i]; return 0; }
static int startswith(const char *s, const char *p) { return !strncmp(s, p, strlen(p)); }

// ------------------------------------------------------------------------------------------------ osmpack's classes
// minimum level index a class shows at (osmpack CLASSES: 2 = all levels, 1 = levels 0 and 1, 0 = only the finest); -1: none
static signed char clsLevel[256];
static char clsKind[256];
static void classes(void) {
  static const struct { int id; char kind; int lvl; } c[] = {
    {1,'A',2},{2,'A',0},{3,'A',2},{10,'L',0},{11,'L',0},{12,'L',0},{13,'L',0},{14,'L',0},{15,'L',0},{16,'L',1},{17,'L',1},
    {18,'L',1},{19,'L',2},{20,'L',2},{21,'L',2},{25,'L',0},{26,'L',2},{30,'L',0},{31,'L',2},{40,'P',2},{41,'P',2},{42,'P',1},
    {43,'P',1},{44,'P',0},{45,'P',1},{50,'P',0},{51,'P',0},{52,'P',0},{53,'P',0},{54,'P',0},{55,'P',0},{56,'P',0},{57,'P',0},
    {58,'P',0},{59,'P',1},{60,'P',0},{61,'P',0},{62,'P',0},{63,'P',0},{64,'P',0},{65,'P',0} };
  size_t i;
  memset(clsLevel, -1, sizeof clsLevel);
  for (i = 0; i < sizeof c / sizeof c[0]; i++) { clsLevel[c[i].id] = (signed char)c[i].lvl; clsKind[c[i].id] = c[i].kind; }
}
static const char *const roadN[] = { "motorway", "motorway_link", "trunk", "trunk_link", "primary", "primary_link", "secondary",
  "secondary_link", "tertiary", "tertiary_link", "residential", "unclassified", "living_street", "road", "service", "pedestrian",
  "cycleway", "track", "steps", "path", "footway", "bridleway", NULL };
static const int roadV[] = { 21, 21, 20, 20, 19, 19, 18, 18, 17, 17, 16, 16, 16, 16, 15, 14, 13, 12, 11, 10, 10, 10 };

static int poi_class(void) {
  const char *a = S("amenity"), *s = S("shop");
  static const char *const an[] = { "drinking_water", "water_point", "toilets", "shelter", "bicycle_repair_station", "compressed_air",
                                    "cafe", "fuel", "pharmacy", "hospital", "charging_station", NULL };
  static const int av[] = { 50, 50, 51, 52, 53, 54, 58, 60, 61, 62, 65 };
  static const char *const sn[] = { "bicycle", "supermarket", "convenience", "bakery", NULL };
  static const int sv[] = { 55, 56, 56, 57 };
  static const char *const tn[] = { "viewpoint", "camp_site", NULL };
  static const int tv[] = { 63, 64 };
  static const char *const priv[] = { "private", "no", "customers", NULL };
  static const char *const st[] = { "station", "halt", NULL };
  int c;
  if (!strcmp(a, "toilets") && in(S("access"), priv)) return 0;
  if (!strcmp(a, "charging_station") && !is("bicycle", "yes")) return 0;
  if ((c = map(a, an, av))) return c;
  if ((c = map(s, sn, sv))) return c;
  if (is("tourism", "wilderness_hut") || is("amenity", "shelter")) return 52;
  if ((c = map(S("tourism"), tn, tv))) return c;
  if (in(S("railway"), st)) return 59;
  if (is("natural", "peak")) return 45;
  return 0;
}
static int place_class(void) {
  static const char *const n[] = { "city", "town", "suburb", "borough", "village", "quarter", "neighbourhood", "hamlet", NULL };
  static const int v[] = { 40, 41, 42, 42, 43, 44, 44, 44 };
  return map(S("place"), n, v);
}
static int area_class(void) {
  static const char *const lw[] = { "reservoir", "basin", NULL }, *const le[] = { "park", "garden", "nature_reserve", NULL },
    *const lp[] = { "recreation_ground", "village_green", "cemetery", NULL };
  if (is("natural", "water") || is("waterway", "riverbank") || in(S("landuse"), lw)) return 3;
  if (is("natural", "wood") || is("landuse", "forest")) return 1;
  if (in(S("leisure"), le) || in(S("landuse"), lp)) return 2;
  return 0;
}
static int way_class(int *area) {   // osmpack way_class: the class (0: none), *area set
  static const char *const rl[] = { "rail", "narrow_gauge", "light_rail", NULL }, *const sv[] = { "yard", "siding", "spur", NULL },
    *const st[] = { "stream", "canal", NULL };
  const char *h = T("highway"), *r = S("railway"), *w = S("waterway");
  int c;
  *area = 0;
  if (T("building")) return 0;
  if (h && (c = map(h, roadN, roadV)) && !is("area", "yes")) return c;
  if (in(r, rl) && !in(S("service"), sv) && !T("tunnel")) return 31;
  if (!strcmp(r, "tram")) return 30;
  if (!strcmp(w, "river")) return 26;
  if (in(w, st)) return 25;
  if ((c = area_class())) { *area = 1; return c; }
  return 0;
}

// ------------------------------------------------------------------------------------------------ the places file
typedef struct { u8 k, nl, tl; i32 la, lo; u8 nm[40], tg[48]; } Place;
static Place *places; static size_t nplaces, placesCap;
static const char *const NO_SHELTER[] = { "public_transport", "field_shelter", "parking", NULL };
static const char *const PRIVNO[] = { "private", "no", NULL };
static int places_kind(void) {
  const char *a = S("amenity"), *s = S("shop"), *tr = S("tourism"), *n = S("natural");
  static const char *const huts[] = { "wilderness_hut", "basic_hut", NULL }, *const water[] = { "drinking_water", "water_point", NULL },
    *const pk[] = { "peak", "volcano", NULL }, *const tpriv[] = { "private", "no", "customers", NULL };
  static const char *const sn[] = { "supermarket", "convenience", "bakery", "bicycle", NULL };
  static const int sv[] = { 10, 11, 12, 14 };
  static const char *const an[] = { "fuel", "bicycle_repair_station", "pharmacy", "hospital", NULL };
  static const int av[] = { 13, 14, 15, 16 };
  int k;
  if (!strcmp(tr, "alpine_hut")) return 3;
  if (in(tr, huts) || (!strcmp(a, "shelter") && is("shelter_type", "basic_hut"))) return 2;
  if (!strcmp(a, "shelter")) return in(S("shelter_type"), NO_SHELTER) || in(S("access"), PRIVNO) ? 0 : 1;
  if (!strcmp(tr, "camp_site")) return in(S("access"), PRIVNO) ? 0 : 4;
  if (in(a, water) || (is("man_made", "water_tap") && is("drinking_water", "yes"))) return 5;
  if (!strcmp(n, "spring")) return 6;
  if (!strcmp(a, "toilets")) return in(S("access"), tpriv) ? 0 : 7;
  if (!strcmp(tr, "viewpoint")) return 8;
  if (in(n, pk)) return (*S("name") || *S("ele")) ? 9 : 0;
  if ((k = map(s, sn, sv))) return k;
  return map(a, an, av);
}
static int ele_ok(const char *e, size_t n) {   // re.match(r"^-?\d{1,4}(\.\d+)?$", e) ($ also before a last \n)
  size_t i = 0, d = 0;
  if (n && e[n - 1] == '\n') n--;
  if (i < n && e[i] == '-') i++;
  while (i < n && isdigit((u8)e[i])) { i++; d++; }
  if (d < 1 || d > 4) return 0;
  if (i == n) return 1;
  if (e[i] != '.') return 0;
  i++; d = 0;
  while (i < n && isdigit((u8)e[i])) { i++; d++; }
  return d > 0 && i == n;
}
static size_t ncps(const char *s) {   // len(s.strip()) in characters, for opening_hours
  size_t k = utf8cps(s, strlen(s), cpbuf), a, b;
  for (a = 0; a < k && pyspace(cpbuf[a]); a++) ;
  for (b = k; b > a && pyspace(cpbuf[b - 1]); b--) ;
  return b - a;
}
static void strip_py(const char *s, char *o, size_t max) {   // s.strip() (Python's whitespace), as UTF-8
  size_t k = utf8cps(s, strlen(s), cpbuf), a, b, m = 0, i;
  for (a = 0; a < k && pyspace(cpbuf[a]); a++) ;
  for (b = k; b > a && pyspace(cpbuf[b - 1]); b--) ;
  for (i = a; i < b && m + 4 < max; i++) m += put_utf8(o + m, cpbuf[i]);
  o[m] = 0;
}
static int places_tags(int k, u8 *outb) {
  char parts[8][256]; int np = 0, i;
  char ele[256];
  const char *e = S("ele");
  size_t j, m = 0;
  for (j = 0; e[j] && m < sizeof ele - 1; j++) ele[m++] = e[j] == ',' ? '.' : e[j];   // .replace(",", ".")
  ele[m] = 0;
  char *sp = strchr(ele, ' '); if (sp) *sp = 0;                                          // .split(" ")[0]
  m = strlen(ele); while (m && ele[m - 1] == 'm') ele[--m] = 0;                          // .rstrip("m")
  if ((k == 2 || k == 3 || k == 6 || k == 8 || k == 9) && ele_ok(ele, m)) snprintf(parts[np++], 256, "%lld m", (long long)pyround(strtod(ele, NULL)));
  const char *dw = S("drinking_water");
  if ((k == 5 || k == 6) && !strcmp(dw, "no")) strcpy(parts[np++], "not drinkable");
  else if (k == 6 && !strcmp(dw, "yes")) strcpy(parts[np++], "drinkable");
  else if (k >= 1 && k <= 4 && !strcmp(dw, "yes")) strcpy(parts[np++], "water");
  const char *cap = S("capacity");
  if (k >= 1 && k <= 4 && *cap) {
    const char *c = cap; u64 v = 0; int ok = 1;
    for (; *c; c++) { if (!isdigit((u8)*c)) { ok = 0; break; } if (v < 100000) v = v * 10 + (*c - '0'); }
    if (ok && v > 0 && v < 10000) snprintf(parts[np++], 256, k == 2 || k == 3 ? "%d beds" : "room for %d", (int)v);
  }
  static const char *const shl[] = { "lean_to", "picnic_shelter", "weather_shelter", "rock_shelter", NULL };
  if (k == 1 && in(S("shelter_type"), shl)) { char *q; strcpy(parts[np], S("shelter_type")); for (q = parts[np]; *q; q++) if (*q == '_') *q = ' '; np++; }
  if (k == 14) strcpy(parts[np++], is("shop", "bicycle") ? "shop" : is("service:bicycle:pump", "yes") ? "stand, pump" : "stand");
  if (k == 16 && is("emergency", "yes")) strcpy(parts[np++], "emergency");
  if (is("fee", "yes") && (k == 2 || k == 3 || k == 4 || k == 7)) strcpy(parts[np++], "fee");
  else if (is("fee", "no") && (k == 2 || k == 4 || k == 7)) strcpy(parts[np++], "free");
  const char *oh = S("opening_hours");
  if (*oh && k != 6 && k != 8 && k != 9) { size_t l = ncps(oh); if (l > 0 && l <= 32) strip_py(oh, parts[np++], 256); }
  int n = 0;
  for (i = 0; i < np; i++) {
    u8 p[64]; int pl = cut_cp(parts[i], p, 48);
    if (n + pl + (n ? 2 : 0) > 48) break;
    if (n) { outb[n++] = ','; outb[n++] = ' '; }
    memcpy(outb + n, p, pl); n += pl;
  }
  return n;
}
static void places_add(int k, i64 la, i64 lo) {
  Place *p;
  if (nplaces == placesCap) { placesCap = placesCap ? placesCap * 2 : 1024; places = xrealloc(places, placesCap * sizeof(Place)); }
  p = &places[nplaces++];
  p->k = (u8)k; p->la = (i32)la; p->lo = (i32)lo;
  p->nl = (u8)cut_cp(S("name"), p->nm, 40);
  p->tl = (u8)places_tags(k, p->tg);
}

// ------------------------------------------------------------------------------------------------ the map's tiles
static const int LEVELS[3] = { 400, 1600, 6400 };
#define TOL 16
static const i64 MIN_AREA2[3] = { 0, 2 * 16 * 4096, 2 * 16 * 4096 };   // osmpack MIN_AREA, doubled (areas are kept doubled here)
static int haveBounds;
static double minlat, minlon, maxlat, maxlon, lat0, kx, ky, west, north;
typedef struct { u32 tile, off, len; } Rec;
typedef struct { int nx, ny; double u; Buf arena; Rec *r; size_t nr, cap; } Level;
static Level lv[3];

static void set_bounds(double a, double b, double c, double d) {
  int li;
  minlat = a; minlon = b; maxlat = c; maxlon = d;
  lat0 = (minlat + maxlat) / 2;
  kx = 111195.0 * cos(lat0 * (3.141592653589793 / 180.0)) / 1e7; ky = 111195.0 / 1e7;
  double W = (maxlon - minlon) * 1e7 * kx, H = (maxlat - minlat) * 1e7 * ky;
  west = minlon * 1e7; north = maxlat * 1e7;
  for (li = 0; li < 3; li++) {
    lv[li].u = 4096.0 / LEVELS[li];
    lv[li].nx = (int)ceil(W / LEVELS[li]); lv[li].ny = (int)ceil(H / LEVELS[li]);
    if (lv[li].nx < 1 || lv[li].ny < 1 || lv[li].nx > 65535 || lv[li].ny > 65535) die("the region's bounds are not usable");
  }
  haveBounds = 1;
}
static Buf rec;   // one record being made
static void put(Level *L, i64 tx, i64 ty) {
  if (tx < 0 || tx >= L->nx || ty < 0 || ty >= L->ny) return;
  if (L->nr == L->cap) { L->cap = L->cap ? L->cap * 2 : 65536; L->r = xrealloc(L->r, L->cap * sizeof(Rec)); }
  L->r[L->nr].tile = (u32)(ty * L->nx + tx); L->r[L->nr].off = (u32)L->arena.n; L->r[L->nr].len = (u32)rec.n; L->nr++;
  bput(&L->arena, rec.p, rec.n);
}

// cr * cr / L2, rounded as Python divides two integers (correctly), cr * cr can need 80 bits
typedef struct { u64 hi, lo; } U128;
static U128 mul64(u64 a, u64 b) {
  u64 a0 = a & 0xFFFFFFFFu, a1 = a >> 32, b0 = b & 0xFFFFFFFFu, b1 = b >> 32;
  u64 p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0, p11 = a1 * b1;
  u64 mid = (p00 >> 32) + (p01 & 0xFFFFFFFFu) + (p10 & 0xFFFFFFFFu);
  U128 r; r.lo = (p00 & 0xFFFFFFFFu) | mid << 32; r.hi = p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);
  return r;
}
static int bitlen128(U128 x) { int n = 0; if (x.hi) { u64 h = x.hi; while (h) { n++; h >>= 1; } return n + 64; } u64 l = x.lo; while (l) { n++; l >>= 1; } return n; }
static U128 shl128(U128 x, int s) { U128 r; if (s == 0) return x; if (s >= 64) { r.hi = x.lo << (s - 64); r.lo = 0; } else { r.hi = x.hi << s | x.lo >> (64 - s); r.lo = x.lo << s; } return r; }
static u64 div128(U128 n, u64 d, int *sticky) {   // n / d, the quotient fits 64 bits; d < 2^56
  u64 r = 0, q = 0; int i;
  for (i = 15; i >= 0; i--) {
    u64 byte = (i >= 8 ? n.hi >> ((i - 8) * 8) : n.lo >> (i * 8)) & 0xFF;
    r = r << 8 | byte;
    q = q << 8 | (r / d);
    r %= d;
  }
  *sticky = r != 0;
  return q;
}
static double crdiv(i64 cr, i64 L2) {
  u64 a = (u64)(cr < 0 ? -cr : cr);
  if (a < (1u << 26)) return (double)(i64)(a * a) / (double)L2;   // exact numerator: one rounding, as Python
  U128 N = mul64(a, a);
  int bd = 0; u64 d = (u64)L2; while (d) { bd++; d >>= 1; }
  int s = 54 - (bitlen128(N) - bd) + 1, sticky;   // about 54 or 55 bits of quotient
  if (s < 0) s = 0;
  u64 q = div128(shl128(N, s), (u64)L2, &sticky);
  while (q >= (1ull << 54)) { sticky |= (int)(q & 1); q >>= 1; s--; }
  // q: 54 bits (53 and a guard bit), rounded half to even with the sticky bit
  u64 m = q >> 1;
  if ((q & 1) && (sticky || (m & 1))) m++;
  return ldexp((double)m, -(s - 1));
}

typedef struct { i64 x, y; } Pt;
static u8 *keep; static size_t keepCap;
static u32 *stk; static size_t stkCap;
static size_t dp_int(const Pt *p, size_t n, Pt *out) {   // osmpack dp(): Douglas-Peucker on integer points, the points kept
  size_t i, ns = 0, m = 0;
  if (n < 3) { memcpy(out, p, n * sizeof(Pt)); return n; }
  if (n > keepCap) { keepCap = n; keep = xrealloc(keep, n); }
  if (2 * n + 2 > stkCap) { stkCap = 2 * n + 2; stk = xrealloc(stk, stkCap * sizeof(u32)); }
  memset(keep, 0, n); keep[0] = keep[n - 1] = 1;
  stk[ns++] = 0; stk[ns++] = (u32)(n - 1);
  while (ns) {
    u32 b = stk[--ns], a = stk[--ns];
    i64 ax = p[a].x, ay = p[a].y, dx = p[b].x - ax, dy = p[b].y - ay, L2 = dx * dx + dy * dy;
    double best = -1, d; i64 bi = -1;
    for (i = a + 1; i < b; i++) {
      i64 px = p[i].x, py = p[i].y;
      if (L2 == 0) d = (double)((px - ax) * (px - ax) + (py - ay) * (py - ay));
      else d = crdiv(dx * (py - ay) - dy * (px - ax), L2);
      if (d > best) { best = d; bi = (i64)i; }
    }
    if (best > (double)(TOL * TOL)) { keep[bi] = 1; stk[ns++] = a; stk[ns++] = (u32)bi; stk[ns++] = (u32)bi; stk[ns++] = b; }
  }
  for (i = 0; i < n; i++) if (keep[i]) out[m++] = p[i];
  return m;
}
static int clip_seg(i64 x0, i64 y0, i64 x1, i64 y1, i64 xmin, i64 ymin, i64 xmax, i64 ymax, i64 *o) {
  double t0 = 0.0, t1 = 1.0;
  i64 dx = x1 - x0, dy = y1 - y0;
  i64 P[4] = { -dx, dx, -dy, dy }, Q[4] = { x0 - xmin, xmax - x0, y0 - ymin, ymax - y0 };
  int k;
  for (k = 0; k < 4; k++) {
    if (P[k] == 0) { if (Q[k] < 0) return 0; }
    else {
      double r = (double)Q[k] / (double)P[k];
      if (P[k] < 0) { if (r > t1) return 0; if (r > t0) t0 = r; }
      else { if (r < t0) return 0; if (r < t1) t1 = r; }
    }
  }
  o[0] = pyround((double)x0 + t0 * (double)dx); o[1] = pyround((double)y0 + t0 * (double)dy);
  o[2] = pyround((double)x0 + t1 * (double)dx); o[3] = pyround((double)y0 + t1 * (double)dy);
  return 1;
}
static Pt *cpA, *cpB; static size_t cpCap;
static size_t clip_poly(const Pt *ring, size_t n, i64 xmin, i64 ymin, i64 xmax, i64 ymax) {   // into cpA; Sutherland-Hodgman
  size_t need = 2 * n + 8, nin, nout = n, i;
  int edge;
  if (need > cpCap) { cpCap = need * 2; cpA = xrealloc(cpA, cpCap * sizeof(Pt)); cpB = xrealloc(cpB, cpCap * sizeof(Pt)); }
  memcpy(cpA, ring, n * sizeof(Pt));
  for (edge = 0; edge < 4; edge++) {
    if (!nout) break;
    Pt *inp = cpA, *out = cpB, prev;
    nin = nout; nout = 0;
    #define INSIDE(q) (edge == 0 ? (q).x >= xmin : edge == 1 ? (q).x <= xmax : edge == 2 ? (q).y >= ymin : (q).y <= ymax)
    #define CUT(pp, qq) do { Pt c_; i64 x0 = (pp).x, y0 = (pp).y, x1 = (qq).x, y1 = (qq).y; \
      if (edge < 2) { i64 xe = edge == 0 ? xmin : xmax; double t = (double)(xe - x0) / (double)(x1 - x0); c_.x = xe; c_.y = pyround((double)y0 + t * (double)(y1 - y0)); } \
      else { i64 ye = edge == 2 ? ymin : ymax; double t = (double)(ye - y0) / (double)(y1 - y0); c_.x = pyround((double)x0 + t * (double)(x1 - x0)); c_.y = ye; } \
      out[nout++] = c_; } while (0)
    prev = inp[nin - 1];
    for (i = 0; i < nin; i++) {
      Pt q = inp[i];
      if (INSIDE(q)) { if (!INSIDE(prev)) CUT(prev, q); out[nout++] = q; }
      else if (INSIDE(prev)) CUT(prev, q);
      prev = q;
    }
    cpB = cpA; cpA = out;
  }
  return nout;
}
static i64 area2(const Pt *r, size_t n) {   // twice the area (osmpack ring_area * 2), exact
  i64 s = 0; size_t i;
  for (i = 0; i < n; i++) { const Pt *a = &r[(i + n - 1) % n], *b = &r[i]; s += a->x * b->y - b->x * a->y; }
  return s < 0 ? -s : s;
}
static void rec_pts(const Pt *p, size_t n) { i64 px = 0, py = 0; size_t i; for (i = 0; i < n; i++) { bvar(&rec, zz(p[i].x - px)); bvar(&rec, zz(p[i].y - py)); px = p[i].x; py = p[i].y; } }

// one feature of the map: class, kind ('P', 'L', 'A'), rings of points (lat, lon x 1e7), its name (UTF-8)
typedef struct { size_t n; const i32 *la, *lo; } Ring;
static Pt *gp, *gq; static size_t gCap;
typedef struct { u32 tile; size_t start, n; } Piece;
static Piece *pcs; static size_t npcs, pcsCap; static Pt *pcp; static size_t npcp, pcpCap;
static Pt **ringP; static size_t *ringN, ringCap; static Pt *ringBuf; static size_t ringBufCap;

static void emit_level(int li, int c, char kind, const Ring *rings, int nr, const char *name) {
  Level *L = &lv[li];
  double u = L->u;
  size_t i, tot = 0;
  int r;
  for (r = 0; r < nr; r++) tot += rings[r].n + 1;
  if (tot > gCap) { gCap = tot * 2; gp = xrealloc(gp, gCap * sizeof(Pt)); gq = xrealloc(gq, gCap * sizeof(Pt)); }
  if (kind == 'P') {
    i64 x = pyround(((double)rings[0].lo[0] - west) * kx * u), y = pyround((north - (double)rings[0].la[0]) * ky * u);
    i64 tx = fdiv(x, 4096), ty = fdiv(y, 4096), lx = x - tx * 4096, ly = y - ty * 4096;
    u8 nb[40]; int nl = enc_cut(name, nb, 40);
    rec.n = 0;
    bbyte(&rec, (u8)c); bbyte(&rec, (u8)(lx & 255)); bbyte(&rec, (u8)(lx >> 8)); bbyte(&rec, (u8)(ly & 255)); bbyte(&rec, (u8)(ly >> 8));
    bbyte(&rec, (u8)nl); bput(&rec, nb, nl);
    put(L, tx, ty);
    return;
  }
  if (kind == 'L') {
    size_t n = rings[0].n, m;
    for (i = 0; i < n; i++) { gp[i].x = pyround(((double)rings[0].lo[i] - west) * kx * u); gp[i].y = pyround((north - (double)rings[0].la[i]) * ky * u); }
    m = dp_int(gp, n, gq);
    if (m < 2) return;
    npcs = 0; npcp = 0;
    for (i = 0; i + 1 < m; i++) {
      i64 x0 = gq[i].x, y0 = gq[i].y, x1 = gq[i + 1].x, y1 = gq[i + 1].y, tx, ty, s[4];
      for (tx = fdiv(x0 < x1 ? x0 : x1, 4096); tx <= fdiv(x0 > x1 ? x0 : x1, 4096); tx++)
        for (ty = fdiv(y0 < y1 ? y0 : y1, 4096); ty <= fdiv(y0 > y1 ? y0 : y1, 4096); ty++) {
          if (!clip_seg(x0, y0, x1, y1, tx * 4096, ty * 4096, tx * 4096 + 4096, ty * 4096 + 4096, s)) continue;
          if (s[0] == s[2] && s[1] == s[3]) continue;
          Pt a = { s[0] - tx * 4096, s[1] - ty * 4096 }, b = { s[2] - tx * 4096, s[3] - ty * 4096 };
          // the tile's last line, if this goes on from its end
          u32 tile = (tx < 0 || ty < 0 || tx >= L->nx || ty >= L->ny) ? 0xFFFFFFFFu : (u32)(ty * L->nx + tx);
          i64 k; Piece *last = NULL;
          for (k = (i64)npcs - 1; k >= 0; k--) if (pcs[k].tile == tile && (tile != 0xFFFFFFFFu)) { last = &pcs[k]; break; }
          if (tile == 0xFFFFFFFFu) continue;   // put() would drop it
          if (last && last->start + last->n == npcp && pcp[npcp - 1].x == a.x && pcp[npcp - 1].y == a.y) {
            if (npcp + 1 > pcpCap) { pcpCap = pcpCap ? pcpCap * 2 : 4096; pcp = xrealloc(pcp, pcpCap * sizeof(Pt)); }
            pcp[npcp++] = b; last->n++;
          } else if (last && pcp[last->start + last->n - 1].x == a.x && pcp[last->start + last->n - 1].y == a.y) {
            // the last line of this tile is not at the end of the pool: move it there and go on
            size_t need = npcp + last->n + 1, j;
            if (need > pcpCap) { pcpCap = need * 2; pcp = xrealloc(pcp, pcpCap * sizeof(Pt)); }
            for (j = 0; j < last->n; j++) pcp[npcp + j] = pcp[last->start + j];
            last->start = npcp; npcp += last->n;
            pcp[npcp++] = b; last->n++;
          } else {
            if (npcs == pcsCap) { pcsCap = pcsCap ? pcsCap * 2 : 256; pcs = xrealloc(pcs, pcsCap * sizeof(Piece)); }
            if (npcp + 2 > pcpCap) { pcpCap = pcpCap ? pcpCap * 2 : 4096; if (pcpCap < npcp + 2) pcpCap = npcp + 2; pcp = xrealloc(pcp, pcpCap * sizeof(Pt)); }
            pcs[npcs].tile = tile; pcs[npcs].start = npcp; pcs[npcs].n = 2; npcs++;
            pcp[npcp++] = a; pcp[npcp++] = b;
          }
        }
    }
    for (i = 0; i < npcs; i++) {
      rec.n = 0; bbyte(&rec, (u8)c); bvar(&rec, pcs[i].n); rec_pts(pcp + pcs[i].start, pcs[i].n);
      put(L, pcs[i].tile % L->nx, pcs[i].tile / L->nx);
    }
    return;
  }
  // an area: each ring thinned (closed for that), rings under 3 points dropped, small ones left out of coarse levels
  if ((size_t)nr > ringCap) { ringCap = nr * 2; ringP = xrealloc(ringP, ringCap * sizeof(Pt *)); ringN = xrealloc(ringN, ringCap * sizeof(size_t)); }
  if (tot > ringBufCap) { ringBufCap = tot * 2; ringBuf = xrealloc(ringBuf, ringBufCap * sizeof(Pt)); }
  int nk = 0; size_t used = 0; i64 asum = 0;
  i64 xmn = INT64_MAX, xmx = INT64_MIN, ymn = INT64_MAX, ymx = INT64_MIN;
  for (r = 0; r < nr; r++) {
    size_t n = rings[r].n, m;
    for (i = 0; i < n; i++) { gp[i].x = pyround(((double)rings[r].lo[i] - west) * kx * u); gp[i].y = pyround((north - (double)rings[r].la[i]) * ky * u); }
    gp[n] = gp[0];
    m = dp_int(gp, n + 1, ringBuf + used);
    if (m == 0) continue;
    m--;   // [:-1]
    if (m < 3) continue;
    ringP[nk] = ringBuf + used; ringN[nk] = m; used += m + 1; nk++;
  }
  if (!nk) return;
  for (r = 0; r < nk; r++) asum += area2(ringP[r], ringN[r]);
  if (asum < MIN_AREA2[li]) return;
  for (r = 0; r < nk; r++) for (i = 0; i < ringN[r]; i++) {
    Pt q = ringP[r][i];
    if (q.x < xmn) xmn = q.x;
    if (q.x > xmx) xmx = q.x;
    if (q.y < ymn) ymn = q.y;
    if (q.y > ymx) ymx = q.y;
  }
  i64 tx0 = fdiv(xmn, 4096), tx1 = fdiv(xmx, 4096), ty0 = fdiv(ymn, 4096), ty1 = fdiv(ymx, 4096), tx, ty;
  if (tx0 < 0) tx0 = 0;
  if (ty0 < 0) ty0 = 0;
  if (tx1 > L->nx - 1) tx1 = L->nx - 1;
  if (ty1 > L->ny - 1) ty1 = L->ny - 1;
  for (tx = tx0; tx <= tx1; tx++)
    for (ty = ty0; ty <= ty1; ty++) {
      int nout = 0;
      rec.n = 0; bbyte(&rec, (u8)c);
      size_t cntPos = rec.n; bbyte(&rec, 0);   // the ring count goes here (fewer than 128: one byte; else redone below)
      static Buf body;
      body.n = 0;
      for (r = 0; r < nk; r++) {
        size_t cn = clip_poly(ringP[r], ringN[r], tx * 4096, ty * 4096, tx * 4096 + 4096, ty * 4096 + 4096), k, q = 0;
        if (!cn) continue;
        for (k = 0; k < cn; k++) { cpA[k].x -= tx * 4096; cpA[k].y -= ty * 4096; }
        // [p for i, p in enumerate(cr) if p != cr[i - 1]]: against the list before, the first against the last
        if (cn > cpCap) die("internal: clip");
        for (k = 0; k < cn; k++) { Pt pr = cpA[(k + cn - 1) % cn]; if (cpA[k].x != pr.x || cpA[k].y != pr.y) cpB[q++] = cpA[k]; }
        if (q >= 3 && area2(cpB, q) > 0) {
          Buf save = rec; rec = body;
          bvar(&rec, q); rec_pts(cpB, q);
          body = rec; rec = save;
          nout++;
        }
      }
      if (!nout) continue;
      rec.n = cntPos; bvar(&rec, (u64)nout); bput(&rec, body.p, body.n);
      put(L, tx, ty);
    }
}

// features seen before the bounds are known (an extract without <bounds>: they come from the nodes then)
typedef struct { int c; i32 la, lo; char *name; } Pend;
static Pend *pend; static size_t npend, pendCap;
static void emit(int c, char kind, const Ring *rings, int nr, const char *name) {
  int li;
  if (!haveBounds) {
    if (kind != 'P') die("internal: a way before the bounds");
    if (npend == pendCap) { pendCap = pendCap ? pendCap * 2 : 1024; pend = xrealloc(pend, pendCap * sizeof(Pend)); }
    pend[npend].c = c; pend[npend].la = rings[0].la[0]; pend[npend].lo = rings[0].lo[0]; pend[npend].name = strdup(name);
    npend++;
    return;
  }
  for (li = 0; li < 3; li++) if (clsLevel[c] >= li) emit_level(li, c, kind, rings, nr, name);
}
static void bounds_now(void) {   // no <bounds>: those of all nodes, as osmpack
  size_t i;
  if (haveBounds) return;
  if (!nodeIds.n) die("the extract has no nodes");
  set_bounds(minla / 1e7, minlo / 1e7, maxla / 1e7, maxlo / 1e7);
  for (i = 0; i < npend; i++) {
    Ring r = { 1, &pend[i].la, &pend[i].lo };
    emit(pend[i].c, 'P', &r, 1, pend[i].name);
    free(pend[i].name);
  }
  free(pend); pend = NULL; npend = 0;
}

// ------------------------------------------------------------------------------------------------ finishing elements
static i32 *wla, *wlo; static size_t wCap;
static i32 *codes; static size_t codesCap;
static void finish_node(void) {
  int c = place_class(), pk;
  if (!c) c = poi_class();
  if (c && c < 50 && c != 45 && !*S("name")) return;
  if (c) { Ring r = { 1, &curLa, &curLo }; emit(c, 'P', &r, 1, S("name")); }
  if (c == 53 && is("service:bicycle:pump", "yes")) { Ring r = { 1, &curLa, &curLo }; emit(54, 'P', &r, 1, S("name")); }
  if (ntag && (pk = places_kind())) places_add(pk, curLa, curLo);
}

// graph.py bike(): (class, factor, flags) of a way for bikes; 0: not for bikes
#define F_AB 1
#define F_BA 2
#define F_BAD 4
#define F_PUSH 8
static int bike(int *cls, int *fac, int *flags) {
  static const char *const cn[] = { "cycleway", "path", "bridleway", "footway", "track", "pedestrian", "living_street", "residential",
    "unclassified", "road", "service", "tertiary", "tertiary_link", "secondary", "secondary_link", "primary", "primary_link", NULL };
  static const int cv[] = { 13, 10, 10, 9, 12, 14, 16, 16, 16, 16, 15, 17, 17, 18, 18, 19, 19 };
  static const char *const OK[] = { "yes", "designated", "permissive", NULL };
  static const char *const NOACC[] = { "no", "private", "agricultural", "forestry", "delivery", NULL };
  static const char *const BAD[] = { "sett", "cobblestone", "unhewn_cobblestone", "cobblestone:flattened", "paving_stones:rough", NULL };
  static const char *const UNPAVED[] = { "unpaved", "gravel", "fine_gravel", "dirt", "earth", "ground", "pebblestone", "woodchips", "rock", NULL };
  static const char *const SOFT[] = { "grass", "sand", "mud", "grass_paver", NULL };
  static const char *const LANES[] = { "lane", "track", "shared_lane", "share_busway", "separate", NULL };
  static const char *const FPB[] = { "footway", "pedestrian", "bridleway", NULL };
  static const char *const grades[] = { "grade3", "grade4", "grade5", NULL };
  static const char *const lanekeys[] = { "cycleway", "cycleway:right", "cycleway:left", "cycleway:both", NULL };
  static const char *const contrakeys[] = { "cycleway", "cycleway:left", "cycleway:right", "cycleway:both", NULL };
  static const char *const yes[] = { "yes", "true", "1", NULL }, *const neg[] = { "-1", "reverse", NULL },
    *const rev[] = { "reversible", "alternating", NULL }, *const no1[] = { "no", "-1", NULL }, *const rb[] = { "roundabout", "circular", NULL };
  static const int base[20] = { [13] = 85, [10] = 105, [9] = 115, [12] = 115, [14] = 115, [16] = 100, [15] = 110, [17] = 115, [18] = 140, [19] = 170 };
  const char *h = T("highway"), *b, *s, *ow, *ob;
  int c, f, fl = 0, ab = 1, ba = 1, contra = 0, i;
  if (!h || !(c = map(h, cn, cv)) || is("area", "yes")) return 0;
  b = S("bicycle");
  if (!strcmp(b, "no")) return 0;
  if ((in(S("access"), NOACC) || in(S("vehicle"), NOACC)) && !in(b, OK)) return 0;
  if (in(h, FPB) && !in(b, OK)) return 0;
  f = base[c];
  if (is("bicycle_road", "yes") || is("cyclestreet", "yes")) f = 85;
  else if ((c == 10 || c == 12) && !strcmp(b, "designated")) f = 90;
  else if (c >= 17 && c <= 19) {
    for (i = 0; lanekeys[i]; i++) { const char *v = S(lanekeys[i]); if (in(v, LANES) || startswith(v, "opposite")) { f = c == 17 ? 105 : c == 18 ? 110 : 120; break; } }
  }
  s = S("surface");
  if (in(s, BAD)) { f = f * 13 / 10; fl |= F_BAD; }
  else if (in(s, UNPAVED)) { f = f * 5 / 4; fl |= F_BAD; }
  else if (in(s, SOFT)) { f = f * 9 / 5; fl |= F_BAD; }
  else if (!*s && in(S("tracktype"), grades)) { f = f * 5 / 4; fl |= F_BAD; }
  if (!strcmp(b, "dismount") || !strcmp(b, "use_sidepath")) { if (f < 400) f = 400; fl |= F_PUSH; }
  ow = T("oneway"); if (!ow) ow = "no";
  if (in(S("junction"), rb) && !T("oneway")) ow = "yes";
  if (in(ow, yes)) ba = 0;
  else if (in(ow, neg)) ab = 0;
  else if (in(ow, rev)) return 0;
  ob = S("oneway:bicycle");
  if (!strcmp(ob, "no")) contra = 1;
  for (i = 0; !contra && contrakeys[i]; i++) if (startswith(S(contrakeys[i]), "opposite")) contra = 1;
  if (in(S("cycleway:left:oneway"), no1) || in(S("cycleway:right:oneway"), no1)) contra = 1;
  if (contra) ab = ba = 1;
  else if (in(ob, yes)) { ab = 1; ba = 0; }
  else if (!strcmp(ob, "-1")) { ab = 0; ba = 1; }
  *cls = c; *fac = f; *flags = fl | (ab ? F_AB : 0) | (ba ? F_BA : 0);
  return 1;
}
static int doGraph = 1, doPlaces = 1;
static u32 nbike;
static void finish_way(void) {
  size_t i, n = nnds, np = 0;
  int area, wc, pc, pk, c, f, fl;
  if (n > codesCap) { codesCap = n * 2; codes = xrealloc(codes, codesCap * sizeof(i32)); }
  for (i = 0; i < n; i++) codes[i] = node_code(nds[i]);
  // every way's refs, for relations
  ids_add(&wayIds, curId);
  if (wayIds.n >= wcap) { wcap = wcap ? wcap * 2 : 65536; wayOff = xrealloc(wayOff, (wcap + 1) * sizeof(u32)); }
  wayOff[wayIds.n - 1] = nrefs;
  if (fwrite(codes, sizeof(i32), n, refsF) != n) die("cannot write to the work folder (full?)");
  if ((u64)nrefs + n > 0xFFFFFFF0u) die("too many way nodes");
  nrefs += (u32)n; wayOff[wayIds.n] = nrefs;
  // graph.py: a usable way of at least 2 nodes
  if (doGraph && n >= 2 && bike(&c, &f, &fl)) {
    u8 h[8] = { (u8)c, (u8)fl, (u8)(f & 255), (u8)(f >> 8), (u8)(n & 255), (u8)(n >> 8 & 255), (u8)(n >> 16 & 255), (u8)(n >> 24) };
    if (fwrite(h, 1, 8, bikeF) != 8 || fwrite(codes, sizeof(i32), n, bikeF) != n) die("cannot write to the work folder (full?)");
    nbike++;
  }
  // osmpack: the map
  wc = way_class(&area);
  pk = ntag ? places_kind() : 0;
  pc = poi_class();
  if (wc || pc || pk) {
    if (n > wCap) { wCap = n * 2; wla = xrealloc(wla, wCap * sizeof(i32)); wlo = xrealloc(wlo, wCap * sizeof(i32)); }
    for (i = 0; i < n; i++) if (codes[i] >= 0) { wla[np] = nla[codes[i]]; wlo[np] = nlo[codes[i]]; np++; }
    if (np < 2) return;
  }
  if (wc) {
    if (area) {
      if (nds[0] != nds[n - 1] || np < 4) return;
      Ring r = { np - 1, wla, wlo };
      emit(wc, 'A', &r, 1, "");
    } else { Ring r = { np, wla, wlo }; emit(wc, 'L', &r, 1, S("name")); }
  }
  if (pc) {   // a shop or camp site drawn as an area: its middle
    i64 sa = 0, so = 0; i32 la, lo;
    for (i = 0; i < np; i++) { sa += wla[i]; so += wlo[i]; }
    la = (i32)fdiv(sa, (i64)np); lo = (i32)fdiv(so, (i64)np);
    Ring r = { 1, &la, &lo };
    emit(pc, 'P', &r, 1, S("name"));
  }
  if (pk) {   // a hut, camp site or shop drawn as an outline: its middle, as for the tiles
    size_t rn = (nds[0] == nds[n - 1] && np > 2) ? np - 1 : np;
    i64 sa = 0, so = 0;
    for (i = 0; i < rn; i++) { sa += wla[i]; so += wlo[i]; }
    places_add(pk, fdiv(sa, (i64)rn), fdiv(so, (i64)rn));
  }
}

// osmpack assemble(): closed rings from a multipolygon's ways
typedef struct { i32 *p; size_t n; } Seq;
static void seq_free(Seq *s) { free(s->p); s->p = NULL; s->n = 0; }
static Seq seq_cat(const i32 *a, size_t na, int ra, const i32 *b, size_t nb, int rb) {   // a (reversed if ra) then b (reversed if rb)
  Seq s; size_t i;
  s.n = na + nb; s.p = xmalloc((s.n ? s.n : 1) * sizeof(i32));
  for (i = 0; i < na; i++) s.p[i] = ra ? a[na - 1 - i] : a[i];
  for (i = 0; i < nb; i++) s.p[na + i] = rb ? b[nb - 1 - i] : b[i];
  return s;
}
typedef struct { i32 *la, *lo; size_t n; } Line;
static void finish_relation(void) {
  int c;
  size_t i, k;
  if (!is("type", "multipolygon")) return;
  if (!(c = area_class())) return;
  Seq *segs = xmalloc((nmem + 1) * sizeof(Seq)); size_t ns = 0;
  for (i = 0; i < nmem; i++) {
    i64 w = ids_find(&wayIds, mem[i]);
    if (w < 0) continue;
    size_t a = wayOff[w], b = wayOff[w + 1];
    segs[ns].n = b - a; segs[ns].p = xmalloc((b - a + 1) * sizeof(i32));
    if (b > a && pread(refsFd, segs[ns].p, (b - a) * sizeof(i32), (off_t)a * sizeof(i32)) != (ssize_t)((b - a) * sizeof(i32))) die("cannot read the work folder");
    if (!segs[ns].n) { free(segs[ns].p); continue; }   // a way without nodes (Python would stop here)
    ns++;
  }
  Line *rings = NULL, *open_ = NULL; size_t nrings = 0, nopen = 0;
  while (ns) {
    Seq ring = segs[--ns];
    while (ring.p[0] != ring.p[ring.n - 1]) {
      int found = 0;
      for (k = 0; k < ns; k++) {
        Seq sg = segs[k], nr;
        if (sg.p[0] == ring.p[ring.n - 1]) nr = seq_cat(ring.p, ring.n, 0, sg.p + 1, sg.n - 1, 0);          // ring += sg[1:]
        else if (sg.p[sg.n - 1] == ring.p[ring.n - 1]) nr = seq_cat(ring.p, ring.n, 0, sg.p, sg.n - 1, 1);  // ring += sg[-2::-1]
        else if (sg.p[sg.n - 1] == ring.p[0]) nr = seq_cat(sg.p, sg.n - 1, 0, ring.p, ring.n, 0);           // ring = sg[:-1] + ring
        else if (sg.p[0] == ring.p[0]) nr = seq_cat(sg.p + 1, sg.n - 1, 1, ring.p, ring.n, 0);             // ring = sg[:0:-1] + ring
        else continue;
        seq_free(&ring); ring = nr; found = 1;
        break;
      }
      if (!found) break;
      seq_free(&segs[k]);
      memmove(segs + k, segs + k + 1, (ns - k - 1) * sizeof(Seq)); ns--;
    }
    int closed = ring.p[0] == ring.p[ring.n - 1];
    size_t m = closed ? ring.n - 1 : ring.n, np = 0;
    Line L; L.la = xmalloc((m + 1) * sizeof(i32)); L.lo = xmalloc((m + 1) * sizeof(i32));
    for (i = 0; i < m; i++) if (ring.p[i] >= 0) { L.la[np] = nla[ring.p[i]]; L.lo[np] = nlo[ring.p[i]]; np++; }
    L.n = np;
    seq_free(&ring);
    if (closed && np >= 3) { rings = xrealloc(rings, (nrings + 1) * sizeof(Line)); rings[nrings++] = L; }
    else if (!closed && np >= 2) { open_ = xrealloc(open_, (nopen + 1) * sizeof(Line)); open_[nopen++] = L; }
    else { free(L.la); free(L.lo); }
  }
  free(segs);
  // a relation cut by the extract's edge leaves open chains: joined end to nearest end, what is left closed
  while (nopen) {
    Line ring = open_[--nopen];
    while (nopen) {
      u64 bd = 0; size_t bk = 0; int brev = 0, have = 0, rv;
      for (k = 0; k < nopen; k++)
        for (rv = 0; rv < 2; rv++) {
          Line *cl = &open_[k];
          i64 ala = rv ? cl->la[cl->n - 1] : cl->la[0], alo = rv ? cl->lo[cl->n - 1] : cl->lo[0];
          i64 d1 = ala - ring.la[ring.n - 1], d2 = alo - ring.lo[ring.n - 1];
          u64 d = (u64)(d1 * d1) + (u64)(d2 * d2);
          if (!have || d < bd) { bd = d; bk = k; brev = rv; have = 1; }
        }
      i64 e1 = ring.la[0] - ring.la[ring.n - 1], e2 = ring.lo[0] - ring.lo[ring.n - 1];
      u64 dclose = (u64)(e1 * e1) + (u64)(e2 * e2);
      if (dclose <= bd) break;
      Line cl = open_[bk];
      memmove(open_ + bk, open_ + bk + 1, (nopen - bk - 1) * sizeof(Line)); nopen--;
      ring.la = xrealloc(ring.la, (ring.n + cl.n) * sizeof(i32)); ring.lo = xrealloc(ring.lo, (ring.n + cl.n) * sizeof(i32));
      for (i = 0; i < cl.n; i++) { size_t j = brev ? cl.n - 1 - i : i; ring.la[ring.n + i] = cl.la[j]; ring.lo[ring.n + i] = cl.lo[j]; }
      ring.n += cl.n;
      free(cl.la); free(cl.lo);
    }
    if (ring.n >= 3) { rings = xrealloc(rings, (nrings + 1) * sizeof(Line)); rings[nrings++] = ring; }
    else { free(ring.la); free(ring.lo); }
  }
  free(open_);
  if (nrings) {
    Ring *rr = xmalloc(nrings * sizeof(Ring));
    for (i = 0; i < nrings; i++) { rr[i].n = rings[i].n; rr[i].la = rings[i].la; rr[i].lo = rings[i].lo; }
    emit(c, 'A', rr, (int)nrings, "");
    free(rr);
  }
  for (i = 0; i < nrings; i++) { free(rings[i].la); free(rings[i].lo); }
  free(rings);
}

// ------------------------------------------------------------------------------------------------ reading the XML
static const char *attr(const char *s, size_t n, const char *pat, size_t *len) {   // the value after pat, up to '"'
  size_t pl = strlen(pat);
  const char *p = s, *e = s + n;
  while (p + pl <= e) {
    const char *q = memchr(p, pat[0], e - p);
    if (!q || q + pl > e) return NULL;
    if (!memcmp(q, pat, pl)) {
      const char *v = q + pl, *z = memchr(v, '"', e - v);
      if (!z) return NULL;
      *len = z - v;
      return v;
    }
    p = q + 1;
  }
  return NULL;
}
static int digits(const char *v, size_t n, u64 *out) {   // \d+ then '"'
  u64 x = 0; size_t i;
  if (!n) return 0;
  for (i = 0; i < n; i++) { if (!isdigit((u8)v[i])) return 0; x = x * 10 + (v[i] - '0'); }
  *out = x; return 1;
}
static int coord(const char *s, size_t n, const char *pat, i32 *out) {   // ' lat="([-0-9.]+)"' then round(float * 1e7)
  size_t l, i; char b[40];
  const char *v = attr(s, n, pat, &l);
  if (!v || !l || l >= sizeof b) return 0;
  for (i = 0; i < l; i++) if (!(isdigit((u8)v[i]) || v[i] == '-' || v[i] == '.')) return 0;
  memcpy(b, v, l); b[l] = 0;
  char *end; double d = strtod(b, &end);
  if (*end) return 0;
  *out = (i32)pyround(d * 1e7);
  return 1;
}
static int selfclosed(const char *s, size_t n) { while (n && (s[n - 1] == ' ' || s[n - 1] == '\t')) n--; return n >= 2 && s[n - 2] == '/' && s[n - 1] == '>'; }
static void start(int kind, u64 id) { cur = kind; curId = id; tagb.n = 0; ntag = 0; nnds = 0; nmem = 0; }
static int seenEnd, inRel;
static u64 nNodes, nWays, nRels;

static void line(const char *s, size_t n) {
  size_t l;
  const char *v;
  u64 id;
  while (n && (*s == ' ' || *s == '\t')) { s++; n--; }
  if (n < 4 || *s != '<') return;
  if (!strncmp(s, "<node ", 6)) {
    i32 la, lo;
    if (!(v = attr(s, n, " id=\"", &l)) || !digits(v, l, &id)) return;
    if (!coord(s, n, " lat=\"", &la) || !coord(s, n, " lon=\"", &lo)) { cur = E_NONE; return; }   // a node without a place
    if (wayIds.n || inRel) die("a node after the ways: the extract is not sorted");
    ids_add(&nodeIds, id);
    if (nodeIds.n > ncap) { ncap = ncap ? ncap + ncap / 2 : 1 << 20; nla = xrealloc(nla, ncap * sizeof(i32)); nlo = xrealloc(nlo, ncap * sizeof(i32)); }
    nla[nodeIds.n - 1] = la; nlo[nodeIds.n - 1] = lo;
    if (la < minla) minla = la;
    if (la > maxla) maxla = la;
    if (lo < minlo) minlo = lo;
    if (lo > maxlo) maxlo = lo;
    nNodes++;
    if (!selfclosed(s, n)) { start(E_NODE, id); curLa = la; curLo = lo; } else cur = E_NONE;
  } else if (!strncmp(s, "<tag ", 5)) {
    if (cur == E_NONE) return;
    if (n < 8 || strncmp(s, "<tag k=\"", 8)) return;
    const char *k = s + 8, *e = s + n, *kq = memchr(k, '"', e - k);
    if (!kq || e - kq < 5 || strncmp(kq, "\" v=\"", 5)) return;
    const char *val = kq + 5, *vq = memchr(val, '"', e - val);
    if (!vq) return;
    if (ntag >= (int)(sizeof tagk / sizeof tagk[0])) return;
    if ((size_t)(kq - k) * 4 + 8 > sizeof unbuf || (size_t)(vq - val) * 4 + 8 > sizeof unbuf) return;
    size_t m = unescape(k, kq - k, unbuf);
    tagk[ntag] = (u32)tagb.n; bput(&tagb, unbuf, m); bbyte(&tagb, 0);
    m = unescape(val, vq - val, unbuf);
    tagv[ntag] = (u32)tagb.n; bput(&tagb, unbuf, m); bbyte(&tagb, 0);
    ntag++;
  } else if (!strncmp(s, "<nd ", 4)) {
    if (cur != E_WAY) return;
    if (!(v = attr(s, n, "<nd ref=\"", &l)) || !digits(v, l, &id)) return;
    if (nnds == ndscap) { ndscap = ndscap ? ndscap * 2 : 1024; nds = xrealloc(nds, ndscap * sizeof(u64)); }
    nds[nnds++] = id;
  } else if (!strncmp(s, "<member ", 8)) {
    if (cur != E_REL) return;
    if (strncmp(s, "<member type=\"way\" ref=\"", 24)) return;   // only ways count (and Python's pattern wants the three in this order)
    if (!(v = attr(s, n, " ref=\"", &l)) || !digits(v, l, &id)) return;
    if (!attr(v, n - (v - s), "\" role=\"", &l)) return;
    if (nmem == memcap) { memcap = memcap ? memcap * 2 : 256; mem = xrealloc(mem, memcap * sizeof(u64)); }
    mem[nmem++] = id;
  } else if (!strncmp(s, "<way ", 5)) {
    if (inRel) die("a way after the relations: the extract is not sorted");
    if (!haveBounds) bounds_now();
    if (!(v = attr(s, n, " id=\"", &l)) || !digits(v, l, &id)) { cur = E_NONE; return; }
    if (selfclosed(s, n)) cur = E_NONE; else start(E_WAY, id);
    nWays++;
  } else if (!strncmp(s, "<relation ", 10)) {
    if (!inRel) {   // the ways are done: their refs can be read back
      inRel = 1;
      if (fflush(refsF)) die("cannot write to the work folder (full?)");
      if ((refsFd = open(refsPath, O_RDONLY)) < 0) die("cannot read the work folder");
    }
    if (!(v = attr(s, n, " id=\"", &l)) || !digits(v, l, &id)) { cur = E_NONE; return; }
    if (selfclosed(s, n)) cur = E_NONE; else start(E_REL, id);
    nRels++;
  } else if (!strncmp(s, "</node>", 7) || !strncmp(s, "</way>", 6) || !strncmp(s, "</relation>", 11)) {
    if (cur == E_NODE) finish_node();
    else if (cur == E_WAY) finish_way();
    else if (cur == E_REL) finish_relation();
    cur = E_NONE;
  } else if (!strncmp(s, "<bounds ", 8)) {
    static const char *p[4] = { " minlat=\"", " minlon=\"", " maxlat=\"", " maxlon=\"" };
    double b[4]; int i; char t[40];
    for (i = 0; i < 4; i++) {
      if (!(v = attr(s, n, p[i], &l)) || !l || l >= sizeof t) return;
      memcpy(t, v, l); t[l] = 0;
      char *end; b[i] = strtod(t, &end);
      if (*end) return;
    }
    if (!haveBounds) set_bounds(b[0], b[1], b[2], b[3]);
  } else if (!strncmp(s, "</osm>", 6)) seenEnd = 1;
}
static void read_input(void) {
  size_t cap = 1 << 22, len = 0, pos = 0;
  u8 *buf = xmalloc(cap);
  u64 total = 0;
  int eof = 0;
  double tp = 0;
  for (;;) {
    if (!eof && len - pos < cap / 2) {
      if (pos) { memmove(buf, buf + pos, len - pos); len -= pos; pos = 0; }
      while (len < cap) {
        ssize_t r = read(0, buf + len, cap - len);
        if (r < 0) { if (errno == EINTR) continue; die("cannot read the input"); }
        if (r == 0) { eof = 1; break; }
        len += r; total += r;
        if (len > cap / 2) break;
      }
    }
    if (pos >= len && eof) break;
    // the next line: up to \n or \r (Python reads with universal newlines)
    u8 *p = buf + pos, *e = buf + len, *q = p;
    while (q < e && *q != '\n' && *q != '\r') {
      u8 *a = memchr(q, '\n', e - q), *b = memchr(q, '\r', (a ? a : e) - q);
      q = b ? b : a ? a : e;
    }
    if (q == e && !eof) {
      if (pos == 0) { cap *= 2; buf = xrealloc(buf, cap); }   // a line longer than the buffer
      else { memmove(buf, buf + pos, len - pos); len -= pos; pos = 0; }
      ssize_t r;
      do r = read(0, buf + len, cap - len); while (r < 0 && errno == EINTR);
      if (r < 0) die("cannot read the input");
      if (r == 0) eof = 1; else { len += r; total += r; }
      continue;
    }
    line((char *)p, q - p);
    pos = q - buf + (q < e ? 1 : 0);
    if (((nNodes + nWays + nRels) & 0xFFFF) == 0) {
      double t = now();
      if (t - tp > 2) { tp = t; progress(inRel ? "read relations" : nWays ? "read ways" : "read nodes", (int)(total >> 20)); }
    }
  }
  free(buf);
  fprintf(stderr, "read: %llu MB of XML, %llu nodes, %llu ways, %llu relations, %.0f s\n", (unsigned long long)(total >> 20),
          (unsigned long long)nNodes, (unsigned long long)nWays, (unsigned long long)nRels, now() - t0);
}

// ------------------------------------------------------------------------------------------------ writing the map
static void wfile(const char *name, const void *p, size_t n) {
  char path[700], tmp[720];
  FILE *f;
  snprintf(path, sizeof path, "%s/%s", outdir, name);
  snprintf(tmp, sizeof tmp, "%s.tmp", path);
  if (!(f = fopen(tmp, "wb"))) die("cannot write %s", path);
  if (n && fwrite(p, 1, n, f) != n) { fclose(f); unlink(tmp); die("cannot write %s (full?)", path); }
  if (fclose(f)) { unlink(tmp); die("cannot write %s (full?)", path); }
  if (rename(tmp, path)) die("cannot write %s", path);
}
static Level *sortL;
static int rec_cmp(const void *a, const void *b) {
  const Rec *x = a, *y = b;
  if (x->tile != y->tile) return x->tile < y->tile ? -1 : 1;
  u8 cx = sortL->arena.p[x->off], cy = sortL->arena.p[y->off];
  if (cx != cy) return cx < cy ? -1 : 1;
  return x->off < y->off ? -1 : x->off > y->off;   // stable: the order they came in
}
static size_t write_level(int li) {
  Level *L = &lv[li];
  Buf idx = { 0 }, dat = { 0 };
  size_t i = 0, biggest = 0, withData = 0;
  u32 t, ntiles = (u32)L->nx * (u32)L->ny;
  char name[16];
  sortL = L;
  qsort(L->r, L->nr, sizeof(Rec), rec_cmp);
  bput(&idx, "OGI1", 4);
  bbyte(&idx, (u8)(L->nx & 255)); bbyte(&idx, (u8)(L->nx >> 8)); bbyte(&idx, (u8)(L->ny & 255)); bbyte(&idx, (u8)(L->ny >> 8));
  for (t = 0; t <= ntiles; t++) {
    u32 o = (u32)dat.n;
    u8 le[4] = { (u8)o, (u8)(o >> 8), (u8)(o >> 16), (u8)(o >> 24) };
    size_t j = i, st;
    bput(&idx, le, 4);
    if (t == ntiles) break;
    while (j < L->nr && L->r[j].tile == t) j++;
    if (j == i) continue;
    st = dat.n;
    bvar(&dat, j - i);
    for (; i < j; i++) bput(&dat, L->arena.p + L->r[i].off, L->r[i].len);
    if (dat.n - st > biggest) biggest = dat.n - st;
    withData++;
  }
  if (dat.n > 0xFFFFFFFFu) die("level %d is too big", li);
  snprintf(name, sizeof name, "l%d.idx", li); wfile(name, idx.p, idx.n);
  snprintf(name, sizeof name, "l%d.dat", li); wfile(name, dat.p, dat.n);
  fprintf(stderr, "level %d (%d m tiles): %dx%d, %lu tiles with data, %.1f MB, largest tile %lu bytes, %.0f s\n", li, LEVELS[li], L->nx, L->ny,
          (unsigned long)withData, dat.n / 1e6, (unsigned long)biggest, now() - t0);
  size_t total = idx.n + dat.n;
  bfree(&idx); bfree(&dat); bfree(&L->arena); free(L->r); L->r = NULL; L->nr = L->cap = 0;
  return total;
}

// ------------------------------------------------------------------------------------------------ writing the places
static int place_cmp(const void *a, const void *b) {   // the tuple (lat, lon, kind, name, tags), as Python sorts it
  const Place *x = a, *y = b;
  int c;
  if (x->la != y->la) return x->la < y->la ? -1 : 1;
  if (x->lo != y->lo) return x->lo < y->lo ? -1 : 1;
  if (x->k != y->k) return x->k < y->k ? -1 : 1;
  c = memcmp(x->nm, y->nm, x->nl < y->nl ? x->nl : y->nl); if (c) return c;
  if (x->nl != y->nl) return x->nl < y->nl ? -1 : 1;
  c = memcmp(x->tg, y->tg, x->tl < y->tl ? x->tl : y->tl); if (c) return c;
  return x->tl < y->tl ? -1 : x->tl > y->tl;
}
static size_t write_places(void) {
  size_t i, n = 0, out = 0;
  Buf b = { 0 };
  i64 pla = 0, plo = 0;
  for (i = 0; i < nplaces; i++) {   // only those inside the bounds, at 1e-5 degrees (la7, lo7 in la, lo from here on)
    Place p = places[i];
    double fa = p.la / 1e7, fo = p.lo / 1e7;
    if (!(minlat <= fa && fa <= maxlat && minlon <= fo && fo <= maxlon)) continue;
    p.la = (i32)pyround(p.la / 100.0); p.lo = (i32)pyround(p.lo / 100.0);
    places[n++] = p;
  }
  qsort(places, n, sizeof(Place), place_cmp);
  for (i = 0; i < n; i++) if (!i || place_cmp(&places[i], &places[out - 1])) places[out++] = places[i];   // the same twice: once
  size_t est = 8;   // osmpack PLACES_MAX, PLACES_BYTES: what the app reads at most (apps/Offgrid/map.h: PLMAX, PLFILE)
  for (i = 0; i < out; i++) est += 5 + places[i].nl + places[i].tl;
  if (out > 40000 || est > 3000000) {
    fprintf(stderr, "places: %lu places, about %lu KB: more than the app reads (40000 places, 3 MB). No places file written; "
            "make the region smaller.\n", (unsigned long)out, (unsigned long)(est / 1000));
    free(places); places = NULL;
    return 0;
  }
  bput(&b, "OGP1", 4);
  { u8 le[4] = { (u8)out, (u8)(out >> 8), (u8)(out >> 16), (u8)(out >> 24) }; bput(&b, le, 4); }
  for (i = 0; i < out; i++) {
    Place *p = &places[i];
    bbyte(&b, p->k); bvar(&b, zz(p->la - pla)); bvar(&b, zz(p->lo - plo)); pla = p->la; plo = p->lo;
    bbyte(&b, p->nl); bput(&b, p->nm, p->nl); bbyte(&b, p->tl); bput(&b, p->tg, p->tl);
  }
  wfile("places", b.p, b.n);
  fprintf(stderr, "places: %lu in %.1f KB\n", (unsigned long)out, b.n / 1e3);
  n = b.n;
  bfree(&b); free(places); places = NULL;
  return n;
}

// ------------------------------------------------------------------------------------------------ the bike graph (graph.py)
typedef struct { double hi, lo; } DL;
static DL dl_mul(double x, double y) { DL r; r.hi = x * y; r.lo = fma(x, y, -r.hi); return r; }
static DL dl_fast_sum(double a, double b) { DL r; r.hi = a + b; r.lo = (a - r.hi) + b; return r; }
static double pyhypot(double a, double b) {   // CPython's math.hypot (vector_norm), to the last bit
  double vec[2] = { fabs(a), fabs(b) }, max = vec[0] > vec[1] ? vec[0] : vec[1];
  double x, h, scale, csum = 1.0, frac1 = 0.0, frac2 = 0.0;
  DL pr, sm;
  int max_e, i;
  if (max == 0.0) return max;
  frexp(max, &max_e);
  scale = ldexp(1.0, -max_e);
  for (i = 0; i < 2; i++) { x = vec[i] * scale; pr = dl_mul(x, x); sm = dl_fast_sum(csum, pr.hi); csum = sm.hi; frac1 += pr.lo; frac2 += sm.lo; }
  h = sqrt(csum - 1.0 + (frac1 + frac2));
  pr = dl_mul(-h, h); sm = dl_fast_sum(csum, pr.hi); csum = sm.hi; frac1 += pr.lo; frac2 += sm.lo;
  x = csum - 1.0 + (frac1 + frac2);
  h += x / (2.0 * h);
  return h / scale;
}
typedef struct { double s, c; } Sum;   // Python's sum() of floats (3.12 and later: Neumaier)
static void sadd(Sum *z, double x) { double t = z->s + x; if (fabs(z->s) >= fabs(x)) z->c += (z->s - t) + x; else z->c += (x - t) + z->s; z->s = t; }
static double sval(const Sum *z) { return (z->c != 0 && isfinite(z->c)) ? z->s + z->c : z->s; }
static double gkx;
static double dist(i32 i, i32 j) { return pyhypot((double)((i64)nlo[i] - nlo[j]) * gkx, (double)((i64)nla[i] - nla[j]) * 0.0111195); }

typedef struct { i32 a, b; u32 in0, nin; double L; u8 c, fl; u16 f; } Seg;
static Seg *sg; static size_t nsg, sgCap;
static Iv inner;
static void seg_add(i32 a, i32 b, const i32 *in, size_t nin, double L, int c, int fl, int f) {
  size_t i;
  if (nsg == sgCap) { sgCap = sgCap ? sgCap * 2 : 65536; sg = xrealloc(sg, sgCap * sizeof(Seg)); }
  Seg *s = &sg[nsg++];
  s->a = a; s->b = b; s->in0 = (u32)inner.n; s->nin = (u32)nin; s->L = L; s->c = (u8)c; s->fl = (u8)fl; s->f = (u16)f;
  for (i = 0; i < nin; i++) ipush(&inner, in[i]);
}
static int swapfl(int fl) { return (fl & ~3) | ((fl & 1) << 1) | ((fl & 2) >> 1); }
// global node index -> local number, in the order of first appearance (as a Python dict keeps its keys)
static i32 *hkey, *hval; static u32 hcap, nloc; static i32 *locG;
static i32 loc(i32 g, int add) {
  u32 h = ((u32)g * 2654435761u) & (hcap - 1);
  while (hkey[h] >= 0) { if (hkey[h] == g) return hval[h]; h = (h + 1) & (hcap - 1); }
  if (!add) return -1;
  hkey[h] = g; hval[h] = (i32)nloc; locG[nloc] = g;
  return (i32)nloc++;
}
static u32 *gz; static i32 *gord;
static int zcmp(const void *a, const void *b) {
  i32 x = *(const i32 *)a, y = *(const i32 *)b;
  if (gz[x] != gz[y]) return gz[x] < gz[y] ? -1 : 1;
  return locG[x] < locG[y] ? -1 : locG[x] > locG[y];   // the same 10 m cell: by node index (graph.py: Python's set order)
}
static i32 *gnum;
static u32 *sidx;
static int segcmp(const void *a, const void *b) {
  const Seg *x = &sg[*(const u32 *)a], *y = &sg[*(const u32 *)b];
  i32 xa = gnum[loc(x->a, 0)], xb = gnum[loc(x->b, 0)], ya = gnum[loc(y->a, 0)], yb = gnum[loc(y->b, 0)];
  if (xa != ya) return xa < ya ? -1 : 1;
  if (xb != yb) return xb < yb ? -1 : 1;
  return *(const u32 *)a < *(const u32 *)b ? -1 : 1;   // stable
}
static i32 root(i32 *par, i32 x) { while (par[x] != x) { par[x] = par[par[x]]; x = par[x]; } return x; }
static i64 e6(i64 v) { return v >= 0 ? (v + 5) / 10 : -((-v + 5) / 10); }
static size_t dp_geo(const i32 *la, const i32 *lo, size_t n, u32 *outIdx) {   // graph.py dp(): indices kept, tolerance 2 m
  static double *X, *Y; static size_t cap;
  size_t i, ns = 0, m = 0;
  if (n < 3) { for (i = 0; i < n; i++) outIdx[i] = (u32)i; return n; }
  if (n > cap) { cap = n * 2; X = xrealloc(X, cap * sizeof(double)); Y = xrealloc(Y, cap * sizeof(double)); }
  if (n > keepCap) { keepCap = n; keep = xrealloc(keep, n); }
  if (2 * n + 2 > stkCap) { stkCap = 2 * n + 2; stk = xrealloc(stk, stkCap * sizeof(u32)); }
  for (i = 0; i < n; i++) { X[i] = (double)lo[i] * gkx; Y[i] = (double)la[i] * 0.0111195; }
  memset(keep, 0, n); keep[0] = keep[n - 1] = 1;
  stk[ns++] = 0; stk[ns++] = (u32)(n - 1);
  while (ns) {
    u32 b = stk[--ns], a = stk[--ns];
    double ax = X[a], ay = Y[a], dx = X[b] - ax, dy = Y[b] - ay, L2 = dx * dx + dy * dy, best = -1, d;
    i64 bi = -1;
    for (i = a + 1; i < b; i++) {
      double px = X[i], py = Y[i];
      if (L2 == 0) d = (px - ax) * (px - ax) + (py - ay) * (py - ay);
      else {
        double t = ((px - ax) * dx + (py - ay) * dy) / L2, ex, ey;
        if (!(t < 1.0)) t = 1.0;
        if (!(t > 0.0)) t = 0.0;
        ex = ax + t * dx - px; ey = ay + t * dy - py;
        d = ex * ex + ey * ey;
      }
      if (d > best) { best = d; bi = (i64)i; }
    }
    if (best > 4.0) { keep[bi] = 1; stk[ns++] = a; stk[ns++] = (u32)bi; stk[ns++] = (u32)bi; stk[ns++] = b; }
  }
  for (i = 0; i < n; i++) if (keep[i]) outIdx[m++] = (u32)i;
  return m;
}
static size_t build_graph(void) {
  FILE *f = fopen(bikePath, "rb");
  u8 h[8], *use;
  i32 *w = NULL; size_t wcapx = 0, i, k;
  u32 nn = (u32)nNodes, r;
  int pass;
  double lat0g;
  if (!f) die("cannot read the work folder");
  lat0g = (double)(minla + maxla) / 2e7;
  gkx = 0.0111195 * cos(lat0g * (3.141592653589793 / 180.0));
  use = calloc(nn ? nn : 1, 1);
  if (!use) die("out of memory");
  // pass 0: how often each node is used (an end counts twice: it is always a junction); pass 1: the segments
  for (pass = 0; pass < 2; pass++) {
    rewind(f);
    for (r = 0; r < nbike; r++) {
      size_t n;
      if (fread(h, 1, 8, f) != 8) die("cannot read the work folder");
      n = h[4] | h[5] << 8 | h[6] << 16 | (size_t)h[7] << 24;
      if (n > wcapx) { wcapx = n * 2; w = xrealloc(w, wcapx * sizeof(i32)); }
      if (fread(w, sizeof(i32), n, f) != n) die("cannot read the work folder");
      int c = h[0], fl = h[1], fac = h[2] | h[3] << 8;
      size_t s0 = 0;
      for (i = 0; i <= n; i++) {   // a node missing from the extract splits the way
        if (i < n && w[i] >= 0) continue;
        size_t len = i - s0;
        const i32 *part = w + s0;
        if (len >= 2) {
          if (pass == 0) {
            for (k = 0; k < len; k++) { int add = (k == 0 || k == len - 1) ? 2 : 1; use[part[k]] = (u8)(use[part[k]] + add > 255 ? 255 : use[part[k]] + add); }
          } else {
            size_t st = 0;
            for (k = 1; k < len; k++) {
              if (use[part[k]] < 2) continue;
              i32 a = part[st], b = part[k];
              size_t nin = k - st - 1, q;
              Sum L = { 0, 0 };
              for (q = st; q < k; q++) sadd(&L, dist(part[q], part[q + 1]));
              if (a != b || nin >= 2) {
                if (a == b) {   // a loop on one junction: cut in two at its middle, which becomes a junction too
                  size_t m = nin / 2; i32 mid = part[st + 1 + m];
                  Sum L1 = { 0, 0 };
                  for (q = st; q < st + m + 1; q++) sadd(&L1, dist(part[q], part[q + 1]));
                  double l = sval(&L), l1 = sval(&L1);
                  seg_add(a, mid, part + st + 1, m, l1, c, fl, fac);
                  seg_add(mid, b, part + st + 2 + m, nin - m - 1, l - l1, c, fl, fac);
                } else seg_add(a, b, part + st + 1, nin, sval(&L), c, fl, fac);
              }
              st = k;
            }
          }
        }
        s0 = i + 1;
      }
    }
    progress("graph", pass ? 30 : 15);
  }
  fclose(f); free(w); free(use);
  unlink(bikePath); bikePath[0] = 0;
  if (!nsg) { fprintf(stderr, "graph: no way for bikes in the extract: no graph\n"); return 0; }
  // the nodes at segment ends, numbered as Python's dict would keep them
  for (hcap = 1024; hcap < nsg * 4; hcap *= 2) ;
  hkey = xmalloc(hcap * sizeof(i32)); hval = xmalloc(hcap * sizeof(i32)); locG = xmalloc((2 * nsg + 1) * sizeof(i32));
  for (i = 0; i < hcap; i++) hkey[i] = -1;
  for (i = 0; i < nsg; i++) { loc(sg[i].a, 1); loc(sg[i].b, 1); }
  u32 *ifirst = calloc(nloc + 1, sizeof(u32)), *ilist = xmalloc(2 * nsg * sizeof(u32)), *fill = calloc(nloc + 1, sizeof(u32));
  u8 *alive = xmalloc(nsg);
  if (!ifirst || !fill) die("out of memory");
  for (i = 0; i < nsg; i++) { ifirst[loc(sg[i].a, 0) + 1]++; ifirst[loc(sg[i].b, 0) + 1]++; }
  for (i = 0; i < nloc; i++) ifirst[i + 1] += ifirst[i];
  for (i = 0; i < nsg; i++) { i32 la_ = loc(sg[i].a, 0), lb = loc(sg[i].b, 0); ilist[ifirst[la_] + fill[la_]++] = (u32)i; ilist[ifirst[lb] + fill[lb]++] = (u32)i; }
  free(fill);
  memset(alive, 1, nsg);
  // a node where only two segments meet, alike and one after the other, is no junction: the two become one
  for (r = 0; r < nloc; r++) {
    if (ifirst[r + 1] - ifirst[r] != 2) continue;
    u32 si_ = ilist[ifirst[r]], sj_ = ilist[ifirst[r] + 1];
    i32 n = locG[r];
    if (si_ == sj_ || !alive[si_] || !alive[sj_]) continue;
    Seg A = sg[si_], B = sg[sj_];
    if (A.a == A.b || B.a == B.b || A.c != B.c || A.f != B.f) continue;
    int ra = A.a == n, rb = B.b == n;   // orient: A ends at n, B starts at n
    i32 Aa = ra ? A.b : A.a, Bb = rb ? B.a : B.b;
    int Afl = ra ? swapfl(A.fl) : A.fl, Bfl = rb ? swapfl(B.fl) : B.fl;
    if (Afl != Bfl || Aa == Bb) continue;
    u32 in0 = (u32)inner.n;
    for (k = 0; k < A.nin; k++) ipush(&inner, inner.p[A.in0 + (ra ? A.nin - 1 - k : k)]);
    ipush(&inner, n);
    for (k = 0; k < B.nin; k++) ipush(&inner, inner.p[B.in0 + (rb ? B.nin - 1 - k : k)]);
    Seg M = { Aa, Bb, in0, A.nin + 1 + B.nin, A.L + B.L, A.c, (u8)Afl, A.f };
    sg[si_] = M; alive[sj_] = 0;
    i32 far = loc(Bb, 0);   // the far end of B now belongs to A
    for (k = ifirst[far]; k < ifirst[far + 1]; k++) if (ilist[k] == sj_) ilist[k] = si_;
  }
  free(ifirst); free(ilist);
  progress("graph", 45);
  // the largest connected part (by segments; of two as large, the one met first)
  i32 *par = xmalloc(nloc * sizeof(i32));
  u32 *size = calloc(nloc, sizeof(u32));
  if (!size) die("out of memory");
  for (r = 0; r < nloc; r++) par[r] = (i32)r;
  for (i = 0; i < nsg; i++) if (alive[i]) { i32 ra = root(par, loc(sg[i].a, 0)), rb = root(par, loc(sg[i].b, 0)); if (ra != rb) par[ra] = rb; }
  for (i = 0; i < nsg; i++) if (alive[i]) size[root(par, loc(sg[i].a, 0))]++;
  i32 big = -1; u32 bigN = 0; size_t total = 0, dropped;
  for (i = 0; i < nsg; i++) if (alive[i]) { i32 rt = root(par, loc(sg[i].a, 0)); total++; if (size[rt] > bigN) { bigN = size[rt]; big = rt; } }
  for (i = 0; i < nsg; i++) if (alive[i] && root(par, loc(sg[i].a, 0)) != big) alive[i] = 0;
  dropped = total - bigN;
  free(size);
  // graph nodes in Z order (cells of about 10 m)
  u8 *usedN = calloc(nloc, 1);
  if (!usedN) die("out of memory");
  i64 s0 = INT64_MAX, w0 = INT64_MAX;
  u32 N = 0;
  for (i = 0; i < nsg; i++) if (alive[i]) { usedN[loc(sg[i].a, 0)] = 1; usedN[loc(sg[i].b, 0)] = 1; }
  gord = xmalloc(nloc * sizeof(i32));
  for (r = 0; r < nloc; r++) if (usedN[r]) { gord[N++] = (i32)r; i32 g = locG[r]; if (nla[g] < s0) s0 = nla[g]; if (nlo[g] < w0) w0 = nlo[g]; }
  free(usedN); free(par);
  gz = xmalloc(nloc * sizeof(u32));
  for (i = 0; i < N; i++) {
    i32 g = locG[gord[i]];
    u64 x = (u64)((nlo[g] - w0) / 1000), y = (u64)((nla[g] - s0) / 1000); u32 z = 0; int bit;
    for (bit = 0; bit < 16; bit++) z |= (u32)((x >> bit) & 1) << (2 * bit) | (u32)((y >> bit) & 1) << (2 * bit + 1);
    gz[gord[i]] = z;
  }
  qsort(gord, N, sizeof(i32), zcmp);
  gnum = xmalloc(nloc * sizeof(i32));
  for (r = 0; r < nloc; r++) gnum[r] = -1;
  for (i = 0; i < N; i++) gnum[gord[i]] = (i32)i;
  free(gz);
  // a: the lower number (the shape turned with it); sorted by (a, b)
  u32 S = 0;
  sidx = xmalloc(nsg * sizeof(u32));
  for (i = 0; i < nsg; i++) if (alive[i]) {
    Seg *s = &sg[i];
    if (gnum[loc(s->a, 0)] > gnum[loc(s->b, 0)]) {
      i32 t = s->a; s->a = s->b; s->b = t; s->fl = (u8)swapfl(s->fl);
      for (k = 0; k < s->nin / 2; k++) { i32 q = inner.p[s->in0 + k]; inner.p[s->in0 + k] = inner.p[s->in0 + s->nin - 1 - k]; inner.p[s->in0 + s->nin - 1 - k] = q; }
    }
    sidx[S++] = (u32)i;
  }
  free(alive);
  qsort(sidx, S, sizeof(u32), segcmp);
  // the kinds of segment: (class, flags, factor), sorted
  u32 kinds[256], nk = 0, kk;
  for (i = 0; i < S; i++) {
    Seg *s = &sg[sidx[i]]; u32 key = (u32)s->c << 24 | (u32)s->fl << 16 | s->f;
    for (kk = 0; kk < nk && kinds[kk] != key; kk++) ;
    if (kk == nk) { if (nk == 255) die("graph: more than 255 kinds of segment"); kinds[nk++] = key; }
  }
  for (kk = 1; kk < nk; kk++) { u32 v = kinds[kk]; int j = (int)kk - 1; while (j >= 0 && kinds[j] > v) { kinds[j + 1] = kinds[j]; j--; } kinds[j + 1] = v; }
  progress("graph", 60);
  Buf nodes = { 0 }, sb = { 0 }, shp = { 0 }, out = { 0 };
  i64 pla = 0, plo = 0;
  for (i = 0; i < N; i++) {
    i32 g = locG[gord[i]]; i64 la = e6(nla[g]), lo = e6(nlo[g]);
    bvar(&nodes, zz(la - pla)); bvar(&nodes, zz(lo - plo)); pla = la; plo = lo;
  }
  u32 P = 0, pa = 0, one = 0;
  i32 *sla = NULL, *slo = NULL; u32 *kept = NULL; size_t scap = 0;
  for (i = 0; i < S; i++) {
    Seg *s = &sg[sidx[i]];
    u32 A = (u32)gnum[loc(s->a, 0)], B = (u32)gnum[loc(s->b, 0)], key = (u32)s->c << 24 | (u32)s->fl << 16 | s->f;
    i64 L = pyround(s->L * 10);
    for (kk = 0; kinds[kk] != key; kk++) ;
    bvar(&sb, A - pa); bvar(&sb, B - A); bvar(&sb, (u64)(L < 1 ? 1 : L)); bbyte(&sb, (u8)kk); pa = A;
    if ((s->fl & 3) != 3) one++;
    size_t n = s->nin + 2, m;
    if (n > scap) { scap = n * 2; sla = xrealloc(sla, scap * sizeof(i32)); slo = xrealloc(slo, scap * sizeof(i32)); kept = xrealloc(kept, scap * sizeof(u32)); }
    sla[0] = nla[s->a]; slo[0] = nlo[s->a];
    for (k = 0; k < s->nin; k++) { i32 g = inner.p[s->in0 + k]; sla[k + 1] = nla[g]; slo[k + 1] = nlo[g]; }
    sla[n - 1] = nla[s->b]; slo[n - 1] = nlo[s->b];
    m = dp_geo(sla, slo, n, kept);
    size_t nkeep = m >= 2 ? m - 2 : 0;
    bvar(&shp, nkeep); P += (u32)nkeep;
    pla = e6(sla[0]); plo = e6(slo[0]);
    for (k = 1; k + 1 < m; k++) { i64 la = e6(sla[kept[k]]), lo = e6(slo[kept[k]]); bvar(&shp, zz(la - pla)); bvar(&shp, zz(lo - plo)); pla = la; plo = lo; }
  }
  free(sla); free(slo); free(kept);
  u32 hd[9] = { N, S, P, nk, 0, 0, (u32)nodes.n, (u32)sb.n, (u32)shp.n };
  i32 l0 = (i32)pyround(lat0g * 1e7);
  bput(&out, "OGR1", 4);
  for (kk = 0; kk < 3; kk++) { u8 le[4] = { (u8)hd[kk], (u8)(hd[kk] >> 8), (u8)(hd[kk] >> 16), (u8)(hd[kk] >> 24) }; bput(&out, le, 4); }
  bbyte(&out, (u8)nk); bbyte(&out, (u8)(nk >> 8)); bbyte(&out, 0); bbyte(&out, 0);
  { u32 v = (u32)l0; u8 le[4] = { (u8)v, (u8)(v >> 8), (u8)(v >> 16), (u8)(v >> 24) }; bput(&out, le, 4); }
  for (kk = 6; kk < 9; kk++) { u8 le[4] = { (u8)hd[kk], (u8)(hd[kk] >> 8), (u8)(hd[kk] >> 16), (u8)(hd[kk] >> 24) }; bput(&out, le, 4); }
  while (out.n < 48) bbyte(&out, 0);
  for (kk = 0; kk < nk; kk++) { bbyte(&out, (u8)(kinds[kk] >> 24)); bbyte(&out, (u8)(kinds[kk] >> 16)); bbyte(&out, (u8)(kinds[kk] & 255)); bbyte(&out, (u8)(kinds[kk] >> 8 & 255)); }
  bput(&out, nodes.p, nodes.n); bput(&out, sb.p, sb.n); bput(&out, shp.p, shp.n);
  wfile("graph", out.p, out.n);
  fprintf(stderr, "graph: %u nodes, %u segments (%u one way), %u shape points, %lu segments off the main network left out; %.2f MB, %.0f s\n",
          N, S, one, P, (unsigned long)dropped, out.n / 1e6, now() - t0);
  size_t sz = out.n;
  bfree(&nodes); bfree(&sb); bfree(&shp); bfree(&out);
  free(sg); free(inner.p); free(hkey); free(hval); free(locG); free(gord); free(gnum); free(sidx);
  return sz;
}

// ------------------------------------------------------------------------------------------------ main
static void on_signal(int s) { (void)s; cleanup(); _exit(1); }
int main(int argc, char **argv) {
  const char *name = "Map", *source = "OpenStreetMap";
  char date[32];
  int i, li;
  size_t total = 0;
  time_t tt = time(NULL);
  strftime(date, sizeof date, "%Y-%m-%d", localtime(&tt));
  if (argc < 3) {
    fputs("usage: gzip -dc REGION.osm.gz | mapbuild OUTDIR WORKDIR [--name NAME] [--date YYYY-MM-DD] [--source TEXT]\n"
          "                                  [--progress FILE] [--no-graph] [--no-places]\n", stderr);
    return 2;
  }
  snprintf(outdir, sizeof outdir, "%s", argv[1]);
  snprintf(wd, sizeof wd, "%s", argv[2]);
  for (i = 3; i < argc; i++) {
    if (!strcmp(argv[i], "--no-graph")) doGraph = 0;
    else if (!strcmp(argv[i], "--no-places")) doPlaces = 0;
    else if (i + 1 < argc && !strcmp(argv[i], "--name")) name = argv[++i];
    else if (i + 1 < argc && !strcmp(argv[i], "--date")) snprintf(date, sizeof date, "%s", argv[++i]);
    else if (i + 1 < argc && !strcmp(argv[i], "--source")) source = argv[++i];
    else if (i + 1 < argc && !strcmp(argv[i], "--progress")) snprintf(progPath, sizeof progPath, "%s", argv[++i]);
    else { fprintf(stderr, "mapbuild: what is %s?\n", argv[i]); return 2; }
  }
  if (strchr(name, '\n') || strchr(source, '\n')) { fputs("mapbuild: a name on one line, please\n", stderr); return 2; }
  t0 = now();
  signal(SIGTERM, on_signal); signal(SIGINT, on_signal); signal(SIGHUP, on_signal); signal(SIGPIPE, on_signal);
  if (mkdir(wd, 0755) == 0) wdMade = 1;
  else if (errno != EEXIST) die("cannot make the work folder %s", wd);
  if (mkdir(outdir, 0755) == 0) outMade = 1;
  else if (errno != EEXIST) die("cannot make %s", outdir);
  snprintf(refsPath, sizeof refsPath, "%s/refs.tmp", wd);
  snprintf(bikePath, sizeof bikePath, "%s/bike.tmp", wd);
  if (!(refsF = fopen(refsPath, "wb+"))) die("cannot write to the work folder %s", wd);
  if (!(bikeF = fopen(bikePath, "wb+"))) die("cannot write to the work folder %s", wd);
  classes();
  progress("read nodes", 0);
  read_input();
  if (!seenEnd) die("the input stopped before </osm> (a download cut short, or a broken gzip): no pack");
  bounds_now();
  if (fflush(bikeF) || fclose(bikeF)) die("cannot write to the work folder (full?)");
  fclose(refsF); if (refsFd >= 0) close(refsFd);
  unlink(refsPath); refsPath[0] = 0;
  ids_free(&nodeIds); ids_free(&wayIds); free(wayOff); free(missId); free(missCode); free(nds); free(mem); bfree(&tagb);
  free(gp); free(gq); free(pcs); free(pcp); free(ringBuf); free(ringP); free(ringN); free(cpA); free(cpB); bfree(&rec);
  free(wla); free(wlo); free(codes);
  for (li = 0; li < 3; li++) { progress("tiles", li * 33); total += write_level(li); }
  {
    Buf b = { 0 }; char t[200];
    bput(&b, "name ", 5); bput(&b, name, strlen(name)); bbyte(&b, '\n');
    snprintf(t, sizeof t, "bbox %.5f %.5f %.5f %.5f\nlat0 %.5f\nlevels %d %d %d\n", minlat, minlon, maxlat, maxlon, lat0, LEVELS[0], LEVELS[1], LEVELS[2]);
    bput(&b, t, strlen(t));
    for (li = 0; li < 3; li++) { snprintf(t, sizeof t, "grid%d %d %d\n", li, lv[li].nx, lv[li].ny); bput(&b, t, strlen(t)); }
    snprintf(t, sizeof t, "date %s\nsource ", date); bput(&b, t, strlen(t)); bput(&b, source, strlen(source));
    bput(&b, "\nattribution \xA9 OpenStreetMap contributors (ODbL)\nlicence Open Database License 1.0, openstreetmap.org/copyright\n", strlen("\nattribution \xA9 OpenStreetMap contributors (ODbL)\nlicence Open Database License 1.0, openstreetmap.org/copyright\n"));
    wfile("info", b.p, b.n); total += b.n; bfree(&b);
  }
  if (doPlaces) { progress("places", 0); total += write_places(); }
  if (doGraph) { progress("graph", 0); total += build_graph(); }
  if (bikePath[0]) { unlink(bikePath); bikePath[0] = 0; }
  free(nla); free(nlo);
  ok = 1;
  cleanup();
  progress("done", 100);
  fprintf(stderr, "pack: %.1f MB in %s, %.0f s, at most %ld KB in memory\n", total / 1e6, outdir, now() - t0, peakKB());
  return 0;
}
