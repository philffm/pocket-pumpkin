// net.h: the line network around a place, drawn from the stations and stretches that departures.sh puts into
// PALM/Departures/net_<place> (see departures.lua, mode "net"). Positions come spread already; here they are only scaled.
#define NETST 500
#define NETE 800
#define NETFILE 32768
typedef struct { Int16 x, y; UInt8 both; char name[28], ends[28]; } NetStop;
typedef struct { UInt16 a, b; char k; } NetEdge;
static NetStop netSt[NETST];
static NetEdge netE[NETE];
static UInt16 netN, netNE;
static UInt32 netSum;
static Int16 netHx, netHy, netSel = -1;
static Int32 netCx, netCy;       // the middle of what is shown
static UInt8 netLvl;             // 0 all of it, then twice and four times as large
static Coord netSx[NETST], netSy[NETST];
static RectangleType netBox[80];
static UInt16 netNBox;
static UInt8 netNamed[NETST];   // a station is named once
static Int32 netNum, netFit, netMx, netMy;   // the scale netNum / netFit, and the screen's middle
#define NETV 250
typedef struct { Int16 x, y, rx, ry; char line[8]; char k; Int16 ux, uy; } NetCar;   // rx, ry: as told, x, y: on the drawn line; ux, uy: the way it goes, 256 long
static NetCar netCar[NETV];
static UInt16 netNV;
static Boolean netLive;          // the trains and trams are asked for and shown
static UInt32 netCarSum;
// the vehicle that was tapped: kept by its line and place, followed from one answer to the next
static Boolean netPick;
static Int16 netPx, netPy, netAx, netAy;   // where it is now, and where it was when its destination was asked
static char netPline[8], netDestName[44];

