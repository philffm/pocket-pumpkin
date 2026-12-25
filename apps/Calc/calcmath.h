// calcmath.h: the arithmetic of Calc, in plain C without libm or libc (Palm OS apps have neither): number text, an expression
// evaluator with the scientific functions, unit tables, dates and the programmer's bases. Tested on the Mac: tools/calc_test.sh.
#ifndef CALCMATH_H
#define CALCMATH_H

#define CM_PI 3.14159265358979323846
#define CM_LN2 0.69314718055994531

static double cmAbs(double x) { return x < 0 ? -x : x; }
static double cmFloor(double x) {
  if (x > -2e9 && x < 2e9) { long i = (long)x; double d = (double)i; return d > x ? d - 1 : d; }
  return x;
}
static double cmSqrt(double x) { double r; int i; if (x <= 0) return 0; r = x > 1 ? x : 1; for (i = 0; i < 80; i++) r = (r + x / r) / 2; return r; }
static double cmExp(double x) {
  int k = 0, i; double t = 1, s = 1;
  if (x > 700) return 1e300;
  if (x < -700) return 0;
  while (cmAbs(x) > 0.5) { x /= 2; k++; }
  for (i = 1; i < 26; i++) { t *= x / i; s += t; }
  while (k-- > 0) s *= s;
  return s;
}
static double cmLn(double x) {   // x > 0
  int k = 0, i; double y, y2, s = 0, t;
  while (x > 1.5) { x /= 2; k++; }
  while (x < 0.75) { x *= 2; k--; }
  y = (x - 1) / (x + 1); y2 = y * y; t = y;
  for (i = 1; i < 70; i += 2) { s += t / i; t *= y2; }
  return 2 * s + k * CM_LN2;
}
static double cmSin(double x) {   // radians
  double r, r2, t, s; int i;
  r = x - 2 * CM_PI * cmFloor(x / (2 * CM_PI) + 0.5);
  if (r > CM_PI / 2) r = CM_PI - r; else if (r < -CM_PI / 2) r = -CM_PI - r;
  r2 = r * r; t = r; s = r;
  for (i = 1; i < 12; i++) { t *= -r2 / ((2 * i) * (2 * i + 1)); s += t; }
  return s;
}
static double cmCos(double x) { return cmSin(x + CM_PI / 2); }
static double cmAtan(double x) {
  double a = cmAbs(x), r2, t, s; int i;
  { int inv = 0, neg = x < 0; double out;
    if (a > 1) { a = 1 / a; inv = 1; }
    for (i = 0; i < 3; i++) a = a / (1 + cmSqrt(1 + a * a));
    r2 = a * a; t = a; s = a;
    for (i = 1; i < 14; i++) { t *= -r2; s += t / (2 * i + 1); }
    out = s * 8;
    if (inv) out = CM_PI / 2 - out;
    return neg ? -out : out; }
}
static double cmAsin(double x) { if (x >= 1) return CM_PI / 2; if (x <= -1) return -CM_PI / 2; return cmAtan(x / cmSqrt(1 - x * x)); }

// ---------------------------------------------------------------- number text
// v with dec decimals, trailing zeros cut. v >= 0.
static void cmFixed(double v, int dec, char *out) {
  unsigned long long ip, f, m = 1; int i, n = 0; char tmp[24], fr[16];
  for (i = 0; i < dec; i++) m *= 10;
  ip = (unsigned long long)v;
  f = (unsigned long long)((v - (double)ip) * (double)m + 0.5);
  if (f >= m) { ip++; f -= m; }
  if (ip == 0) tmp[n++] = '0';
  while (ip) { tmp[n++] = (char)('0' + ip % 10); ip /= 10; }
  for (i = 0; i < n; i++) out[i] = tmp[n - 1 - i];
  out[n] = 0;
  if (dec > 0 && f) {
    for (i = dec - 1; i >= 0; i--) { fr[i] = (char)('0' + f % 10); f /= 10; }
    fr[dec] = 0;
    for (i = dec - 1; i >= 0 && fr[i] == '0'; i--) fr[i] = 0;
    out[n++] = '.';
    for (i = 0; fr[i]; i++) out[n++] = fr[i];
    out[n] = 0;
  }
}
// ten significant digits; very big and very small numbers as 1.5E12
static void cmFmt(double v, char *out) {
  double a = v < 0 ? -v : v; int e = 0, intd = 1, dec, k = 0; double t;
  if (v != v) { out[0] = 'E'; out[1] = 'r'; out[2] = 'r'; out[3] = 0; return; }
  if (a == 0) { out[0] = '0'; out[1] = 0; return; }
  if (v < 0) out[k++] = '-';
  if (a >= 1e10 || a < 1e-6) {
    while (a >= 10) { a /= 10; e++; }
    while (a < 1) { a *= 10; e--; }
    cmFixed(a, 6, out + k);
    while (out[k]) k++;
    out[k++] = 'E';
    if (e < 0) { out[k++] = '-'; e = -e; }
    { char d[8]; int n = 0, i; if (e == 0) d[n++] = '0'; while (e) { d[n++] = (char)('0' + e % 10); e /= 10; } for (i = n - 1; i >= 0; i--) out[k++] = d[i]; }
    out[k] = 0;
    return;
  }
  for (t = a; t >= 10; t /= 10) intd++;
  dec = 10 - intd; if (dec > 9) dec = 9; if (dec < 0) dec = 0;
  cmFixed(a, dec, out + k);
}
static double cmParse(const char *p) {
  double v = 0, scale = 0; int neg = 0;
  if (*p == '-') { neg = 1; p++; }
  for (; *p; p++) {
    if (*p == '.') { scale = 1; continue; }
    if (*p < '0' || *p > '9') break;
    if (scale) { scale *= 10; v += (*p - '0') / scale; } else v = v * 10 + (*p - '0');
  }
  return neg ? -v : v;
}

