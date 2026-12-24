// Mac test for khires.h: renders the QWERTZ lower keyboard of pumpkin.c the way the panel would show it and writes a PGM.
//   cc -O2 -Wall -o /tmp/test_khires test_khires.c -lm && /tmp/test_khires 1272 52 out.pgm   (panel width, unit in strip rows, file)
#include <stdio.h>
#include <stdlib.h>
#include "khires.h"

typedef struct { const char *label; int code, weight; } kk_t;   // as kbd_key_t in pumpkin.c
static kk_t keys[64]; static int nk;
static void add(const char *l, int c, int w) { keys[nk].label = l; keys[nk].code = c; keys[nk++].weight = w; }
int main(int argc, char **argv) {
  int sw = argc > 1 ? atoi(argv[1]) : 1272, unit = argc > 2 ? atoi(argv[2]) : 52, S = 2;
  const char *rows[4] = { "1234567890", "qwertzuiop", "asdfghjkl", "yxcvbnm" }, *p; char lab[64][2];
  int r, i, m = 3, H = 2 + unit * 19 / 4, y = 2, rowno = 0, nl = 0; static khr_key_t out[80]; int no = 0;
  for (r = 0; r < 4; r++) {
    int half = r == 2 && strlen(rows[r]) < 10;
    if (r == 3) add("shift", 158, 15);
    if (half) add(NULL, -2, 5);
    for (p = rows[r]; *p; p++) add(NULL, *p, 10);
    if (half) add(NULL, -2, 5);
    if (r == 3) add("bksp", 8, 15);
    add(NULL, -1, 0);
  }
  add("123", 159, 15); add(NULL, ',', 25); add("DE", ' ', 27); add(NULL, '.', 25); add("enter", 13, 15); add(NULL, -1, 0);
  {
    int a, total, x, w, k, rowH; khr_t R; int HP = (H + 2) * S;
    R.w = sw; R.h = HP; R.img = malloc((size_t)sw * HP);
    R.paper = 230; R.edge = 175; R.key = 255; R.mod = 215; R.ink = 20; R.radius = 14; R.gap = 5; R.edgew = 2;
    for (a = 0; a < nk; ) {
      rowH = (rowno == 0) ? unit * 3 / 4 : unit;
      for (total = 0, k = a; keys[k].code != -1; k++) total += keys[k].weight;
      for (x = m, k = a; keys[k].code != -1; k++) {
        w = keys[k].weight * (320 - 2 * m) / total;
        if (keys[k + 1].code == -1) w = 320 - m - x;
        if (keys[k].code >= 0) {
          khr_key_t *o = &out[no++];
          o->x0 = x * sw / 320; o->x1 = (x + w) * sw / 320; o->y0 = y * S; o->y1 = (y + rowH) * S;
          if (keys[k].label) o->label = keys[k].label; else { lab[nl][0] = (char)keys[k].code; lab[nl][1] = 0; o->label = lab[nl++]; }
          o->style = keys[k].code == 13 ? 2 : (keys[k].code == 158 || keys[k].code == 8 || keys[k].code == 159) ? 1 : 0;
        }
        x += w;
      }
      y += rowH; rowno++; a = k + 1;
    }
    khr_render(&R, out, no);
    { FILE *f = fopen(argc > 3 ? argv[3] : "out.pgm", "wb"); fprintf(f, "P5\n%d %d\n255\n", R.w, R.h); fwrite(R.img, 1, (size_t)R.w * R.h, f); fclose(f); }
    printf("%d keys, %dx%d panel px, key cell %dx%d px\n", no, R.w, R.h, out[1].x1 - out[1].x0, out[1].y1 - out[1].y0);
  }
  return 0;
}