// A vehicle as a train carriage lying along its line, the number on it turned the same way. ux, uy: the way it goes,
// 256 long (both 0: not known); the nose is rounded and points there, the other end is square with its corners off.
// black: filled with white writing, else white with a black skin. PalmOS turns no text, so it is written off screen and
// every pixel of the carriage looks up where it falls on it.
#define TAGW 64
#define TAGH 32
static Boolean carIn(Int32 u, Int32 v, Int32 nose, Int32 l, Int32 t) {
  Int32 au = u < 0 ? -u : u, av = v < 0 ? -v : v, n = t + 1;
  if (av > t) return false;
  if (au <= l) return au < l || av < t;
  return u * nose > 0 && au <= l + n - n * av * av / ((t + 1) * (t + 1));
}
static void carriage(Coord cx, Coord cy, Coord len, Coord thick, Int16 ux, Int16 uy, Boolean black, const char *text, FontID font) {
  static UInt8 ink[TAGH][TAGW];
  Int32 tx = ux, ty = uy, nose = 1, l = len / 2, t = thick / 2, reach = l + t + 3;
  Coord tw = kTextW(text, font), th, x, y, ex, ey;
  WinHandle screen = WinGetDrawWindow(), off;
  Err err;
  if (!ux && !uy) { tx = 256; nose = 0; }
  else if (ux < 0 || (!ux && uy > 0)) { tx = -ux; ty = -uy; nose = -1; }   // never upside down
  { FontID old = FntSetFont(font); th = FntCharHeight(); FntSetFont(old); }
  if (tw > TAGW) tw = TAGW;
  if (th > TAGH) th = TAGH;
  MemSet(ink, sizeof ink, 0);
  off = WinCreateOffscreenWindow(TAGW, TAGH, nativeFormat, &err);
  if (off) {
    RectangleType r;
    IndexedColorType paper;
    WinSetDrawWindow(off);
    RctSetRectangle(&r, 0, 0, TAGW, TAGH);
    WinEraseRectangle(&r, 0);
    paper = WinGetPixel(0, 0);
    kText(text, 0, 0, font, false);
    for (y = 0; y < th; y++) for (x = 0; x < tw; x++) ink[y][x] = WinGetPixel(x, y) != paper;
    WinSetDrawWindow(screen);
    WinDeleteWindow(off, false);
  }
  ex = (Coord)(((tx < 0 ? -tx : tx) * reach + (ty < 0 ? -ty : ty) * (t + 4)) >> 8) + 1;
  ey = (Coord)(((ty < 0 ? -ty : ty) * reach + (tx < 0 ? -tx : tx) * (t + 4)) >> 8) + 1;
  for (y = -ey; y <= ey; y++) {
    Int16 run = -1; Coord from = 0;   // -1 nothing, 0 white, 1 black
    for (x = -ex; x <= ex + 1; x++) {
      Int16 c = -1;
      if (x <= ex) {
        Int32 u = (x * tx + y * ty + 128) >> 8, v = (y * tx - x * ty + 128) >> 8, au = u < 0 ? -u : u;
        if (carIn(u, v, nose, l, t)) {
          Int32 px = u + tw / 2, py = v + th / 2;
          Boolean on = px >= 0 && px < tw && py >= 0 && py < th && ink[py][px];
          c = black ? !on : carIn(u, v, nose, l - 2, t - 2) ? on : 1;
        } else if (v > t && v <= t + 3 && au <= l - 2 && au >= l - 7) c = 1;   // wheels
        else if (carIn(u, v, nose, l + 1, t + 1)) c = 0;   // a white rim, so it stands off the lines
      }
      if (c == run) continue;
      if (run >= 0) kFill(cx + from, cy + y, x - from, 1, run == 1);
      run = c; from = x;
    }
  }
}
static void netPath(char *path) { StrPrintF(path, BASE "/net_%s", fav[sel].key); }
static Int32 netInt(char **p) {
  Int32 v = StrAToI(*p);
  while (**p && **p != '\t') (*p)++;
  if (**p) (*p)++;
  return v;
}
static void netField(char **p, char *out, UInt16 max) {
  UInt16 n = 0;
  for (; **p && **p != '\t'; (*p)++) if (n < max - 1) out[n++] = **p;
  out[n] = 0;
  if (**p) (*p)++;
}
// the U-Bahn and tram stations set the frame (suburban trains run far out); false when nothing is there
static Boolean netFrame(Int16 *x0, Int16 *y0, Int16 *x1, Int16 *y1) {
  UInt16 i, pass;
  Boolean any = false;
  for (pass = 0; pass < 2 && !any; pass++)
    for (i = 0; i < netNE; i++) {
      UInt16 e[2] = { netE[i].a, netE[i].b }, j;
      if (!pass && netE[i].k == 'S') continue;
      for (j = 0; j < 2; j++) {
        const NetStop *s = &netSt[e[j]];
        if (!any) { *x0 = *x1 = s->x; *y0 = *y1 = s->y; any = true; }
        if (s->x < *x0) *x0 = s->x;
        if (s->x > *x1) *x1 = s->x;
        if (s->y < *y0) *y0 = s->y;
        if (s->y > *y1) *y1 = s->y;
      }
    }
  return any;
}
static void netMiddle(void) {   // all of it in the middle
  Int16 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  netFrame(&x0, &y0, &x1, &y1);
  netCx = ((Int32)x0 + x1) / 2; netCy = ((Int32)y0 + y1) / 2;
}
static void netHome(void) {   // as it opens: twice as large, around the place
  Int16 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  netLvl = 1; netSel = -1;
  netMiddle();
  if (netFrame(&x0, &y0, &x1, &y1) && netHx >= x0 && netHx <= x1 && netHy >= y0 && netHy <= y1) { netCx = netHx; netCy = netHy; }
}
static void netLoad(void) {
  char path[48], *buf, *p, *l, *next;
  UInt32 got, sum = 2166136261UL, i;
  if (sel >= nfav) return;
  netPath(path);
  buf = MemPtrNew(NETFILE);
  if (!buf) return;
  got = readFile(path, buf, NETFILE);
  for (i = 0; i < got; i++) sum = (sum ^ (UInt8)buf[i]) * 16777619UL;
  if (!got) sum = 0;
  if (sum != netSum) {
    netSum = sum; netN = netNE = 0; netHx = netHy = 0;
    for (p = buf; got && *p; p = next) {
      for (next = p; *next && *next != '\n'; next++) ;
      if (*next) *next++ = 0;
      if (p[0] == '#' || !p[0] || p[1] != '\t') continue;
      l = p + 2;
      if (p[0] == 'H') { netHx = netInt(&l); netHy = netInt(&l); }
      else if (p[0] == 'S' && netN < NETST) {
        NetStop *s = &netSt[netN++];
        s->x = netInt(&l); s->y = netInt(&l); s->both = netInt(&l);
        netField(&l, s->name, sizeof s->name); netField(&l, s->ends, sizeof s->ends);
      } else if (p[0] == 'E' && netNE < NETE) {
        NetEdge *e = &netE[netNE];
        e->a = netInt(&l); e->b = netInt(&l); e->k = *l;
        if (e->a < netN && e->b < netN) netNE++;
      }
    }
    netHome();
  }
  MemPtrFree(buf);
}

