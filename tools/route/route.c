// route: a bike route on the graph of an Offgrid map pack (PALM/Offgrid/maps/<id>/graph, made by tools/osmpack/graph.py).
// Static, libc only; built for the Kindle by build.sh. Started by pumpkinos-kindle/route.sh, one route per run.
//
//   route [-s] GRAPH LAT1 LON1 LAT2 LON2
//
// Both points are put on the nearest segment of the graph (anywhere along it, not only at a junction), then A* finds the
// cheapest way between them (cost: length times the segment's factor, see graph.py; one way streets only the allowed way).
// Writes to stdout:
//   ok METRES MINUTES SNAP1 SNAP2 N     length of the route, minutes at 18 km/h, metres from each point to where it was put
//   note TEXT                           (0 to 2 lines) when a point is more than 100 m from the nearest way
//   LAT LON                             N lines, the route thinned to 3 m (more when there would be more than 1000 points)
//   s SEG DIR                           with -s: the segments used, in order (DIR 0: a to b, 1: b to a), for graph.py verify
// or "error: TEXT" and exit status 1. Memory: about 20 bytes per node and 20 per segment, plus the shapes (Frankfurt's
// region: about 14 MB for a moment); the file itself is read once.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>

#define INF 0xFFFFFFFFu
#define SRC_AB 0xFFFFFFFEu   // the first node, reached from the start along the start's segment a to b
#define SRC_BA 0xFFFFFFFDu
#define MAXOUT 1000
#define NOTE_M 100
#define FAR_M 5000

static uint32_t N, S, P, NA;
static int32_t *lat, *lon;            // degrees x 1e6
static uint32_t *sa, *sb, *slen;      // ends, length (dm)
static uint8_t *sat;                  // the segment's kind: an index into the attributes
static uint8_t acls[256], afl[256];
static uint16_t afac[256];
static uint32_t *first, *adj;         // node n: adj[first[n] .. first[n+1]), each seg << 1 | end
static uint8_t *shp, *shpEnd;         // the shape section, as in the file
static double kx, ky;                 // decimetres per 1e-6 degree

static void die(const char *m) { printf("error: %s\n", m); exit(1); }
static void *mem(size_t n) { void *p = malloc(n ? n : 1); if (!p) die("Not enough memory for the route."); return p; }

static const uint8_t *rp, *rend;
static uint32_t rv(void) {
  uint32_t v = 0; int s = 0;
  for (;;) {
    if (rp >= rend || s > 28) die("The route data of this map is damaged.");
    uint8_t b = *rp++;
    v |= (uint32_t)(b & 0x7F) << s; s += 7;
    if (!(b & 0x80)) return v;
  }
}
static int32_t rz(void) { uint32_t v = rv(); return (int32_t)(v >> 1) ^ -(int32_t)(v & 1); }
static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static void load(const char *path) {
  FILE *f = fopen(path, "rb");
  uint8_t h[48], *buf;
  uint32_t bn, bs, bp, i;
  if (!f) die("This map has no route data. Make it with tools/osmpack/graph.py.");
  if (fread(h, 1, 48, f) != 48 || memcmp(h, "OGR1", 4)) die("The route data of this map is damaged.");
  N = le32(h + 4); S = le32(h + 8); P = le32(h + 12); NA = h[16] | h[17] << 8;
  bn = le32(h + 24); bs = le32(h + 28); bp = le32(h + 32);
  if (!N || !S || N > 40000000 || S > 40000000 || NA > 255 || bn > 400000000 || bs > 400000000 || bp > 400000000)
    die("The route data of this map is damaged.");
  { double l0 = (int32_t)le32(h + 20) / 1e7 * 3.14159265358979 / 180; ky = 1.11195; kx = ky * cos(l0); }
  buf = mem(4 * NA + bn + bs);
  if (fread(buf, 1, 4 * NA + bn + bs, f) != 4 * NA + bn + bs) die("The route data of this map is damaged.");
  for (i = 0; i < NA; i++) { acls[i] = buf[4 * i]; afl[i] = buf[4 * i + 1]; afac[i] = buf[4 * i + 2] | buf[4 * i + 3] << 8; if (!afac[i]) afac[i] = 100; }
  lat = mem(4 * N); lon = mem(4 * N);
  rp = buf + 4 * NA; rend = rp + bn;
  { int32_t la = 0, lo = 0; for (i = 0; i < N; i++) { la += rz(); lo += rz(); lat[i] = la; lon[i] = lo; } }
  sa = mem(4 * S); sb = mem(4 * S); slen = mem(4 * S); sat = mem(S);
  rp = buf + 4 * NA + bn; rend = rp + bs;
  { uint32_t a = 0; for (i = 0; i < S; i++) {
      a += rv(); sa[i] = a; sb[i] = a + rv(); slen[i] = rv();
      if (rp >= rend) die("The route data of this map is damaged.");
      sat[i] = *rp++;
      if (sa[i] >= N || sb[i] >= N || sat[i] >= NA) die("The route data of this map is damaged.");
    } }
  free(buf);
  shp = mem(bp); shpEnd = shp + bp;
  if (fread(shp, 1, bp, f) != bp) die("The route data of this map is damaged.");
  fclose(f);
  first = mem(4 * (N + 1)); adj = mem(8 * (size_t)S);
  memset(first, 0, 4 * (N + 1));
  for (i = 0; i < S; i++) { first[sa[i] + 1]++; first[sb[i] + 1]++; }
  for (i = 0; i < N; i++) first[i + 1] += first[i];
  { uint32_t *fill = mem(4 * N); memcpy(fill, first, 4 * N);
    for (i = 0; i < S; i++) { adj[fill[sa[i]]++] = i << 1; adj[fill[sb[i]]++] = i << 1 | 1; }
    free(fill); }
}