// ---------------------------------------------------------------- the expression evaluator
typedef struct { const char *p; int err; int rad; } CmEv;
static double cmSum(CmEv *e);
static int cmIsAlpha(char c) { return (c >= 'a' && c <= 'z'); }
static int cmIsDig(char c) { return c >= '0' && c <= '9'; }
static double cmPow(double x, double y, CmEv *e) {
  if (y == cmFloor(y) && cmAbs(y) <= 1000000) {
    long n = (long)(y < 0 ? -y : y); double r = 1, b = x;
    while (n) { if (n & 1) r *= b; b *= b; n >>= 1; }
    if (y < 0) { if (r == 0) { e->err = 1; return 0; } return 1 / r; }
    return r;
  }
  if (x <= 0) { e->err = 1; return 0; }
  return cmExp(y * cmLn(x));
}
static double cmFact(double x, CmEv *e) {
  double r = 1; int i;
  if (x < 0 || x != cmFloor(x) || x > 170) { e->err = 1; return 0; }
  for (i = 2; i <= (int)x; i++) r *= i;
  return r;
}
static int cmWord(const char *p, const char *w) { while (*w) { if (*p != *w) return 0; p++; w++; } return 1; }
static double cmPrimary(CmEv *e) {
  double v = 0;
  const char *p = e->p;
  if (*p == '(') {
    e->p = p + 1; v = cmSum(e);
    if (*e->p == ')') e->p++;
    else if (*e->p) e->err = 1;
    return v;
  }
  if (cmIsDig(*p) || *p == '.') {
    double scale = 0;
    for (; cmIsDig(*p) || *p == '.'; p++) {
      if (*p == '.') { if (scale) { e->err = 1; return 0; } scale = 1; continue; }
      if (scale) { scale *= 10; v += (*p - '0') / scale; } else v = v * 10 + (*p - '0');
    }
    if (*p == 'E') {   // 1.5E3
      int neg = 0, ex = 0, n = 0;
      p++;
      if (*p == '-') { neg = 1; p++; }
      while (cmIsDig(*p) && n < 3) { ex = ex * 10 + (*p - '0'); p++; n++; }
      while (ex-- > 0) v = neg ? v / 10 : v * 10;
    }
    e->p = p;
    return v;
  }
  if (cmWord(p, "pi")) { e->p = p + 2; return CM_PI; }
  if (*p == 'e' && p[1] != 'x') { e->p = p + 1; return 2.71828182845904523536; }
  if (cmIsAlpha(*p)) {
    int f = 0; const char *q = p;
    if (cmWord(p, "asin(")) { f = 4; p += 5; } else if (cmWord(p, "acos(")) { f = 5; p += 5; } else if (cmWord(p, "atan(")) { f = 6; p += 5; }
    else if (cmWord(p, "sqrt(")) { f = 9; p += 5; } else if (cmWord(p, "sin(")) { f = 1; p += 4; } else if (cmWord(p, "cos(")) { f = 2; p += 4; }
    else if (cmWord(p, "tan(")) { f = 3; p += 4; } else if (cmWord(p, "exp(")) { f = 10; p += 4; } else if (cmWord(p, "ln(")) { f = 7; p += 3; }
    else if (cmWord(p, "log(")) { f = 8; p += 4; }
    if (!f) { e->err = 1; return 0; }
    (void)q;
    e->p = p; v = cmSum(e);
    if (*e->p == ')') e->p++; else if (*e->p) e->err = 1;
    if (e->err) return 0;
    switch (f) {
      case 1: return cmSin(e->rad ? v : v * CM_PI / 180);
      case 2: return cmCos(e->rad ? v : v * CM_PI / 180);
      case 3: { double c = cmCos(e->rad ? v : v * CM_PI / 180); if (cmAbs(c) < 1e-12) { e->err = 1; return 0; } return cmSin(e->rad ? v : v * CM_PI / 180) / c; }
      case 4: if (v > 1 || v < -1) { e->err = 1; return 0; } return e->rad ? cmAsin(v) : cmAsin(v) * 180 / CM_PI;
      case 5: if (v > 1 || v < -1) { e->err = 1; return 0; } return e->rad ? CM_PI / 2 - cmAsin(v) : 90 - cmAsin(v) * 180 / CM_PI;
      case 6: return e->rad ? cmAtan(v) : cmAtan(v) * 180 / CM_PI;
      case 7: if (v <= 0) { e->err = 1; return 0; } return cmLn(v);
      case 8: if (v <= 0) { e->err = 1; return 0; } return cmLn(v) / cmLn(10);
      case 9: if (v < 0) { e->err = 1; return 0; } return cmSqrt(v);
      case 10: return cmExp(v);
    }
  }
  e->err = 1;
  return 0;
}
static double cmPost(CmEv *e) {
  double v = cmPrimary(e);
  while (!e->err && *e->p == '!') { e->p++; v = cmFact(v, e); }
  return v;
}
static double cmUnary(CmEv *e) {
  if (*e->p == '-') { e->p++; return -cmUnary(e); }
  if (*e->p == '+') { e->p++; return cmUnary(e); }
  { double b = cmPost(e);
    if (!e->err && *e->p == '^') { double x; e->p++; x = cmUnary(e); return cmPow(b, x, e); }
    return b; }
}
static double cmTerm(CmEv *e) {
  double v = cmUnary(e);
  while (!e->err) {
    char c = *e->p;
    if (c == '*') { e->p++; v *= cmUnary(e); }
    else if (c == '/') { double d; e->p++; d = cmUnary(e); if (d == 0) { e->err = 1; return 0; } v /= d; }
    else if (c == '(' || cmIsAlpha(c)) v *= cmUnary(e);   // 2pi, 3(4+1)
    else break;
  }
  return v;
}
static double cmSum(CmEv *e) {
  double v = cmTerm(e);
  while (!e->err) {
    if (*e->p == '+') { e->p++; v += cmTerm(e); }
    else if (*e->p == '-') { e->p++; v -= cmTerm(e); }
    else break;
  }
  return v;
}
// the value of a text such as "sin(30)*2"; *err set on a mistake
static double cmEval(const char *s, int rad, int *err) {
  CmEv e; double v;
  e.p = s; e.err = 0; e.rad = rad;
  v = cmSum(&e);
  if (*e.p) e.err = 1;
  *err = e.err;
  return e.err ? 0 : v;
}

