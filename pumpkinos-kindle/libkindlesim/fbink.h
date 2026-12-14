// Fake FBInk for desktop simulation of libkindle: in-memory 8bpp 1072x1448 framebuffer, frames dumped as PGM.
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
enum { WFM_AUTO = 0, WFM_DU, WFM_GC16, WFM_GC4, WFM_A2, WFM_GL16 };
#define LAST_MARKER 0U
static int fbink_wait_for_complete(int fd, unsigned marker) { (void)fd; (void)marker; return 0; }
typedef struct { bool is_quiet, is_flashing; int wfm_mode; } FBInkConfig;
typedef struct { uint32_t screen_width, screen_height, scanline_stride, bpp; bool inverted_grayscale, is_mtk; char device_name[32], device_codename[32]; } FBInkState;
#ifndef SIM_W   // another panel: make with -DSIM_W=600 -DSIM_H=800 (docs/PORTING.md)
#define SIM_W 1072
#define SIM_H 1448
#endif
static uint8_t sim_fb[SIM_W * SIM_H];
static int sim_frame = 0;
static int fbink_open(void) { return 3; }
static int fbink_init(int fd, const FBInkConfig *c) { return 0; }
static void fbink_get_state(const FBInkConfig *c, FBInkState *s) {
  s->screen_width = SIM_W; s->screen_height = SIM_H; s->scanline_stride = SIM_W; s->bpp = 8;
  s->inverted_grayscale = 0; s->is_mtk = 1; snprintf(s->device_name, 32, "Sim"); snprintf(s->device_codename, 32, "sim");
}
static unsigned char *fbink_get_fb_pointer(int fd, size_t *len) { *len = sizeof(sim_fb); return sim_fb; }
static int fbink_refresh(int fd, uint32_t t, uint32_t l, uint32_t w, uint32_t h, const FBInkConfig *c) {
  char name[64]; FILE *fp;
  { FILE *lg = fopen("/tmp/sim/refresh.log", "a");   // what a real panel would do: area, mode, flash
    if (lg) { fprintf(lg, "%d %u %u %u %u %d %d\n", sim_frame, l, t, w, h, c->wfm_mode, c->is_flashing); fclose(lg); } }
  snprintf(name, sizeof(name), "/tmp/sim/frame_%04d.pgm", sim_frame++);
  if ((fp = fopen(name, "wb"))) { fprintf(fp, "P5\n%d %d\n255\n", SIM_W, SIM_H); fwrite(sim_fb, 1, sizeof(sim_fb), fp); fclose(fp); }
  return 0;
}