// ------------------------------------------------------------------ shapes: read in segment order, one pass
typedef struct { double x, y; } Pt;   // decimetres: x east, y north (lon * kx, lat * ky)
static Pt *pl; static uint32_t npl, cpl;
static void plAdd(double x, double y) {
  if (npl == cpl) { cpl = cpl ? 2 * cpl : 256; pl = realloc(pl, cpl * sizeof(Pt)); if (!pl) die("Not enough memory for the route."); }
  pl[npl].x = x; pl[npl].y = y; npl++;
}
static Pt poly[4096]; static uint32_t npoly;   // one segment's points, a to b
// the segment k's points into poly; rp at its shape; leaves rp after it
static void readPoly(uint32_t k) {
  uint32_t n = rv(), i; int32_t la = lat[sa[k]], lo = lon[sa[k]];
  npoly = 0;
  poly[npoly].x = lo * kx; poly[npoly].y = la * ky; npoly++;
  for (i = 0; i < n; i++) {
    la += rz(); lo += rz();
    if (npoly < 4095) { poly[npoly].x = lo * kx; poly[npoly].y = la * ky; npoly++; }
  }
  poly[npoly].x = lon[sb[k]] * kx; poly[npoly].y = lat[sb[k]] * ky; npoly++;
}
static void skipPoly(void) { uint32_t n = rv(), i; for (i = 0; i < 2 * n; i++) { while (rp < rend && (*rp & 0x80)) rp++; rp++; } if (rp > rend) die("The route data of this map is damaged."); }
static double polyLen(void) { double L = 0; uint32_t i; for (i = 1; i < npoly; i++) L += hypot(poly[i].x - poly[i - 1].x, poly[i].y - poly[i - 1].y); return L; }

