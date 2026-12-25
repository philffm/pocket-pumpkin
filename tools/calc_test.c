#include <stdio.h>
#include <math.h>
#include <string.h>
#include "apps/Calc/calcmath.h"
static int bad;
static void chk(const char *what, double got, double want, double tol) { if (fabs(got - want) > tol) { printf("FAIL %s: got %.12g want %.12g\n", what, got, want); bad++; } }
static void ev(const char *s, int rad, double want) { int e; double v = cmEval(s, rad, &e); if (e) { printf("FAIL %s: error\n", s); bad++; } else chk(s, v, want, 1e-9 * (fabs(want) + 1)); }
static void ee(const char *s) { int e; cmEval(s, 0, &e); if (!e) { printf("FAIL %s: no error\n", s); bad++; } }
static void tx(double v, const char *want) { char b[40]; cmFmt(v, b); if (strcmp(b, want)) { printf("FAIL fmt %.12g: '%s' want '%s'\n", v, b, want); bad++; } }
int main(void) {
  double x; int i, e;
  for (x = -50; x <= 50; x += 0.37) { chk("sin", cmSin(x), sin(x), 1e-9); chk("cos", cmCos(x), cos(x), 1e-9); }
  for (x = 0.001; x < 1e6; x *= 1.7) { chk("ln", cmLn(x), log(x), 1e-9); chk("sqrt", cmSqrt(x), sqrt(x), 1e-9 * sqrt(x)); }
  for (x = -20; x < 20; x += 0.31) chk("exp", cmExp(x) / exp(x), 1, 1e-9);
  for (x = -30; x < 30; x += 0.41) chk("atan", cmAtan(x), atan(x), 1e-9);
  for (x = -0.99; x < 1; x += 0.07) chk("asin", cmAsin(x), asin(x), 1e-9);
  ev("1+2*3", 0, 7); ev("(1+2)*3", 0, 9); ev("2^10", 0, 1024); ev("2^-1", 0, 0.5); ev("-2^2", 0, -4); ev("sin(30)", 0, 0.5); ev("sin(30)*2", 0, 1);
  ev("cos(60)", 0, 0.5); ev("tan(45)", 0, 1); ev("asin(0.5)", 0, 30); ev("acos(0.5)", 0, 60); ev("atan(1)", 0, 45); ev("sin(pi/2)", 1, 1);
  ev("ln(e)", 0, 1); ev("log(1000)", 0, 3); ev("sqrt(2)", 0, 1.41421356237); ev("5!", 0, 120); ev("10^(2", 0, 100); ev("2pi", 0, 6.28318530718);
  ev("1.5E3", 0, 1500); ev("1E-2", 0, 0.01); ev("exp(1)", 0, 2.71828182846); ev("3(4+1)", 0, 15); ev("100/8", 0, 12.5); ev("0.1+0.2", 0, 0.3);
  ev("2^0.5", 0, 1.41421356237); ev("8^(1/3)", 0, 2); ev("(2", 0, 2); ev("sin(90", 0, 1);
  ee("1/0"); ee("ln(0)"); ee("sqrt(-1)"); ee("asin(2)"); ee("tan(90)"); ee("2++"); ee("*3"); ee("(-8)^0.5"); ee("1..2"); ee("171!"); ee(")");
  tx(0, "0"); tx(1, "1"); tx(-1.5, "-1.5"); tx(0.1 + 0.2, "0.3"); tx(1234.56, "1234.56"); tx(1.0 / 3, "0.333333333"); tx(4294967296.0, "4294967296"); tx(9999999999.0, "9999999999");
  tx(1e10, "1E10"); tx(1.5e12, "1.5E12"); tx(2.5e-7, "2.5E-7"); tx(-3e-9, "-3E-9"); tx(123456.789012, "123456.789"); tx(0.000123, "0.000123"); tx(100, "100");
  { int er; chk("c m->km", cmConvert(0, 0, 1, 1500, &er), 1.5, 1e-12); chk("ft->m", cmConvert(0, 5, 0, 10, &er), 3.048, 1e-12); chk("mi->km", cmConvert(0, 7, 1, 1, &er), 1.609344, 1e-12);
    chk("C->F", cmConvert(2, 0, 1, 100, &er), 212, 1e-9); chk("F->C", cmConvert(2, 1, 0, -40, &er), -40, 1e-9); chk("K->C", cmConvert(2, 2, 0, 273.15, &er), 0, 1e-9); chk("C->K", cmConvert(2, 0, 2, 0, &er), 273.15, 1e-9);
    chk("kmh->pace", cmConvert(3, 0, 4, 12, &er), 5, 1e-12); chk("pace->kmh", cmConvert(3, 4, 0, 5, &er), 12, 1e-12); chk("pace 0", cmConvert(3, 4, 0, 0, &er), 0, 0); if (!er) { printf("FAIL pace0 err\n"); bad++; }
    chk("hPa->inHg", cmConvert(4, 0, 3, 1013.25, &er), 29.9212, 1e-3); chk("kn->kmh", cmConvert(3, 3, 0, 10, &er), 18.52, 1e-9); chk("lb->kg", cmConvert(1, 4, 0, 10, &er), 4.5359237, 1e-9);
    chk("oz->g", cmConvert(1, 5, 1, 1, &er), 28.349523125, 1e-9); chk("mph->kmh", cmConvert(3, 2, 0, 60, &er), 96.56064, 1e-9); chk("psi->bar", cmConvert(4, 5, 2, 14.5, &er), 0.99974, 1e-3); }
  chk("days epoch", (double)cmDays(1970, 1, 1), 0, 0); chk("days 2000", (double)cmDays(2000, 1, 1), 10957, 0); chk("days 2026-12-25", (double)cmDays(2026, 12, 25), 20812, 0);
  chk("wd 1970", cmWeekday(0), 4, 0); chk("wd 2026-12-25", cmWeekday(cmDays(2026, 12, 25)), 5, 0); chk("wd 1969-12-31", cmWeekday(-1), 3, 0);
  for (i = -719000; i < 800000; i += 997) { int y, m, d; cmCivil(i, &y, &m, &d); if (cmDays(y, m, d) != i || !cmValidDate(y, m, d)) { printf("FAIL civil %d\n", i); bad++; break; } }
  { int y, m, d; cmCivil(cmDays(2024, 2, 29) + 1, &y, &m, &d); chk("leap+1", y * 10000 + m * 100 + d, 20240301, 0); chk("2023 feb", cmDim(2023, 2), 28, 0); chk("1900 feb", cmDim(1900, 2), 28, 0); chk("2000 feb", cmDim(2000, 2), 29, 0);
    chk("valid feb30", cmValidDate(2026, 2, 30), 0, 0); chk("valid ok", cmValidDate(2026, 12, 31), 1, 0);
    cmSpan(cmDays(2026, 1, 31), cmDays(2026, 12, 25), &y, &m, &d); chk("span y", y, 0, 0); chk("span m", m, 10, 0); chk("span d", d, 24, 0);
    cmSpan(cmDays(2000, 2, 29), cmDays(2026, 2, 28), &y, &m, &d); chk("span2 y", y, 25, 0); chk("span2 m", m, 11, 0); chk("span2 d", d, 30, 0);
    cmSpan(cmDays(2026, 3, 31), cmDays(2026, 4, 30), &y, &m, &d); chk("span3 m", m, 0, 0); chk("span3 d", d, 30, 0); }
  { char b[20]; cmDateText("20261225", b); if (strcmp(b, "2026-12-25")) { printf("FAIL datetext %s\n", b); bad++; } cmDateText("20261", b); if (strcmp(b, "2026-1")) { printf("FAIL datetext2 %s\n", b); bad++; } cmDateText("", b); if (b[0]) bad++; }
  { char b[40], h[40], l[40]; cmBase(255, 16, b); if (strcmp(b, "FF")) { printf("FAIL hex %s\n", b); bad++; } cmBase(0, 2, b); if (strcmp(b, "0")) bad++; cmBase(5, 2, b); if (strcmp(b, "101")) bad++; cmBase(64, 8, b); if (strcmp(b, "100")) bad++;
    cmBase(4294967295UL, 10, b); if (strcmp(b, "4294967295")) { printf("FAIL max %s\n", b); bad++; }
    if (cmFromBase("FF", 16) != 255 || cmFromBase("1010", 2) != 10 || cmFromBase("777", 8) != 511 || cmFromBase("4294967295", 10) != 4294967295UL || cmFromBase("FFFFFFFFF", 16) != 0xFFFFFFFFUL) { printf("FAIL frombase\n"); bad++; }
    cmBits(0xA5F0000FUL, h, l); if (strcmp(h, "1010 0101 1111 0000") || strcmp(l, "0000 0000 0000 1111")) { printf("FAIL bits '%s' '%s'\n", h, l); bad++; } }
  (void)e;
  printf(bad ? "%d FAILED\n" : "all ok\n", bad);
  return bad != 0;
}