// a position between two stops lies beside the straight stretch drawn for it: put it on the nearest one of its kind
static void netSnap(NetCar *c) {
  Int32 best = 45L * 45L, bx = c->x, by = c->y;
  UInt16 i;
  for (i = 0; i < netNE; i++) {
    const NetStop *a = &netSt[netE[i].a], *b = &netSt[netE[i].b];
    Int32 dx = b->x - a->x, dy = b->y - a->y, len = dx * dx + dy * dy, t, x, y, d;
    if (netE[i].k != c->k || !len) continue;
    t = ((c->x - a->x) * dx + (c->y - a->y) * dy);
    t = t < 0 ? 0 : t > len ? len : t;
    x = a->x + dx * (t / 16) / (len / 16 ? len / 16 : 1); y = a->y + dy * (t / 16) / (len / 16 ? len / 16 : 1);
    d = (c->x - x) * (c->x - x) + (c->y - y) * (c->y - y);
    if (d < best) { best = d; bx = x; by = y; }
  }
  c->x = bx; c->y = by;
}
// the nose: the way the drawn stretch runs that agrees with the compass step the vehicle is heading
static void netNose(NetCar *c, char step) {
  Int32 dx, dy, bestD = 0x7fffffff;
  Int16 sx, sy;
  UInt16 i;
  c->ux = c->uy = 0;
  if (!stepWay(step, &sx, &sy)) return;
  dx = sx; dy = sy;
  for (i = 0; i < netNE; i++) {
    const NetStop *a = &netSt[netE[i].a], *b = &netSt[netE[i].b];
    Int32 ex = b->x - a->x, ey = b->y - a->y, len = ex * ex + ey * ey, t, px, py, d;
    if (netE[i].k != c->k || !len) continue;
    t = (c->x - a->x) * ex + (c->y - a->y) * ey;
    t = t < 0 ? 0 : t > len ? len : t;
    px = a->x + ex * (t / 16) / (len / 16 ? len / 16 : 1); py = a->y + ey * (t / 16) / (len / 16 ? len / 16 : 1);
    d = (c->x - px) * (c->x - px) + (c->y - py) * (c->y - py);
    if (d < bestD && d <= 16) {
      Int32 sign = ex * sx + ey * sy < 0 ? -1 : 1;
      bestD = d; dx = ex * sign; dy = ey * sign;
    }
  }
  unit(dx, dy, &c->ux, &c->uy);
}
// "net_live": "#time<TAB>key", then "x<TAB>y<TAB>line<TAB>kind"; positions older than a minute and a half are not shown
static void netLoadLive(void) {
  char *buf, *p, *l, *next, key[20], kind[4];
  UInt32 got, sum = 2166136261UL, i, at = 0;
  if (!netLive || sel >= nfav) { netNV = 0; netCarSum = 0; return; }
  buf = MemPtrNew(32000);
  if (!buf) return;
  got = readFile(BASE "/net_live", buf, 32000);
  for (i = 0; i < got; i++) sum = (sum ^ (UInt8)buf[i]) * 16777619UL;
  netNV = 0;
  key[0] = 0;
  for (p = buf; got && *p; p = next) {
    for (next = p; *next && *next != '\n'; next++) ;
    if (*next) *next++ = 0;
    l = p;
    if (*p == '#') { l++; at = (UInt32)netInt(&l); netField(&l, key, sizeof key); continue; }
    if (netNV < NETV) {
      NetCar *c = &netCar[netNV];
      c->x = netInt(&l); c->y = netInt(&l); c->rx = c->x; c->ry = c->y;   // rx, ry: as answered, to ask where it ends
      netField(&l, c->line, sizeof c->line); netField(&l, kind, sizeof kind);
      c->k = kind[0];
      { Int32 dx, dy; ahead(l, ageNow(at), &dx, &dy, NULL); c->x += dx; c->y += dy; }
      netSnap(c);
      netNose(c, kind[1]);
      netNV++;
    }
  }
  if (StrCompare(key, fav[sel].key) || now() > at + 90) netNV = 0;
  netCarSum = netNV ? sum + ageNow(at) : 0;
  MemPtrFree(buf);
  if (netPick) {   // the tapped one, where it is now: the nearest of its line
    Int32 best = 80L * 80L; Int16 found = -1;
    for (i = 0; i < netNV; i++) {
      Int32 dx = netCar[i].rx - netPx, dy = netCar[i].ry - netPy, d = dx * dx + dy * dy;
      if (d < best && !StrCompare(netCar[i].line, netPline)) { best = d; found = i; }
    }
    // not there: it waits at a stop (only what moves is told), so the banner stays
    if (found >= 0) { netPx = netCar[found].rx; netPy = netCar[found].ry; }
  }
}
static void netLoadDest(void) {   // net_dest: "#time<TAB>x<TAB>y<TAB>line", then the name. The name stays for the picked vehicle
  char buf[96], *p = buf, *nl;
  UInt32 got;
  if (!netPick || netDestName[0]) return;
  got = readFile(BASE "/net_dest", buf, sizeof(buf) - 1);
  buf[got] = 0;
  if (*p != '#' || !(nl = StrChr(p, '\n'))) return;
  *nl++ = 0; p++;
  netInt(&p);
  if (netInt(&p) != netAx || netInt(&p) != netAy || StrCompare(p, netPline)) return;
  StrNCopy(netDestName, nl, sizeof(netDestName) - 1);
  if ((nl = StrChr(netDestName, '\n')) != NULL) *nl = 0;
}