// ---------------------------------------------------------------- units
// kind: 0 plain (factor to the base unit), 1 temperature, 2 pace (min per km, from km/h)
typedef struct { const char *name; double f; int kind; } CmUnit;
static const CmUnit cmLength[] = { { "m", 1, 0 }, { "km", 1000, 0 }, { "cm", 0.01, 0 }, { "mm", 0.001, 0 }, { "in", 0.0254, 0 }, { "ft", 0.3048, 0 }, { "yd", 0.9144, 0 }, { "mi", 1609.344, 0 }, { "nm", 1852, 0 } };
static const CmUnit cmWeight[] = { { "kg", 1, 0 }, { "g", 0.001, 0 }, { "mg", 0.000001, 0 }, { "t", 1000, 0 }, { "lb", 0.45359237, 0 }, { "oz", 0.028349523125, 0 } };
static const CmUnit cmTemp[] = { { "\260C", 1, 1 }, { "\260F", 1, 1 }, { "K", 1, 1 } };
static const CmUnit cmSpeed[] = { { "km/h", 1, 0 }, { "m/s", 3.6, 0 }, { "mph", 1.609344, 0 }, { "kn", 1.852, 0 }, { "min/km", 1, 2 } };
static const CmUnit cmPress[] = { { "hPa", 1, 0 }, { "kPa", 10, 0 }, { "bar", 1000, 0 }, { "inHg", 33.8638866667, 0 }, { "mmHg", 1.33322368421, 0 }, { "psi", 68.9475729318, 0 } };
#define CM_NCAT 5
static const char *cmCatName[CM_NCAT] = { "Length", "Weight", "Temp", "Speed", "Press." };
static const int cmCatN[CM_NCAT] = { 9, 6, 3, 5, 6 };
static const CmUnit *cmCat(int c) { return c == 0 ? cmLength : c == 1 ? cmWeight : c == 2 ? cmTemp : c == 3 ? cmSpeed : cmPress; }
// v from unit a to unit b of category c; *err when it cannot be (pace of zero)
static double cmConvert(int c, int a, int b, double v, int *err) {
  const CmUnit *u = cmCat(c); double base;
  *err = 0;
  if (c == 2) {   // via Celsius
    double cel = a == 0 ? v : a == 1 ? (v - 32) * 5 / 9 : v - 273.15;
    return b == 0 ? cel : b == 1 ? cel * 9 / 5 + 32 : cel + 273.15;
  }
  if (u[a].kind == 2) { if (v == 0) { *err = 1; return 0; } base = 60 / v; }   // min/km to km/h
  else base = v * u[a].f;
  if (u[b].kind == 2) { if (base == 0) { *err = 1; return 0; } return 60 / base; }
  return base / u[b].f;
}