typedef struct { uint32_t k; double d, along, geo; Pt at; } Snap;   // segment, distance, dm from a along it, its length
static void snapTry(Snap *s, Pt q, uint32_t k) {
  uint32_t i; double along = 0;
  for (i = 1; i < npoly; i++) {
    Pt a = poly[i - 1], b = poly[i];
    double dx = b.x - a.x, dy = b.y - a.y, L2 = dx * dx + dy * dy, t = 0, d, sl = sqrt(L2);
    if (L2 > 0) { t = ((q.x - a.x) * dx + (q.y - a.y) * dy) / L2; if (t < 0) t = 0; if (t > 1) t = 1; }
    d = hypot(a.x + t * dx - q.x, a.y + t * dy - q.y);
    if (d < s->d) { s->d = d; s->k = k; s->along = along + t * sl; s->at.x = a.x + t * dx; s->at.y = a.y + t * dy; }
    along += sl;
  }
}
static void snap(Pt q1, Pt q2, Snap *s1, Snap *s2) {
  uint32_t k;
  s1->d = s2->d = 1e18; s1->k = s2->k = INF;
  rp = shp; rend = shpEnd;
  for (k = 0; k < S; k++) {
    double La = slen[k] * 1.05 + 20;   // the shape lies within its length of a
    double da1 = hypot(lon[sa[k]] * kx - q1.x, lat[sa[k]] * ky - q1.y), da2 = hypot(lon[sa[k]] * kx - q2.x, lat[sa[k]] * ky - q2.y);
    if (da1 - La > s1->d && da2 - La > s2->d) { skipPoly(); continue; }
    readPoly(k);
    { double before1 = s1->d, before2 = s2->d;
      snapTry(s1, q1, k); snapTry(s2, q2, k);
      if (s1->d < before1 || s1->k == k) s1->geo = polyLen();
      if (s2->d < before2 || s2->k == k) s2->geo = polyLen(); }
  }
}
// the points of segment k from dm f0 to f1 along it (f1 < f0: backwards), without the first
static void emitPart(double f0, double f1) {
  uint32_t i;
  double *cum = malloc(npoly * sizeof(double));
  if (!cum) die("Not enough memory for the route.");
  cum[0] = 0;
  for (i = 1; i < npoly; i++) cum[i] = cum[i - 1] + hypot(poly[i].x - poly[i - 1].x, poly[i].y - poly[i - 1].y);
  #define AT(f, out) do { uint32_t j = 1; while (j < npoly - 1 && cum[j] < (f)) j++; \
      double sl = cum[j] - cum[j - 1], t = sl > 0 ? ((f) - cum[j - 1]) / sl : 0; if (t < 0) t = 0; if (t > 1) t = 1; \
      (out).x = poly[j - 1].x + t * (poly[j].x - poly[j - 1].x); (out).y = poly[j - 1].y + t * (poly[j].y - poly[j - 1].y); } while (0)
  if (f1 >= f0) { for (i = 0; i < npoly; i++) if (cum[i] > f0 && cum[i] < f1) plAdd(poly[i].x, poly[i].y); }
  else { for (i = npoly; i-- > 0; ) if (cum[i] < f0 && cum[i] > f1) plAdd(poly[i].x, poly[i].y); }
  { Pt e; AT(f1, e); plAdd(e.x, e.y); }
  free(cum);
}

// ------------------------------------------------------------------ A*
typedef struct { uint32_t key, g, n; } HE;
static HE *heap; static uint32_t nh, ch;
static void push(uint32_t key, uint32_t g, uint32_t n) {
  uint32_t i;
  if (nh == ch) { ch = ch ? 2 * ch : 4096; heap = realloc(heap, ch * sizeof(HE)); if (!heap) die("Not enough memory for the route."); }
  i = nh++;
  while (i && heap[(i - 1) / 2].key > key) { heap[i] = heap[(i - 1) / 2]; i = (i - 1) / 2; }
  heap[i].key = key; heap[i].g = g; heap[i].n = n;
}
static HE pop(void) {
  HE top = heap[0], last = heap[--nh];
  uint32_t i = 0;
  for (;;) {
    uint32_t c = 2 * i + 1;
    if (c >= nh) break;
    if (c + 1 < nh && heap[c + 1].key < heap[c].key) c++;
    if (heap[c].key >= last.key) break;
    heap[i] = heap[c]; i = c;
  }
  if (nh) heap[i] = last;
  return top;
}
static uint32_t cost(uint32_t k, double dm) { double c = dm * afac[sat[k]] / 100.0; return c < 0 ? 0 : (uint32_t)(c + 0.5); }