static void netLine(Coord x0, Coord y0, Coord x1, Coord y1, UInt16 w) {
  Boolean flat_ = (x1 > x0 ? x1 - x0 : x0 - x1) > (y1 > y0 ? y1 - y0 : y0 - y1);
  Int16 i;
  for (i = -(Int16)(w / 2); i < (Int16)(w - w / 2); i++) WinPaintLine(x0 + (flat_ ? 0 : i), y0 + (flat_ ? i : 0), x1 + (flat_ ? 0 : i), y1 + (flat_ ? i : 0));
}
// whether a stretch runs through a box: their bounds meet and the box's corners are not all on one side of the line
static Boolean netCrosses(const NetEdge *e, const RectangleType *r) {
  Int32 x0 = netSx[e->a], y0 = netSy[e->a], x1 = netSx[e->b], y1 = netSy[e->b];
  Int32 l = r->topLeft.x, t = r->topLeft.y, rr = l + r->extent.x, b = t + r->extent.y, dx = x1 - x0, dy = y1 - y0, s[4];
  UInt16 i, pos = 0, neg = 0;
  if ((x0 < l && x1 < l) || (x0 > rr && x1 > rr) || (y0 < t && y1 < t) || (y0 > b && y1 > b)) return false;
  s[0] = dx * (t - y0) - dy * (l - x0); s[1] = dx * (t - y0) - dy * (rr - x0);
  s[2] = dx * (b - y0) - dy * (l - x0); s[3] = dx * (b - y0) - dy * (rr - x0);
  for (i = 0; i < 4; i++) { if (s[i] > 0) pos++; else if (s[i] < 0) neg++; }
  return pos < 4 && neg < 4;
}
// a label beside station i where it covers the fewest lines and no other label; left out when there is no room
static void netLabel(UInt16 i, const char *text, FontID f, Boolean inv, Coord top, Coord bottom) {
  Coord x = netSx[i], y = netSy[i], w, h;
  FontID old;
  RectangleType r, best;
  Int32 bestCost = 0x7fffffff;
  UInt16 c, j;
  if (!text[0] || (text == netSt[i].name && netNamed[i]) || netNBox >= 80 || x < 0 || x >= W || y < top || y >= bottom) return;
  old = FntSetFont(f);
  w = FntCharsWidth(text, StrLen(text)) + 4; h = FntCharHeight();
  FntSetFont(old);
  for (c = 0; c < 4; c++) {
    Coord bx = c == 0 ? x + 7 : c == 1 ? x - 7 - w : x - w / 2, by = c < 2 ? y - h / 2 : c == 2 ? y + 7 : y - 7 - h;
    Int32 cost = c;
    if (bx < 0 || bx + w > W || by < top || by + h > bottom) continue;
    RctSetRectangle(&r, bx, by, w, h);
    for (j = 0; j < netNBox; j++)
      if (bx < netBox[j].topLeft.x + netBox[j].extent.x && netBox[j].topLeft.x < bx + w &&
          by < netBox[j].topLeft.y + netBox[j].extent.y && netBox[j].topLeft.y < by + h) break;
    if (j < netNBox) continue;
    for (j = 0; j < netNE; j++) if (netCrosses(&netE[j], &r)) cost += 10;
    if (text == netSt[i].name && !inv && !netLvl && cost >= 60) continue;   // on the whole network a name may hide little
    if (cost < bestCost) { bestCost = cost; best = r; }
  }
  if (bestCost == 0x7fffffff) return;
  netBox[netNBox++] = best;
  if (text == netSt[i].name) netNamed[i] = 1;
  kFill(best.topLeft.x, best.topLeft.y, best.extent.x, best.extent.y, inv);
  kText(text, best.topLeft.x + 2, best.topLeft.y, f, inv);
}
static void netDot(UInt16 i) {
  Coord x = netSx[i], y = netSy[i];
  if (netSt[i].both) { kFill(x - 5, y - 5, 10, 10, false); kFrame(x - 5, y - 5, 10, 10, 2); }
  else { kFill(x - 2, y - 2, 4, 4, true); kFill(x - 1, y - 1, 2, 2, false); }
}

