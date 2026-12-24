// sunpos.h: where the sun stands over the earth: the point under it (latitude = declination, longitude) for a moment in time.
// Without libm, as in Offgrid: its own cos, atan and square root. Good to a fraction of a degree for 2000 to 2100.
#ifndef KSUNPOS_H
#define KSUNPOS_H
#define KSP_PI 3.14159265358979
static double kspAbs(double x) { return x < 0 ? -x : x; }
static double kspSqrt(double x) { double r = x > 1 ? x : 1; Int16 i; if (x <= 0) return 0; for (i = 0; i < 30; i++) r = (r + x / r) / 2; return r; }
static double kspCos(double d) {   // degrees
  double x, x2;
  Boolean neg = false;
  d = kspAbs(d);
  while (d >= 360) d -= 360;
  if (d > 180) d = 360 - d;
  if (d > 90) { d = 180 - d; neg = true; }
  x = d * (KSP_PI / 180); x2 = x * x;
  x = 1 - x2 / 2 + x2 * x2 / 24 - x2 * x2 * x2 / 720 + x2 * x2 * x2 * x2 / 40320;
  return neg ? -x : x;
}
static double kspSin(double d) { return kspCos(d - 90); }
static double kspAtan(double z) { double a = kspAbs(z), r = a <= 1 ? a * (KSP_PI / 4) - a * (a - 1) * (0.2447 + 0.0663 * a) : KSP_PI / 2 - (1 / a * (KSP_PI / 4) - (1 / a) * (1 / a - 1) * (0.2447 + 0.0663 / a)); return z < 0 ? -r : r; }
static double kspAtan2(double y, double x) {
  if (x == 0) return y > 0 ? KSP_PI / 2 : y < 0 ? -KSP_PI / 2 : 0;
  if (kspAbs(x) >= kspAbs(y)) { double a = kspAtan(y / x); return x > 0 ? a : (y >= 0 ? a + KSP_PI : a - KSP_PI); }
  { double a = kspAtan(x / y); return y > 0 ? KSP_PI / 2 - a : -KSP_PI / 2 - a; }
}
// unix: seconds since 1970 (UTC). decl: degrees north of the equator; lon: degrees east, -180 to 180
static void kspSunPoint(UInt32 unixSecs, double *decl, double *lon) {
  double d = unixSecs / 86400.0 + 2440587.5 - 2451545.0, L, g, lam, s1, ra, eot, hours;
  L = 280.46 + 0.9856474 * d; L -= 360 * (Int32)(L / 360); if (L < 0) L += 360;
  g = 357.528 + 0.9856003 * d;
  lam = L + 1.915 * kspSin(g) + 0.020 * kspSin(2 * g);
  s1 = kspSin(23.439) * kspSin(lam);
  *decl = kspAtan2(s1, kspSqrt(1 - s1 * s1)) * (180 / KSP_PI);
  ra = kspAtan2(kspCos(23.439) * kspSin(lam), kspCos(lam)) * (180 / KSP_PI); if (ra < 0) ra += 360;
  eot = L - ra; while (eot > 180) eot -= 360; while (eot < -180) eot += 360;
  hours = (unixSecs % 86400UL) / 3600.0;
  *lon = 15 * (12 - hours) - eot;
  while (*lon > 180) *lon -= 360; while (*lon < -180) *lon += 360;
}
#endif
