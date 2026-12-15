#include "grail_host.c"
#include "../glyphs.h"
#include <stdlib.h>
// feed a glyph as a pen trace into the real recognizer, at a given box size, with optional jitter
static int run(const Glyph *g, int W, int H, int jit, unsigned seed) {
  uint32_t st; int i, k, x, y, got;
  srand(seed);
  grail_reset(); grail_begin(g->alpha);
  for (i = 0; i + 1 < g->n; i++) {
    int x0 = g->p[i][0], y0 = g->p[i][1], x1 = g->p[i+1][0], y1 = g->p[i+1][1];
    int steps = 20;
    for (k = (i ? 1 : 0); k <= steps; k++) {
      x = (x0 + (x1 - x0) * k / steps) * W / 100 + (jit ? rand() % (2*jit+1) - jit : 0);
      y = (y0 + (y1 - y0) * k / steps) * H / 100 + (jit ? rand() % (2*jit+1) - jit : 0);
      grail_stroke(x + 10, y + 10);
    }
  }
  got = grail_end(&st);
  return got;
}
int main(void) {
  int sizes[][2] = {{30,30},{45,45},{60,60},{60,40},{40,60}}, bad = 0, total = 0, s, i;
  for (s = 0; s < 5; s++) for (i = 0; i < (int)(sizeof(glyphs)/sizeof(glyphs[0])); i++) {
    int got = run(&glyphs[i], sizes[s][0], sizes[s][1], 0, 1);
    total++;
    if (got != glyphs[i].ch) { bad++; printf("FAIL %c (alpha=%d) size %dx%d got %d '%c'\n", glyphs[i].ch, glyphs[i].alpha, sizes[s][0], sizes[s][1], got, got > 32 ? got : '?'); }
  }
  printf("%d of %d fail (no jitter)\n", bad, total);
  bad = total = 0;
  for (s = 0; s < 40; s++) for (i = 0; i < (int)(sizeof(glyphs)/sizeof(glyphs[0])); i++) {
    int got = run(&glyphs[i], 50, 50, 1, 100 + s); total++;
    if (got != glyphs[i].ch) bad++;
  }
  printf("with jitter +-1: %d of %d fail\n", bad, total);
  return 0;
}