#define NETTOOK 80
static RectangleType took[NETTOOK];   // where the vehicles are on the plan, for drawing and for a tap
static UInt16 tookCar[NETTOOK], netShown;
static void drawNet(void) {
  static UInt16 nt;
  Coord top = KTITLE + 2, bottom = H - 46;
  RectangleType clip;
  Int16 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  UInt16 i, k;
  { Coord tw = tabs(false); if (sel < nfav) trunc(name(&fav[sel]), tw + 8, 9, W - tw - 16, boldFont); }
  if (sel >= nfav) return;
  button(B_BACK, "Back", 8, H - 40, 60, 34);
  { KButton *b = kAdd(B_NLIVE, "Live", 74, H - 40, 66, 34); b->inv = netLive; kDrawButton(b, boldFont); }
  button(B_NET, "Reload", 146, H - 40, 82, 34);
  if (!netN || !netFrame(&x0, &y0, &x1, &y1)) {
    kTextC(busy() ? "Loading the network ..." : !StrNCompare(statusText, "offline", 7) ? "No connection" :
           !StrNCompare(statusText, "error", 5) ? kStatusText(statusText) : "No network yet: tap Reload", W / 2, H / 2 - 10, boldFont);
    return;
  }
  { Int32 bw = x1 > x0 ? x1 - x0 : 1, bh = y1 > y0 ? y1 - y0 : 1, rw = W - 44, rh = bottom - top - 44;
    if (rw * bh < rh * bw) { netNum = rw; netFit = bw; } else { netNum = rh; netFit = bh; }
    netNum <<= netLvl; netMx = W / 2; netMy = (top + bottom) / 2; }
  for (i = 0; i < netN; i++) {
    Int32 x = netMx + ((Int32)netSt[i].x - netCx) * netNum / netFit, y = netMy + ((Int32)netSt[i].y - netCy) * netNum / netFit;
    netSx[i] = x < -4000 ? -4000 : x > 4000 ? 4000 : x;
    netSy[i] = y < -4000 ? -4000 : y > 4000 ? 4000 : y;
  }
  RctSetRectangle(&clip, 0, top, W, bottom - top);
  WinSetClip(&clip);
  { static const char kind[3] = { 'T', 'S', 'U' };
    static const UInt8 shade[3] = { 0x99, 0x00, 0x55 }, width[3] = { 2, 5, 4 };
    for (k = 0; k < 3; k++) {
      RGBColorType c = { 0, shade[k], shade[k], shade[k] }, old;
      WinSetForeColorRGB(&c, &old);
      for (i = 0; i < netNE; i++) if (netE[i].k == kind[k]) netLine(netSx[netE[i].a], netSy[netE[i].a], netSx[netE[i].b], netSy[netE[i].b], width[k]);
      WinSetForeColorRGB(&old, NULL);
    } }
  for (i = 0; i < netN; i++) netDot(i);
  netNBox = 0;
  MemSet(netNamed, sizeof netNamed, 0);
  // the corner of the zoom buttons takes no labels
  RctSetRectangle(&netBox[netNBox++], W - 60, bottom - 96, 60, 96);
  mL = 0; mT = top; mR = W; mB = bottom;   // the arrows step by the size of this, and take no labels either
  mapPadAt(bottom, &netBox[netNBox++]);
  { Coord hx = netMx + ((Int32)netHx - netCx) * netNum / netFit, hy = netMy + ((Int32)netHy - netCy) * netNum / netFit;
    if (netHx > -3000 && netHx < 3000) { ring(hx, hy); RctSetRectangle(&netBox[netNBox++], hx - 8, hy - 8, 16, 16); } }
  nt = 0;
  for (i = 0; netLvl && i < netNV && nt < NETTOOK; i++) {
    Coord x = netMx + ((Int32)netCar[i].x - netCx) * netNum / netFit, y = netMy + ((Int32)netCar[i].y - netCy) * netNum / netFit;
    Int32 ax = netCar[i].ux < 0 ? -netCar[i].ux : netCar[i].ux, ay = netCar[i].uy < 0 ? -netCar[i].uy : netCar[i].uy;
    Coord len = kTextW(netCar[i].line, stdFont) + 8;
    Coord w, h;   // the room it takes, turned
    if (!ax && !ay) ax = 256;
    w = (Coord)((ax * len + ay * 16) >> 8) + 8; h = (Coord)((ay * len + ax * 16) >> 8) + 4;
    UInt16 j;
    if (x <= 0 || x >= W || y <= top || y >= bottom) continue;
    for (j = 0; j < nt; j++)
      if (x - w / 2 <= took[j].topLeft.x + took[j].extent.x && took[j].topLeft.x <= x + w / 2 &&
          y - h / 2 <= took[j].topLeft.y + took[j].extent.y && took[j].topLeft.y <= y + h / 2) break;
    if (j < nt) continue;
    tookCar[nt] = i;
    RctSetRectangle(&took[nt++], x - w / 2, y - h / 2, w, h);
    if (netNBox < 60) netBox[netNBox++] = took[nt - 1];
  }
  if (netSel >= 0 && netSel < (Int16)netN) {
    kFrame(netSx[netSel] - 9, netSy[netSel] - 9, 18, 18, 2);
    netLabel(netSel, netSt[netSel].name, boldFont, true, top, bottom);
  }
  { static UInt8 deg[NETST];   // the big crossings are named first, the one with the most ways before the others
    UInt16 hubs = 0;
    MemSet(deg, netN, 0);
    for (i = 0; i < netNE; i++) { deg[netE[i].a]++; deg[netE[i].b]++; }
    for (k = 12; k >= 5 && (netLvl || hubs < 8); k--)
      for (i = 0; i < netN && (netLvl || hubs < 8); i++)
        if (netSt[i].both && (deg[i] == k || (k == 12 && deg[i] > k))) { netLabel(i, netSt[i].name, stdFont, false, top, bottom); hubs += netNamed[i]; }
  }
  if (!netLive) for (i = 0; i < netN; i++) netLabel(i, netSt[i].ends, boldFont, true, top, bottom);   // the line numbers where lines end
  for (i = 0; i < netN; i++) if (netSt[i].ends[0]) netLabel(i, netSt[i].name, stdFont, false, top, bottom);
  if (netLvl && !netLive) for (i = 0; i < netN; i++) netLabel(i, netSt[i].name, stdFont, false, top, bottom);
  // the trains and trams on top: each with its number where there is room for it, else a dot; on the whole network all dots
  for (i = 0; i < nt; i++) {
    const NetCar *c = &netCar[tookCar[i]];
    carriage(took[i].topLeft.x + took[i].extent.x / 2, took[i].topLeft.y + took[i].extent.y / 2, kTextW(c->line, stdFont) + 8, 16, c->ux, c->uy, true, c->line, stdFont);
  }
  for (i = 0; i < netNV; i++) {
    Coord x = netMx + ((Int32)netCar[i].x - netCx) * netNum / netFit, y = netMy + ((Int32)netCar[i].y - netCy) * netNum / netFit;
    UInt16 j;
    if (x <= 0 || x >= W || y <= top || y >= bottom) continue;
    for (j = 0; j < nt; j++)
      if (x + 5 > took[j].topLeft.x && x - 5 < took[j].topLeft.x + took[j].extent.x && y + 5 > took[j].topLeft.y && y - 5 < took[j].topLeft.y + took[j].extent.y) break;
    if (j < nt) continue;
    kFill(x - 4, y - 4, 9, 9, false);
    kFill(x - 3, y - 3, 7, 7, true);
  }
  netShown = nt;
  WinResetClip();
  if (netPick) {   // under the title: where the tapped one is going
    char t[64];
    StrPrintF(t, netDestName[0] ? "%s to %s" : "%s ...", netPline, netDestName);
    kFill(4, top + 2, W - 8, 26, false); kFrame(4, top + 2, W - 8, 26, 2);
    trunc(t, 10, top + 6, W - 20, boldFont);
  }
  mapPanButtons(B_PAN, bottom, netLvl == 0, true);
  mapZoomButtons(B_ZIN, B_ZOUT, bottom, netLvl >= 2, netLvl == 0);
  kText("S", 240, H - 34, boldFont, false); kFill(252, H - 26, 24, 5, true);
  kText("U", 286, H - 34, boldFont, false);
  { RGBColorType c = { 0, 0x55, 0x55, 0x55 }, t = { 0, 0x99, 0x99, 0x99 }, old;
    WinSetForeColorRGB(&c, &old); netLine(300, H - 23, 324, H - 23, 4);
    kText("Tram", 334, H - 34, boldFont, false);
    WinSetForeColorRGB(&t, NULL); netLine(384, H - 23, 408, H - 23, 2);
    WinSetForeColorRGB(&old, NULL); }
}
static void netOut(void) {
  if (netLvl && !--netLvl) netMiddle();
}
// moves the view by screen pixels (arrows, drag); the whole network stays in the middle
static void netPan(Coord dx, Coord dy) {
  if (!netLvl || !netNum) return;
  netCx += (Int32)dx * netFit / netNum; netCy += (Int32)dy * netFit / netNum;
}
static void netCentre(void) {   // back to the place
  Int16 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  netMiddle();
  if (netLvl && netFrame(&x0, &y0, &x1, &y1) && netHx >= x0 && netHx <= x1 && netHy >= y0 && netHy <= y1) { netCx = netHx; netCy = netHy; }
}
// a tap: the station under it names itself; elsewhere the name goes (a tap never moves the map)
static void netTap(Coord x, Coord y) {
  Int16 i, best = -1; Int32 bd = 16L * 16L;
  if (!netN || !netNum) return;
  for (i = 0; netLive && i < (Int16)netShown; i++)   // a vehicle under the finger comes first
    if (x >= took[i].topLeft.x - 6 && x < took[i].topLeft.x + took[i].extent.x + 6 && y >= took[i].topLeft.y - 8 && y < took[i].topLeft.y + took[i].extent.y + 8) {
      const NetCar *c = &netCar[tookCar[i]];
      char req[48];
      netPick = true; netPx = netAx = c->rx; netPy = netAy = c->ry; netDestName[0] = 0; netSel = -1;
      StrCopy(netPline, c->line);
      StrPrintF(req, "netdest %u %d %d %s", sel + 1, c->rx, c->ry, c->line);
      request(req);
      return;
    }
  netPick = false;
  for (i = 0; i < (Int16)netN; i++) {
    Int32 dx = x - netSx[i], dy = y - netSy[i], d = dx * dx + dy * dy;
    if (d < bd) { bd = d; best = i; }
  }
  netSel = best;
}