int main(int argc, char **argv) {
  int segs = 0, ai = 1;
  Snap s1, s2;
  Pt q1, q2;
  uint32_t *dist, *par, best = INF, bestEnd = INF, endVia = 0, i, minf = 1000, kt, ks;
  double f1, f2, h0;
  Pt tgt;
  if (argc > 1 && !strcmp(argv[1], "-s")) { segs = 1; ai = 2; }
  if (argc - ai != 5) { fprintf(stderr, "usage: route [-s] GRAPH LAT1 LON1 LAT2 LON2\n"); return 2; }
  {
    double a = atof(argv[ai + 1]), b = atof(argv[ai + 2]), c = atof(argv[ai + 3]), d = atof(argv[ai + 4]);
    if (!(a >= -90 && a <= 90 && c >= -90 && c <= 90 && b >= -180 && b <= 180 && d >= -180 && d <= 180)) die("The points are not on the earth.");
    load(argv[ai]);
    q1.x = b * 1e6 * kx; q1.y = a * 1e6 * ky; q2.x = d * 1e6 * kx; q2.y = c * 1e6 * ky;
  }
  snap(q1, q2, &s1, &s2);
  if (s1.k == INF || s1.d > FAR_M * 10.0) die("The start is more than 5 km from any way on this map.");
  if (s2.k == INF || s2.d > FAR_M * 10.0) die("The destination is more than 5 km from any way on this map.");
  ks = s1.k; kt = s2.k;
  // positions along in the segment's own length (the file's), which the costs use
  f1 = s1.geo > 0 ? s1.along / s1.geo * slen[ks] : 0; f2 = s2.geo > 0 ? s2.along / s2.geo * slen[kt] : 0;
  for (i = 0; i < NA; i++) if (afac[i] < minf) minf = afac[i];
  h0 = minf / 100.0 * 0.98;
  tgt = s2.at;
  dist = mem(4 * (size_t)N); par = mem(4 * (size_t)N);
  memset(dist, 0xFF, 4 * (size_t)N);
  #define H(n) ((uint32_t)(hypot(lon[n] * kx - tgt.x, lat[n] * ky - tgt.y) * h0))
  if (ks == kt) {   // both on one segment: straight along it, if that way is allowed
    uint8_t fl = afl[sat[ks]];
    if (f2 >= f1 && (fl & 1)) { best = cost(ks, f2 - f1); bestEnd = SRC_AB; }
    if (f2 <= f1 && (fl & 2)) { best = cost(ks, f1 - f2); bestEnd = SRC_BA; }
  }
  { uint8_t fl = afl[sat[ks]];
    if (fl & 1) { uint32_t n = sb[ks], g = cost(ks, slen[ks] - f1); if (g < dist[n]) { dist[n] = g; par[n] = SRC_AB; push(g + H(n), g, n); } }
    if (fl & 2) { uint32_t n = sa[ks], g = cost(ks, f1); if (g < dist[n]) { dist[n] = g; par[n] = SRC_BA; push(g + H(n), g, n); } } }
  { uint32_t visited = 0;
    while (nh) {
      HE e = pop();
      uint32_t u = e.n, j;
      if (e.key >= best) break;
      if (e.g != dist[u]) continue;
      visited++;
      { uint8_t fl = afl[sat[kt]];   // the destination's segment: on from its a (a to b) or its b (b to a)
        if (u == sa[kt] && (fl & 1) && dist[u] + cost(kt, f2) < best) { best = dist[u] + cost(kt, f2); bestEnd = u; endVia = 0; }
        if (u == sb[kt] && (fl & 2) && dist[u] + cost(kt, slen[kt] - f2) < best) { best = dist[u] + cost(kt, slen[kt] - f2); bestEnd = u; endVia = 1; } }
      for (j = first[u]; j < first[u + 1]; j++) {
        uint32_t k = adj[j] >> 1, end = adj[j] & 1, v, nd;
        uint8_t fl = afl[sat[k]];
        if (end == 0) { if (!(fl & 1)) continue; v = sb[k]; }
        else { if (!(fl & 2)) continue; v = sa[k]; }
        nd = e.g + cost(k, slen[k]);
        if (nd < dist[v]) { dist[v] = nd; par[v] = adj[j]; push(nd + H(v), nd, v); }
      }
    }
    if (getenv("ROUTE_DEBUG")) fprintf(stderr, "nodes %u segs %u visited %u heap %u\n", N, S, visited, ch);
  }
  if (best == INF) die("There is no way by bike between these two points on this map.");
  {   // the segments, start to end
    uint32_t np = 0, cap = 256, *path = mem(cap * 4), *dir = mem(cap * 4), k, n, fwd0 = 0;
    int direct = bestEnd == SRC_AB || bestEnd == SRC_BA;
    double total = 0;
    if (!direct) {
      for (n = bestEnd; par[n] != SRC_AB && par[n] != SRC_BA; ) {
        k = par[n] >> 1;
        if (np == cap) { cap *= 2; path = realloc(path, cap * 4); dir = realloc(dir, cap * 4); if (!path || !dir) die("Not enough memory for the route."); }
        path[np] = k; dir[np] = par[n] & 1; np++;
        n = (par[n] & 1) ? sb[k] : sa[k];
      }
      fwd0 = par[n] == SRC_AB;   // n: the first node, reached along the start's segment
      for (i = 0; i < np / 2; i++) { uint32_t t = path[i]; path[i] = path[np - 1 - i]; path[np - 1 - i] = t; t = dir[i]; dir[i] = dir[np - 1 - i]; dir[np - 1 - i] = t; }
    }
    // the shapes needed, in one pass: start segment, path, end segment
    {
      uint32_t need = np + 2, *ord = mem(need * 4), *ofs = mem(need * 4), *want = mem(need * 4), m;
      for (i = 0; i < np; i++) want[i] = path[i];
      want[np] = ks; want[np + 1] = kt;
      for (i = 0; i < need; i++) ord[i] = i;
      // sort ord by want (insertion sort over a short list is too slow for long routes: a simple shell sort)
      for (m = need / 2; m > 0; m /= 2) for (i = m; i < need; i++) { uint32_t t = ord[i], j = i; while (j >= m && want[ord[j - m]] > want[t]) { ord[j] = ord[j - m]; j -= m; } ord[j] = t; }
      rp = shp; rend = shpEnd;
      { uint32_t q = 0; for (k = 0; k < S && q < need; k++) { const uint8_t *at = rp; while (q < need && want[ord[q]] == k) { ofs[ord[q]] = (uint32_t)(at - shp); q++; } skipPoly(); } }
      #define POLY(idx) do { rp = shp + ofs[idx]; rend = shpEnd; readPoly(want[idx]); } while (0)
      plAdd(s1.at.x, s1.at.y);
      if (direct) { POLY(np); emitPart(s1.along, s2.along); }
      else {
        POLY(np); emitPart(s1.along, fwd0 ? polyLen() : 0);
        for (i = 0; i < np; i++) {
          POLY(i);
          if (dir[i] == 0) emitPart(0, polyLen()); else emitPart(polyLen(), 0);
        }
        POLY(np + 1);
        if (endVia == 0) emitPart(0, s2.along); else emitPart(polyLen(), s2.along);
      }
      plAdd(s2.at.x, s2.at.y);
      free(ord); free(ofs); free(want);
    }
    for (i = 1; i < npl; i++) total += hypot(pl[i].x - pl[i - 1].x, pl[i].y - pl[i - 1].y);
    total /= 10;   // metres
    // thin: Douglas-Peucker, 3 m, more until it fits
    {
      uint8_t *keep = mem(npl);
      uint32_t *st = mem(2 * 4 * (npl + 1)), kept;
      double tol = 30;
      for (;;) {
        uint32_t sp = 0;
        memset(keep, 0, npl); keep[0] = keep[npl - 1] = 1;
        st[sp++] = 0; st[sp++] = npl - 1;
        while (sp) {
          uint32_t b = st[--sp], a = st[--sp], bi = 0, j;
          double dx = pl[b].x - pl[a].x, dy = pl[b].y - pl[a].y, L2 = dx * dx + dy * dy, bd = -1;
          for (j = a + 1; j < b; j++) {
            double t = L2 > 0 ? ((pl[j].x - pl[a].x) * dx + (pl[j].y - pl[a].y) * dy) / L2 : 0, d;
            if (t < 0) t = 0;
            if (t > 1) t = 1;
            d = hypot(pl[a].x + t * dx - pl[j].x, pl[a].y + t * dy - pl[j].y);
            if (d > bd) { bd = d; bi = j; }
          }
          if (bd > tol) { keep[bi] = 1; st[sp++] = a; st[sp++] = bi; st[sp++] = bi; st[sp++] = b; }
        }
        kept = 0; for (i = 0; i < npl; i++) kept += keep[i];
        if (kept <= MAXOUT) break;
        tol *= 2;
      }
      printf("ok %u %u %u %u %u\n", (uint32_t)(total + 0.5), (uint32_t)((total + 299) / 300), (uint32_t)(s1.d / 10 + 0.5), (uint32_t)(s2.d / 10 + 0.5), kept);
      if (s1.d > NOTE_M * 10.0) printf("note The start is %u m from the nearest way.\n", (uint32_t)(s1.d / 10 + 0.5));
      if (s2.d > NOTE_M * 10.0) printf("note The destination is %u m from the nearest way.\n", (uint32_t)(s2.d / 10 + 0.5));
      for (i = 0; i < npl; i++) if (keep[i]) printf("%.5f %.5f\n", pl[i].y / ky / 1e6, pl[i].x / kx / 1e6);
    }
    if (segs) {
      if (direct) printf("s %u %u\n", ks, bestEnd == SRC_AB ? 0 : 1);
      else {
        printf("s %u %u\n", ks, fwd0 ? 0 : 1);
        for (i = 0; i < np; i++) printf("s %u %u\n", path[i], dir[i]);
        printf("s %u %u\n", kt, endVia);
      }
    }
  }
  return 0;
}
