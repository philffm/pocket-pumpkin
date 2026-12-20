// scrturn.h: the screens before Palm OS (start screen, passphrase) the way up the screen was last used. libkindle
// writes the degrees to the file named in PUMPKIN_ROTLAST, outside the encrypted data. The programs draw in the
// turned picture; only the pixel, the refreshed box and the touch are mapped to the panel (as libkindle/turn.h).
static int rot, pw, ph;   // the turn, and the panel's own size

static int turn_read(void) {
  const char *p = getenv("PUMPKIN_ROTLAST");
  FILE *f;
  int d = 0;
  if (p && (f = fopen(p, "r")) != NULL) {
    if (fscanf(f, "%d", &d) != 1) d = 0;
    fclose(f);
  }
  return d == 90 || d == 180 || d == 270 ? d : 0;
}
static void turn_init(int *w, int *h, int deg) {
  rot = deg; pw = *w; ph = *h;
  if (rot == 90 || rot == 270) { *w = ph; *h = pw; }
}
static void turn_point(int *x, int *y) {   // picture -> panel
  int a = *x, b = *y;
  if (rot == 90) { *x = pw - 1 - b; *y = a; }
  else if (rot == 270) { *x = b; *y = ph - 1 - a; }
  else if (rot == 180) { *x = pw - 1 - a; *y = ph - 1 - b; }
}
static void turn_back(int *x, int *y) {   // panel -> picture
  int a = *x, b = *y;
  if (rot == 90) { *x = b; *y = pw - 1 - a; }
  else if (rot == 270) { *x = ph - 1 - b; *y = a; }
  else if (rot == 180) { *x = pw - 1 - a; *y = ph - 1 - b; }
}
static inline void turn_box(int *x0, int *y0, int *x1, int *y1) {   // x1, y1: one past the end
  int ax = *x0, ay = *y0, bx = *x1 - 1, by = *y1 - 1;
  turn_point(&ax, &ay);
  turn_point(&bx, &by);
  *x0 = ax < bx ? ax : bx; *x1 = (ax < bx ? bx : ax) + 1;
  *y0 = ay < by ? ay : by; *y1 = (ay < by ? by : ay) + 1;
}