// ---------------------------------------------------------------- dates
static long cmDays(int y, int m, int d) {   // days since 1970-01-01
  long era, yoe, doy, doe;
  y -= m <= 2;
  era = (y >= 0 ? y : y - 399) / 400;
  yoe = y - era * 400;
  doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}
static void cmCivil(long z, int *y, int *m, int *d) {
  long era, doe, yoe, doy, mp;
  z += 719468;
  era = (z >= 0 ? z : z - 146096) / 146097;
  doe = z - era * 146097;
  yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  *y = (int)(yoe + era * 400);
  doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  mp = (5 * doy + 2) / 153;
  *d = (int)(doy - (153 * mp + 2) / 5 + 1);
  *m = (int)(mp < 10 ? mp + 3 : mp - 9);
  if (*m <= 2) (*y)++;
}
static int cmDim(int y, int m) { static const int d[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 }; return m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 29 : d[m - 1]; }
static int cmValidDate(int y, int m, int d) { return y >= 1 && y <= 9999 && m >= 1 && m <= 12 && d >= 1 && d <= cmDim(y, m); }
static int cmWeekday(long days) { long w = (days + 4) % 7; return (int)(w < 0 ? w + 7 : w); }   // 0 = Sunday
// the calendar difference a to b (a <= b): years, months, days
static void cmSpan(long a, long b, int *yy, int *mm, int *dd) {
  int y1, m1, d1, y2, m2, d2;
  cmCivil(a, &y1, &m1, &d1); cmCivil(b, &y2, &m2, &d2);
  *yy = y2 - y1; *mm = m2 - m1; *dd = d2 - d1;
  if (*dd < 0) { *mm -= 1; *dd += cmDim(m2 == 1 ? y2 - 1 : y2, m2 == 1 ? 12 : m2 - 1); }
  if (*mm < 0) { *yy -= 1; *mm += 12; }
}
// "2026-12-25" from digits typed so far ("20261225", "2026122"...): out is the shown text; returns the digits count
static void cmDateText(const char *digits, char *out) {
  int n = 0, k = 0; const char *p;
  for (p = digits; *p && n < 8; p++, n++) { if (n == 4 || n == 6) out[k++] = '-'; out[k++] = *p; }
  out[k] = 0;
}

// ---------------------------------------------------------------- the programmer's bases
static void cmBase(unsigned long v, int base, char *out) {
  char t[40]; int n = 0, i;
  if (v == 0) t[n++] = '0';
  while (v) { int d = (int)(v % base); t[n++] = (char)(d < 10 ? '0' + d : 'A' + d - 10); v /= base; }
  for (i = 0; i < n; i++) out[i] = t[n - 1 - i];
  out[n] = 0;
}
static int cmDigit(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 99; }
static unsigned long cmFromBase(const char *s, int base) {   // 32 bits
  unsigned long long v = 0;
  for (; *s; s++) { int d = cmDigit(*s); if (d >= base) break; v = v * base + d; v &= 0xFFFFFFFFULL; }
  return (unsigned long)v;
}
// 32 bits in groups of four, the high half and the low half
static void cmBits(unsigned long v, char *hi, char *lo) {
  int i, k = 0;
  for (i = 31; i >= 16; i--) { hi[k++] = (char)('0' + ((v >> i) & 1)); if (i % 4 == 0 && i > 16) hi[k++] = ' '; }
  hi[k] = 0; k = 0;
  for (i = 15; i >= 0; i--) { lo[k++] = (char)('0' + ((v >> i) & 1)); if (i % 4 == 0 && i > 0) lo[k++] = ' '; }
  lo[k] = 0;
}
#endif
