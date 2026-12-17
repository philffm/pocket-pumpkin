// Kindle e-ink window provider for PumpkinOS: draws through FBInk, scales the
// logical Palm screen by an integer factor, reads multitouch input.
#include <time.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <signal.h>

#include "sys.h"
#include "script.h"
#include "pwindow.h"
#include "debug.h"
#include "xalloc.h"

#include "fbink.h"

typedef struct {
  int fbfd, tfd;
  uint8_t *fbp;
  size_t fblen;
  int sw, sh, bpp, stride, inverted;   // physical screen
  int lw, lh, scale, ox, oy;           // logical screen and placement
  int xmin, xmax, ymin, ymax;
  int x, y, down, pending_down, moved, touch_changed;
  int dirty, dx0, dy0, dx1, dy1, nrefresh, first;
  int barh, bar_y, ppx, ppy, press_px, press_in_bar, pend_key, pressed_btn;
  int pfd;              // power events from run.sh (KINDLE_POWER_FIFO): 'L' going to sleep, 'U' waking up, 'P' power key
  int kfd;              // input device with the power key
  int locked;           // lock screen shown
  int dark;             // dark mode: everything drawn inverted (file vfs/app_card/PALM/dark, set from Home)
  int64_t used_at;      // the last touch or power event (monotonic ms)
  int autolock;         // lock after this many idle minutes, 0: never (file vfs/app_card/PALM/autolock)
  int64_t dark_check;   // next time to look for that file (ms)
  int diatop;                  // first panel row of the Graffiti area / keyboard (0: not drawn yet)
  int du, ux0, uy0, ux1, uy1;   // area drawn in DU since the pen went down: redrawn in full quality after
  int tdu, tx0, ty0, tx1, ty1;  // text above the keyboard drawn in DU while typing: redrawn in GL16 once typing pauses
  int64_t tclean_at;            // when that clean pass is due (ms)
  int64_t dia_at;               // the last time a key or ink was drawn with the pen down (ms)
  int typeslow;                 // vfs/app_card/PALM/typeslow exists: typing is drawn the old way (GL16, waits for the last refresh)
  int64_t type_check;           // next time to look for that file (ms)
  int fast;             // vfs/app_card/PALM/fast exists (Intro playing): A2 waveform, no periodic flash
  int nframes;          // refreshes since fps_t, written to PALM/fps_now each second in fast mode
  int64_t fps_t;
  int dimmed;           // the front light is dimmed after a pause (Settings > Power); light still holds the level to go back to
  int light;            // front light level last seen in vfs/app_card/PALM/light (set from Home), -1 none
  int64_t flash_at;     // full-screen flash due at this time (ms), 0 = none
  uint8_t *shadow;      // the screen as last sent to the panel (8 bpp): what really changed is refreshed, no more
  long acc;             // area refreshed since the last flash: the next periodic flash is due by area, not by count
  FBInkConfig cfg;
} kfb_t;

// --- on-screen button bar (replaces the Palm silkscreen / DIA) ---
#define NBTN 6
static const char *btn_label[NBTN] = { "HOME", "MENU", "FIND", "KEYS", "UP", "DOWN" };
static const int btn_key[NBTN] = { WINDOW_KEY_HOME, 0x105 /*vchrMenu*/, 0x10A /*vchrFind*/, 0x109 /*vchrKeyboard*/, WINDOW_KEY_UP, WINDOW_KEY_DOWN };

static const struct { char c; uint8_t r[7]; } font5x7[] = {
  {'H',{0x11,0x11,0x11,0x1f,0x11,0x11,0x11}}, {'O',{0x0e,0x11,0x11,0x11,0x11,0x11,0x0e}},
  {'M',{0x11,0x1b,0x15,0x15,0x11,0x11,0x11}}, {'E',{0x1f,0x10,0x10,0x1e,0x10,0x10,0x1f}},
  {'N',{0x11,0x19,0x15,0x13,0x11,0x11,0x11}}, {'U',{0x11,0x11,0x11,0x11,0x11,0x11,0x0e}},
  {'F',{0x1f,0x10,0x10,0x1e,0x10,0x10,0x10}}, {'I',{0x0e,0x04,0x04,0x04,0x04,0x04,0x0e}},
  {'D',{0x1e,0x11,0x11,0x11,0x11,0x11,0x1e}}, {'K',{0x11,0x12,0x14,0x18,0x14,0x12,0x11}},
  {'Y',{0x11,0x11,0x0a,0x04,0x04,0x04,0x04}}, {'S',{0x0f,0x10,0x10,0x0e,0x01,0x01,0x1e}},
  {'P',{0x1e,0x11,0x11,0x1e,0x10,0x10,0x10}}, {'W',{0x11,0x11,0x11,0x15,0x15,0x15,0x0a}},
};

static void put8(kfb_t *f, int x, int y, uint8_t g) {
  if (x < 0 || y < 0 || x >= f->sw || y >= f->sh) return;
  uint8_t *row = f->fbp + (size_t)y * f->stride;
  if (f->inverted) g = 255 - g;
  switch (f->bpp) {
    case 8: row[x] = g; break;
    case 16: ((uint16_t *)row)[x] = (uint16_t)(((g >> 3) << 11) | ((g >> 2) << 5) | (g >> 3)); break;
    case 32: ((uint32_t *)row)[x] = 0xff000000u | (g << 16) | (g << 8) | g; break;
  }
}

static void fill(kfb_t *f, int x0, int y0, int x1, int y1, uint8_t g) {
  int x, y;
  for (y = y0; y < y1; y++) for (x = x0; x < x1; x++) put8(f, x, y, g);
}

static void draw_text(kfb_t *f, const char *s, int cx, int cy, int sc, uint8_t g) {
  int n = strlen(s), w = n * 6 * sc - sc, x0 = cx - w / 2, y0 = cy - 7 * sc / 2, i, k, r, c;
  for (i = 0; i < n; i++) {
    for (k = 0; k < (int)(sizeof(font5x7) / sizeof(font5x7[0])); k++) {
      if (font5x7[k].c != s[i]) continue;
      for (r = 0; r < 7; r++) for (c = 0; c < 5; c++)
        if (font5x7[k].r[r] & (0x10 >> c)) fill(f, x0 + (i * 6 + c) * sc, y0 + r * sc, x0 + (i * 6 + c + 1) * sc, y0 + (r + 1) * sc, g);
    }
  }
}

static void draw_button(kfb_t *f, int i, int pressed) {
  int bw = f->sw / NBTN, x0 = i * bw, x1 = (i == NBTN - 1) ? f->sw : x0 + bw;
  uint8_t bg = pressed ? 0x00 : 0xff, fg = pressed ? 0xff : 0x00;
  fill(f, x0, f->bar_y, x1, f->sh, bg);
  fill(f, x0, f->bar_y, x1, f->bar_y + 3, 0x00);              // top rule
  if (i > 0) fill(f, x0, f->bar_y + 16, x0 + 2, f->sh - 16, 0x00);   // separators
  draw_text(f, btn_label[i], (x0 + x1) / 2, f->bar_y + f->barh / 2 + 2, 5, fg);
}

static void draw_bar(kfb_t *f) {
  int i;
  if (f->barh <= 0) return;
  for (i = 0; i < NBTN; i++) draw_button(f, i, 0);
}

struct texture_t {
  int width, height, size, invert;
  uint16_t *b16;
};

static window_provider_t wp;
static kfb_t k;

static int open_touch(kfb_t *f) {
  char dev[32];
  struct input_absinfo ax, ay;
  int i, fd;

  for (i = 0; i < 10; i++) {
    snprintf(dev, sizeof(dev), "/dev/input/event%d", i);
    if ((fd = open(dev, O_RDONLY | O_NONBLOCK)) == -1) continue;
    if (ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), &ax) == 0 && ax.maximum > 0 &&
        ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), &ay) == 0 && ay.maximum > 0) {
      f->xmin = ax.minimum; f->xmax = ax.maximum;
      f->ymin = ay.minimum; f->ymax = ay.maximum;
      debug(DEBUG_INFO, "KINDLE", "touch %s x %d..%d y %d..%d", dev, f->xmin, f->xmax, f->ymin, f->ymax);
      return fd;
    }
    close(fd);
  }
  debug(DEBUG_ERROR, "KINDLE", "no touch device found");
  return -1;
}

static void mark_dirty(kfb_t *f, int x0, int y0, int x1, int y1);

// The power button is a key on one of the input devices. Read it directly: powerd sends no sleep events while
// the Kindle UI is paused.
static int open_power_key(void) {
#ifdef KINDLE_SIM
  return -1;
#else
  unsigned long bits[(KEY_MAX + 8 * sizeof(long)) / (8 * sizeof(long))];
  char dev[32];
  int i, fd;
  for (i = 0; i < 10; i++) {
    snprintf(dev, sizeof(dev), "/dev/input/event%d", i);
    if ((fd = open(dev, O_RDONLY | O_NONBLOCK)) == -1) continue;
    xmemset(bits, 0, sizeof(bits));
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(bits)), bits) >= 0 &&
        (bits[KEY_POWER / (8 * sizeof(long))] >> (KEY_POWER % (8 * sizeof(long)))) & 1) {
      debug(DEBUG_INFO, "KINDLE", "power key on %s", dev);
      return fd;
    }
    close(fd);
  }
  debug(DEBUG_ERROR, "KINDLE", "no input device with a power key");
  return -1;
#endif
}

// The start screen (bootui, run.sh) keeps its loading bar moving until Palm OS draws: tell it to finish
// (bar full, GOOD MORNING.) and wait for it, so the two never draw at the same time.
static void stop_bootui(void) {
  FILE *pf = fopen("/tmp/bootui.pid", "r");
  int pid = 0, i;
  if (!pf) return;
  if (fscanf(pf, "%d", &pid) == 1 && pid > 1 && kill(pid, SIGTERM) == 0)
    for (i = 0; i < 40 && kill(pid, 0) == 0; i++) usleep(50000);
  fclose(pf);
  unlink("/tmp/bootui.pid");
}

static int64_t mono_ms(void) {   // unlike the clock, this does not jump with a time zone or network time
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static window_t *window_create(int encoding, int *width, int *height, int xfactor, int yfactor, int rotate, int fullscreen, int software, char *driver, void *data) {
  kfb_t *f = (kfb_t *)data;
  int s;

  if (!f->fbp) return NULL;
  stop_bootui();
  f->lw = *width;
  f->lh = *height;
  // largest uniform scale that fits above the button bar, in 1/1024 units
  f->bar_y = f->sh - f->barh;
  s = (f->sw * 1024) / f->lw;
  if ((f->bar_y * 1024) / f->lh < s) s = (f->bar_y * 1024) / f->lh;
  if (f->scale > 0 && f->scale * 1024 < s) s = f->scale * 1024;
  f->scale = s;
  f->ox = (f->sw - (f->lw * s) / 1024) / 2;
  f->oy = (f->bar_y - (f->lh * s) / 1024) / 2;
  f->tfd = open_touch(f);
  f->kfd = open_power_key();
  f->first = 1;
  f->used_at = mono_ms();
  debug(DEBUG_INFO, "KINDLE", "screen %dx%d bpp %d stride %d, logical %dx%d scale %d/1024 at %d,%d",
    f->sw, f->sh, f->bpp, f->stride, f->lw, f->lh, f->scale, f->ox, f->oy);

  // clear the whole framebuffer to white (refreshed with the first frame)
  { struct stat st; f->dark = stat("vfs/app_card/PALM/dark", &st) == 0;
    // the level saved from an earlier session is only the starting point: don't override what KOReader set since
    f->light = -1;
    { FILE *lf = fopen("vfs/app_card/PALM/light", "r"); if (lf) { if (fscanf(lf, "%d", &f->light) != 1) f->light = -1; fclose(lf); } } }
  { int y; for (y = 0; y < f->sh; y++) xmemset(f->fbp + (size_t)y * f->stride, (f->inverted != f->dark) ? 0x00 : 0xff, f->stride); }
  draw_bar(f);
  mark_dirty(f, 0, 0, f->sw, f->sh);
  return (window_t *)f;
}

static int window_destroy(window_t *window) {
  kfb_t *f = (kfb_t *)window;
  if (f->tfd > 0) close(f->tfd);
  f->tfd = -1;
  return 0;
}

static int window_render(window_t *window) {
  return 0;
}

#define DOCK_TEX_H 206   // the DIA texture is 320 x (Graffiti 130 + dock 76): it is drawn inverted
#define DOCK_TEX_H_KBD 284   // with the keyboard open: alpha 208 (dia.c KBD_ALPHA_HEIGHT 104) + dock 76

static texture_t *window_create_texture(window_t *window, int width, int height) {
  texture_t *t = xcalloc(1, sizeof(texture_t));
  if (t) {
    t->width = width;
    t->height = height;
    t->size = width * height * 2;
    t->b16 = xcalloc(1, t->size);
    // the Palm DIA (Graffiti + icon strip, 320x224) is dark artwork: draw it inverted, dark-on-light suits e-ink
    t->invert = (width == 320 && (height == DOCK_TEX_H || height == DOCK_TEX_H_KBD));
  }
  return t;
}

static int window_destroy_texture(window_t *window, texture_t *t) {
  if (t) {
    if (t->b16) xfree(t->b16);
    xfree(t);
  }
  return 0;
}

static int window_update_texture_rect(window_t *window, texture_t *t, uint8_t *src, int tx, int ty, int w, int h) {
  uint16_t *s = (uint16_t *)src;
  int i, idx;
  if (t && src) {
    for (i = 0, idx = ty * t->width + tx; i < h; i++, idx += t->width) {
      xmemcpy(&t->b16[idx], &s[idx], w * 2);
    }
  }
  return 0;
}

static int window_update_texture(window_t *window, texture_t *t, uint8_t *raw) {
  if (t && raw) xmemcpy(t->b16, raw, t->size);
  return 0;
}

static inline uint8_t gray565(uint16_t p) {
  uint32_t r = (p >> 11) & 0x1f, g = (p >> 5) & 0x3f, b = p & 0x1f;
  return (uint8_t)((r * 8 * 77 + g * 4 * 150 + b * 8 * 29) >> 8);
}

static void mark_dirty(kfb_t *f, int x0, int y0, int x1, int y1) {
  if (!f->dirty) {
    f->dx0 = x0; f->dy0 = y0; f->dx1 = x1; f->dy1 = y1; f->dirty = 1;
  } else {
    if (x0 < f->dx0) f->dx0 = x0;
    if (y0 < f->dy0) f->dy0 = y0;
    if (x1 > f->dx1) f->dx1 = x1;
    if (y1 > f->dy1) f->dy1 = y1;
  }
}

// ---- When and how the panel is refreshed: the numbers that decide. Change them here (or with -D at build time); what each
// does is written up in docs/DESIGN.md, "Refresh thresholds".
#ifndef REFRESH_OVERLAP_MS
#define REFRESH_OVERLAP_MS 600   // a refresh over one sent less ago than this waits for it to finish (no ghost of the old picture)
#endif
#ifndef BAND_GAP_ROWS
#define BAND_GAP_ROWS 24         // unchanged rows that start a new band: typing is a line at the top and a key at the bottom, not one box
#endif
#ifndef MAX_BANDS
#define MAX_BANDS 6              // most bands in one refresh; the last grows when there are more
#endif
#ifndef BIG_CHANGE_PERCENT
#define BIG_CHANGE_PERCENT 40    // so much of the panel changed (pen up): a new screen, drawn with a flash like a page turn
#endif
#ifndef DU_MAX_DIVISOR
#define DU_MAX_DIVISOR 12        // fast black and white (DU) only below 1/12 of the panel, with the pen down in the keyboard area
#endif
#ifndef GL16_MAX_DIVISOR
#define GL16_MAX_DIVISOR 8       // below 1/8 of the panel text-quality gray (GL16); above, GC16 (any gray to any gray)
#endif
#ifndef FLASH_AFTER_SCREENS
#define FLASH_AFTER_SCREENS 5    // a flash cleans up after this many screens' worth of small refreshes (light mode)
#endif
#ifndef FLASH_AFTER_SCREENS_DARK
#define FLASH_AFTER_SCREENS_DARK 2   // the same in dark mode, which ghosts more
#endif
#ifndef FLASH_QUIET_MS
#define FLASH_QUIET_MS 600       // a flash after a dark-mode switch or a wake-up waits until nothing was drawn for this long
#endif
#ifndef TYPE_WINDOW_MS
#define TYPE_WINDOW_MS 1500      // text that changes within this time of a key counts as typing
#endif
#ifndef TYPE_CLEAN_MS
#define TYPE_CLEAN_MS 700        // typing paused this long: the text, drawn fast while typing, is drawn once more in GL16
#endif

// One refresh on top of another that is still running (e-ink takes about half a second) can leave both
// pictures on the panel, the old one ghosting through the new. A refresh that overlaps one sent less than
// REFRESH_OVERLAP_MS ago waits for that one to finish first. Except a DU on top of a DU while the pen is down (Graffiti ink,
// a key lighting up or going out): black and white only, and waiting there made the line trail the finger.
static int lastX0, lastY0, lastX1, lastY1;
static int64_t lastAt;
static int lastDu;
static int64_t now_ms(void);
static void refresh(kfb_t *f, int y, int x, int w, int h, FBInkConfig *cfg) {
  int full = w == 0 && h == 0, x1 = full ? f->sw : x + w, y1 = full ? f->sh : y + h, x0 = full ? 0 : x, y0 = full ? 0 : y;
  int ink = (f->down || f->tdu) && cfg->wfm_mode == WFM_DU && !cfg->is_flashing;
  if (!(ink && lastDu) && lastAt && now_ms() - lastAt < REFRESH_OVERLAP_MS && x0 < lastX1 && x1 > lastX0 && y0 < lastY1 && y1 > lastY0)
    fbink_wait_for_complete(f->fbfd, LAST_MARKER);
  fbink_refresh(f->fbfd, y, x, w, h, cfg);
  lastX0 = x0; lastY0 = y0; lastX1 = x1; lastY1 = y1; lastAt = now_ms(); lastDu = ink;
}

typedef struct { int x0, y0, x1, y1; } band_t;

// What changed since the last refresh, as horizontal bands of changed rows (a gap of BAND_GAP_ROWS unchanged rows
// starts a new band). Typing changes a key at the bottom and a line at the top: two small bands, not one box over
// the whole screen. Copies the changed pixels into the shadow. Returns the number of bands (0: nothing changed).
static int changed_bands(kfb_t *f, band_t *b) {
  int y, n = 0, gap = 0, x0 = f->dx0, x1 = f->dx1;
  if (x0 < 0) x0 = 0;
  if (x1 > f->sw) x1 = f->sw;
  for (y = f->dy0 < 0 ? 0 : f->dy0; y < f->dy1 && y < f->sh; y++) {
    uint8_t *r = f->fbp + (size_t)y * f->stride, *s = f->shadow + (size_t)y * f->sw;
    int a = x0, z = x1;
    while (a < z && r[a] == s[a]) a++;
    if (a == z) { gap++; continue; }
    while (z > a && r[z - 1] == s[z - 1]) z--;
    xmemcpy(s + a, r + a, z - a);
    if (n == 0 || gap >= BAND_GAP_ROWS) {
      if (n == MAX_BANDS) n--;   // too many: the last one grows
      else { b[n].x0 = a; b[n].x1 = z; b[n].y0 = y; }
      n++;
    }
    if (a < b[n - 1].x0) b[n - 1].x0 = a;
    if (z > b[n - 1].x1) b[n - 1].x1 = z;
    b[n - 1].y1 = y + 1;
    gap = 0;
  }
  return n;
}

static void flush(kfb_t *f) {
  band_t b[MAX_BANDS];
  int n = 1, i;
  long area = 0, screen = (long)f->sw * f->sh;
  if (!f->dirty) return;
  if (f->bpp == 8 && !f->shadow) {   // the first time: from now on only real changes go to the panel
    f->shadow = xcalloc(1, (size_t)f->sw * f->sh);
    if (f->shadow) { int y; for (y = 0; y < f->sh; y++) xmemcpy(f->shadow + (size_t)y * f->sw, f->fbp + (size_t)y * f->stride, f->sw); }
    b[0].x0 = f->dx0; b[0].y0 = f->dy0; b[0].x1 = f->dx1; b[0].y1 = f->dy1;
  } else if (f->shadow) {
    n = changed_bands(f, b);
    if (n == 0) { f->dirty = 0; return; }   // redrawn the same: the panel needn't move
  } else {
    b[0].x0 = f->dx0; b[0].y0 = f->dy0; b[0].x1 = f->dx1; b[0].y1 = f->dy1;
  }
  f->dx0 = b[0].x0; f->dy0 = b[0].y0; f->dx1 = b[0].x1; f->dy1 = b[0].y1;
  for (i = 0; i < n; i++) {
    area += (long)(b[i].x1 - b[i].x0) * (b[i].y1 - b[i].y0);
    if (b[i].x0 < f->dx0) f->dx0 = b[i].x0;
    if (b[i].x1 > f->dx1) f->dx1 = b[i].x1;
    if (b[i].y1 > f->dy1) f->dy1 = b[i].y1;
  }
  // dark mode ghosts more on e-ink: flash more often. Fast mode (animation): black and white A2, never flash.
  // DU (fast, black and white) only for small updates while the pen is down, such as Graffiti ink and pressed
  // keys: a whole new screen drawn in DU leaves gray ghosts of the old one. Against ghosting: a big change (a new
  // screen, a page of a list, another app: over 40 % of the panel really changed) is drawn with a flash, the way
  // the Kindle turns pages; everything else in GC16 (any gray to any gray, the mode that leaves least behind).
  // A periodic flash comes after about five screens' worth of small changes (two in dark mode), so typing a
  // sentence or a sync counting up doesn't flash the panel.
  {
    int big = !f->fast && !f->down && area > screen * BIG_CHANGE_PERCENT / 100;
    // a small change with the pen up (a status line counting, a clock, a sync message) in GL16, made for text
    // on white: no flashing of the line each time; the periodic flash cleans up what it leaves
    // DU only inside the keyboard / Graffiti area (a pressed key, ink): the letter that appears in a field while a
    // key is down, and the moving cursor, go in GL16, which leaves no bars behind
    int inDia = f->diatop > 0 && f->dy0 >= f->diatop;
    f->cfg.wfm_mode = f->fast ? WFM_A2 : (f->down && inDia && area < screen / DU_MAX_DIVISOR) ? WFM_DU : area < screen / GL16_MAX_DIVISOR ? WFM_GL16 : WFM_GC16;
    if (f->cfg.wfm_mode == WFM_DU) {
      if (!f->du) { f->ux0 = f->dx0; f->uy0 = f->dy0; f->ux1 = f->dx1; f->uy1 = f->dy1; f->du = 1; }
      else { if (f->dx0 < f->ux0) f->ux0 = f->dx0; if (f->dy0 < f->uy0) f->uy0 = f->dy0; if (f->dx1 > f->ux1) f->ux1 = f->dx1; if (f->dy1 > f->uy1) f->uy1 = f->dy1; }
    }
    if (!f->fast && f->cfg.wfm_mode != WFM_DU) f->acc += area;
    f->cfg.is_flashing = !f->fast && (f->first || big || f->acc > screen * (f->dark ? FLASH_AFTER_SCREENS_DARK : FLASH_AFTER_SCREENS));
    if (f->cfg.is_flashing) f->acc = 0;
    if (f->fast) f->nframes++;
    if (f->first) {
      // first frame: full-screen flash so nothing from the previous app is left
      refresh(f, 0, 0, 0, 0, &f->cfg);
    } else if (f->cfg.is_flashing) {   // one flash over everything that changed
      refresh(f, f->dy0, f->dx0, f->dx1 - f->dx0, f->dy1 - f->dy0, &f->cfg);
    } else {
      for (i = 0; i < n; i++) {
        FBInkConfig bc = f->cfg;
        long ba = (long)(b[i].x1 - b[i].x0) * (b[i].y1 - b[i].y0);
        int bdia = f->diatop > 0 && b[i].y0 >= f->diatop;
        if (bdia && f->down) f->dia_at = now_ms();
        // Typing: the letter that appears in the field is drawn in DU at once (no wait for the refresh before it, which is what made
        // fast typing lag); once typing pauses it is drawn again in GL16 (the main loop). The text looks a little grayer meanwhile.
        if (!f->typeslow && !f->fast && f->diatop > 0 && !bdia && b[i].y1 <= f->diatop && ba < screen / DU_MAX_DIVISOR &&
            (f->down || (f->dia_at && now_ms() - f->dia_at < TYPE_WINDOW_MS))) {
          bc.wfm_mode = WFM_DU;
          if (!f->tdu) { f->tx0 = b[i].x0; f->ty0 = b[i].y0; f->tx1 = b[i].x1; f->ty1 = b[i].y1; f->tdu = 1; }
          else { if (b[i].x0 < f->tx0) f->tx0 = b[i].x0; if (b[i].y0 < f->ty0) f->ty0 = b[i].y0; if (b[i].x1 > f->tx1) f->tx1 = b[i].x1; if (b[i].y1 > f->ty1) f->ty1 = b[i].y1; }
          f->tclean_at = now_ms() + TYPE_CLEAN_MS;
        }
        refresh(f, b[i].y0, b[i].x0, b[i].x1 - b[i].x0, b[i].y1 - b[i].y0, &bc);
      }
    }
  }
  // a pressed key drawn in DU and now redrawn in full quality needs no second pass: it would only make the panel
  // refresh the same place again, and wait for the refresh just sent before it can start
  if (f->du && !f->down && f->cfg.wfm_mode != WFM_DU)
    for (i = 0; i < n; i++) {
      band_t *r = f->cfg.is_flashing ? &(band_t){ f->dx0, f->dy0, f->dx1, f->dy1 } : &b[i];
      if (r->x0 <= f->ux0 && r->y0 <= f->uy0 && r->x1 >= f->ux1 && r->y1 >= f->uy1) { f->du = 0; break; }
    }
  f->dirty = 0;
  f->first = 0;
}

// The dock (bottom of the DIA strip) at the Kindle's own pixel size: where the scaled-up strip shows the
// plain dock (the same 16-level picture dia.c draws), take the sharp pixel from dock_hi.h instead. Light bar,
// pressed buttons and anything else drawn on top differ from the plain dock and stay as they are.
#include "dock_img.h"
#include "dock_hi.h"
static inline int nib(const unsigned char *img, int i) { return (i & 1) ? (img[i >> 1] & 0x0f) : (img[i >> 1] >> 4); }
static inline uint8_t dockRef(int level) {   // the gray dia.c leaves in the texture for a dock level (drawn inverted)
  int c = 255 - (level * 255) / 15;
  return gray565((uint16_t)(((c >> 3) << 11) | ((c >> 2) << 5) | (c >> 3)));
}

// the sharp pixel for a pixel of the strip, -1: none. Each button or cell has an active picture too: one probe
// pixel of its region (light when plain, black when active) says which of the two the strip holds.
static int dock_sharp(const uint16_t *strip, int tc, int dockRow, uint8_t g, int full, int hi_i) {
  int r, on = 0, i = dockRow * DOCK_W + tc;
  for (r = 0; r < DOCK_REGIONS; r++) {
    const short *q = dock_region[r];
    if (tc >= q[0] && tc < q[0] + q[2] && dockRow >= q[1] && dockRow < q[1] + q[3]) {
      on = gray565(strip[q[5] * DOCK_W + q[4]]) > 127;   // the strip is kept inverted
      break;
    }
  }
  // shown and hidden differ only in the chevron, where their grays can coincide: one pixel there says which it is
  static int chev[2] = { -1, -1 };
  const unsigned char *sh = full ? dock_shown : dock_shown_c, *hd = full ? dock_hidden : dock_hidden_c;
  if (chev[full] < 0) {
    int k, best = -1;
    for (k = 0; k < DOCK_W * DOCK_ROW; k++) if (abs(nib(sh, k) - nib(hd, k)) > best) { best = abs(nib(sh, k) - nib(hd, k)); chev[full] = k; }
  }
  int hidden = gray565(strip[chev[full]]) == dockRef(nib(hd, chev[full]));
  // Seen on a Kindle (framebuffer read while it showed): with the keyboard open the dock rows of the strip were wrong all over,
  // so the dock came out black with a few light patches, for as long as the strip stayed (Home's full redraw cured it). When the
  // probe pixel is neither of the two docks dia.c draws, the strip's dock part can't be trusted: show the plain dock from
  // the sharp picture instead (without the marks of the open app until the strip is right again), and say so once.
  {
    int raw = gray565(strip[chev[full]]);
    if (raw >= 200 && raw != dockRef(nib(hd, chev[full])) && raw != dockRef(nib(sh, chev[full]))) {   // white where a dock has its ink
      static int said;
      if (!said) { said = 1; debug(DEBUG_ERROR, "KINDLE", "dock rows of the strip are not a dock (probe %d, shown %d, hidden %d): drawn from the picture",
                                   raw, dockRef(nib(sh, chev[full])), dockRef(nib(hd, chev[full]))); }
      return nib(full ? dock_hi_shown : dock_hi_shown_c, hi_i);
    }
  }
  const unsigned char *lo = hidden ? (full ? (on ? dock_on_hidden : dock_hidden) : (on ? dock_on_hidden_c : dock_hidden_c))
                                   : (full ? (on ? dock_on_shown : dock_shown) : (on ? dock_on_shown_c : dock_shown_c));
  const unsigned char *hi = hidden ? (full ? (on ? dock_hi_on_hidden : dock_hi_hidden) : (on ? dock_hi_on_hidden_c : dock_hi_hidden_c))
                                   : (full ? (on ? dock_hi_on_shown : dock_hi_shown) : (on ? dock_hi_on_shown_c : dock_hi_shown_c));
  // The keyboard is open: its cell holds the touchpad (art from gen.py, only that cell). A probe pixel where the keyboard's
  // and the touchpad's pictures differ most says which of the two the strip holds.
  if (!hidden && tc >= DOCK_PAD_X && tc < DOCK_PAD_X + DOCK_PAD_W && dockRow >= DOCK_PAD_Y && dockRow < DOCK_PAD_Y + DOCK_PAD_H) {
    const unsigned char *plo = full ? (on ? dock_on_pad : dock_pad) : (on ? dock_on_pad_c : dock_pad_c);
    const unsigned char *phi = full ? (on ? dock_hi_on_pad : dock_hi_pad) : (on ? dock_hi_on_pad_c : dock_hi_pad_c);
    static int probe[2][2] = { { -1, -1 }, { -1, -1 } };
    int *pr = &probe[full ? 1 : 0][on ? 1 : 0];
    if (*pr < 0) {
      int k, best = -1;
      for (k = 0; k < DOCK_PAD_W * DOCK_PAD_H; k++) {
        int kx = DOCK_PAD_X + k % DOCK_PAD_W, ky = DOCK_PAD_Y + k / DOCK_PAD_W, d = abs(nib(lo, ky * DOCK_W + kx) - nib(plo, k));
        if (d > best) { best = d; *pr = k; }
      }
    }
    int pk = *pr;
    if (gray565(strip[(DOCK_PAD_Y + pk / DOCK_PAD_W) * DOCK_W + DOCK_PAD_X + pk % DOCK_PAD_W]) == dockRef(nib(plo, pk))) {
      int hw = full ? DOCK_HI_W : DOCK_HI_CW, hx = hi_i % hw, hy = hi_i / hw;
      int bx = full ? DOCK_HI_PAD_X : DOCK_HI_PAD_c_X, by = full ? DOCK_HI_PAD_Y : DOCK_HI_PAD_c_Y;
      int bw = full ? DOCK_HI_PAD_W : DOCK_HI_PAD_c_W, bh = full ? DOCK_HI_PAD_H : DOCK_HI_PAD_c_H;
      if (hx >= bx && hx < bx + bw && hy >= by && hy < by + bh)
        return g == dockRef(nib(plo, (dockRow - DOCK_PAD_Y) * DOCK_PAD_W + (tc - DOCK_PAD_X))) ? nib(phi, (hy - by) * bw + (hx - bx)) : -1;
      return -1;
    }
  }
  return g == dockRef(nib(lo, i)) ? nib(hi, hi_i) : -1;
}

static int window_draw_texture_rect(window_t *window, texture_t *t, int tx, int ty, int w, int h, int x, int y) {
  kfb_t *f = (kfb_t *)window;
  int S, px0, px1, py0, py1, px, py, lx, ly, n;
  static uint8_t grow[4096];
  static int lxmap[4096];
  uint8_t *row;

  if (!t || !f->fbp) return -1;
  if (x < 0) { tx -= x; w += x; x = 0; }
  if (y < 0) { ty -= y; h += y; y = 0; }
  if (x + w > f->lw) w = f->lw - x;
  if (y + h > f->lh) h = f->lh - y;
  if (w <= 0 || h <= 0) return -1;
  S = f->scale;

  px0 = f->ox + (x * S) / 1024;
  px1 = f->ox + ((x + w) * S) / 1024;
  py0 = f->oy + (y * S) / 1024;
  py1 = f->oy + ((y + h) * S) / 1024;
  n = px1 - px0;
  if (n > 4096) n = 4096;
  for (px = 0; px < n; px++) {
    lx = ((px0 + px - f->ox) * 1024) / S;
    if (lx < x) lx = x; else if (lx >= x + w) lx = x + w - 1;
    lxmap[px] = lx - x;
  }

  if (t->invert) { int top = f->oy + ((y - ty) * S) / 1024; if (top > 0) f->diatop = top; }   // where the DIA starts
  int sx0 = f->sw, sx1 = 0;   // columns written by stretched keyboard rows
  int full = 1;
  if (t->invert) { struct stat st; full = stat("vfs/app_card/PALM/dockfull", &st) == 0; }
  for (py = py0; py < py1; py++) {
    ly = ((py - f->oy) * 1024) / S;
    if (ly < y) ly = y; else if (ly >= y + h) ly = y + h - 1;
    uint16_t *src = &t->b16[(ty + ly - y) * t->width + tx];
    row = f->fbp + (size_t)py * f->stride;
    // the dock and the keyboard or panel (a tall strip) span the whole panel width: their rows are stretched from
    // the strip's 320 columns to the screen's (dia.c maps taps there back the same way). Where the dock is
    // unchanged, the sharp pixels of dock_hi.h take its place (drawn for a 1072 px panel).
    // (compact dock, the default: only the keyboard and panel are stretched, the dock keeps its own width)
    if (t->invert && t->width == DOCK_W && f->bpp == 8 && t->height >= DOCK_H &&
        ((full && ty + ly - y >= t->height - DOCK_H) || (t->height == DOCK_TEX_H_KBD && ty + ly - y < t->height - DOCK_H))) {
      int tr = ty + ly - y, top = t->height - DOCK_H, dockRow = -1, hy = -1;
      uint16_t *trow = &t->b16[tr * t->width];
      int c, c0 = (tx * f->sw) / DOCK_W, c1 = ((tx + w) * f->sw + DOCK_W - 1) / DOCK_W;
      if (c1 > f->sw) c1 = f->sw;
      if (tr >= top && abs(f->sw - DOCK_HI_W) <= 8) {
        dockRow = tr - top;
        hy = py - f->oy - (((y - ty) + top) * S) / 1024;
        if (hy < 0 || hy >= DOCK_HI_H) dockRow = -1;
      }
      for (c = c0; c < c1; c++) {
        int tc = (c * DOCK_W) / f->sw, hi = -1;
        uint8_t g = gray565(trow[tc]);
        if (dockRow >= 0 && c < DOCK_HI_W) {
          hi = dock_sharp(t->b16 + (size_t)top * t->width, tc, dockRow, g, 1, hy * DOCK_HI_W + c);
        }
        g = hi >= 0 ? (uint8_t)(hi * 17) : (uint8_t)(255 - g);
        if (f->dark) g = 255 - g;
        if (f->inverted) g = 255 - g;
        row[c] = g;
      }
      if (c0 < sx0) sx0 = c0;
      if (c1 > sx1) sx1 = c1;
      continue;
    }
    int dockRow = -1, hy = -1;
    // the sharp art is drawn for one scale (a 1072 px panel): on others the scaled-up strip stays as it is
    if (!full && t->invert && t->width == DOCK_W && t->height >= DOCK_H && f->bpp == 8 && abs((DOCK_W * S) / 1024 - DOCK_HI_CW) <= 8) {
      int tr = ty + ly - y, top = t->height - DOCK_H;
      if (tr >= top) {
        dockRow = tr - top;
        hy = py - f->oy - (((y - ty) + top) * S) / 1024;
        if (hy < 0 || hy >= DOCK_HI_H) dockRow = -1;
      }
    }
    for (px = 0; px < n; px++) {
      uint8_t g = gray565(src[lxmap[px]]);
      if (dockRow >= 0) {
        int tc = tx + lxmap[px], hx = px0 + px - f->ox - ((x - tx) * S) / 1024;
        if (tc >= 0 && tc < DOCK_W && hx >= 0 && hx < DOCK_HI_CW) {
          int hi = dock_sharp(t->b16 + (size_t)(t->height - DOCK_H) * t->width, tc, dockRow, g, 0, hy * DOCK_HI_CW + hx);
          if (hi >= 0) {
            g = (uint8_t)(hi * 17);
            if (f->dark) g = 255 - g;
            if (f->inverted) g = 255 - g;
            row[px0 + px] = g;
            continue;
          }
        }
      }
      if (t->invert) g = 255 - g;
      if (f->dark) g = 255 - g;
      if (f->inverted) g = 255 - g;
      switch (f->bpp) {
        case 8:  row[px0 + px] = g; break;
        case 16: ((uint16_t *)row)[px0 + px] = src[lxmap[px]]; break;
        case 32: ((uint32_t *)row)[px0 + px] = 0xff000000u | (g << 16) | (g << 8) | g; break;
      }
    }
    // the DIA is narrower than the screen: continue its edge colors to the screen edges, so the
    // Graffiti area and the dock strip span the full width
    if (t->invert && f->bpp == 8 && n > 0) {
      if (tx == 0 && px0 > 0) xmemset(row, row[px0], px0);
      if (tx + w == t->width && px0 + n < f->sw) xmemset(row + px0 + n, row[px0 + n - 1], f->sw - px0 - n);
    }
  }
  (void)grow;
  if (t->invert && f->bpp == 8) {
    if (tx == 0) px0 = 0;
    if (tx + w == t->width) px1 = f->sw;
  }
  if (sx1 > sx0) { if (sx0 < px0) px0 = sx0; if (sx1 > px1) px1 = sx1; }
  mark_dirty(f, px0, py0, px1, py1);
  return 0;
}

static int window_draw_texture(window_t *window, texture_t *t, int x, int y) {
  return t ? window_draw_texture_rect(window, t, 0, 0, t->width, t->height, x, y) : -1;
}

static void map_touch(kfb_t *f, int rx, int ry) {
  int px = (int)((int64_t)(rx - f->xmin) * f->sw / (f->xmax - f->xmin + 1));
  int py = (int)((int64_t)(ry - f->ymin) * f->sh / (f->ymax - f->ymin + 1));
  int lx = ((px - f->ox) * 1024) / f->scale, ly = ((py - f->oy) * 1024) / f->scale;
  f->ppx = px;
  f->ppy = py;
  if (lx < 0) lx = 0; else if (lx >= f->lw) lx = f->lw - 1;
  if (ly < 0) ly = 0; else if (ly >= f->lh) ly = f->lh - 1;
  f->x = lx;
  f->y = ly;
}

// returns a window event or 0 after waiting up to 'us' microseconds
static int input_event(kfb_t *f, int us, int *arg1, int *arg2) {
  struct input_event ev;
  struct timeval tv;
  fd_set fds;
  int newdown, r;
  static int rx = 0, ry = 0;

  if (f->tfd < 0) {
    tv.tv_sec = us / 1000000; tv.tv_usec = us % 1000000; select(0, NULL, NULL, NULL, &tv);
    return 0;
  }

  for (;;) {
    r = read(f->tfd, &ev, sizeof(ev));
    if (r != sizeof(ev)) {
      FD_ZERO(&fds);
      FD_SET(f->tfd, &fds);
      tv.tv_sec = us / 1000000;
      tv.tv_usec = us % 1000000;
      if (select(f->tfd + 1, &fds, NULL, NULL, &tv) <= 0) return 0;
      us = 0;
      continue;
    }
    switch (ev.type) {
      case EV_ABS:
        switch (ev.code) {
          case ABS_MT_POSITION_X: case ABS_X: rx = ev.value; f->moved = 1; break;
          case ABS_MT_POSITION_Y: case ABS_Y: ry = ev.value; f->moved = 1; break;
          case ABS_MT_TRACKING_ID: f->pending_down = ev.value >= 0; f->touch_changed = 1; break;
        }
        break;
      case EV_KEY:
        if (ev.code == BTN_TOUCH) { f->pending_down = ev.value ? 1 : 0; f->touch_changed = 1; }
        break;
      case EV_SYN:
        if (ev.code != SYN_REPORT) break;
        if (f->moved) map_touch(f, rx, ry);
        newdown = f->touch_changed ? f->pending_down : f->down;
        *arg1 = f->x;
        *arg2 = f->y;
        if (newdown != f->down) {
          f->down = newdown;
          f->moved = f->touch_changed = 0;
          return newdown ? WINDOW_BUTTONDOWN : WINDOW_BUTTONUP;
        }
        if (f->moved && f->down) {
          f->moved = f->touch_changed = 0;
          return WINDOW_MOTION;
        }
        f->moved = f->touch_changed = 0;
        break;
    }
  }
}

static int64_t now_ms(void) { struct timeval tv; gettimeofday(&tv, NULL); return (int64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000; }

static int window_event2(window_t *window, int wait, int *arg1, int *arg2) {
  kfb_t *f = (kfb_t *)window;
  int ev, i;
  char c;

  if (now_ms() >= f->dark_check) {   // dark mode switched in Home: invert what is on screen now, then flash
    struct stat st;
    int dark = stat("vfs/app_card/PALM/dark", &st) == 0;
    int fast = stat("vfs/app_card/PALM/fast", &st) == 0;
    f->dark_check = now_ms() + (fast ? 100 : 300);
    {
      FILE *af = fopen("vfs/app_card/PALM/autolock", "r");
      int m = 0;
      if (af) { if (fscanf(af, "%d", &m) != 1 || m < 0) m = 0; fclose(af); }
      f->autolock = m;
    }
    if (f->locked && stat("vfs/app_card/PALM/wake", &st) == 0) {
      // touch wake: the lock screen was swiped up while locked. Wake powerd, light back on; no hard key 8,
      // the Lock app leaves by itself.
      unlink("vfs/app_card/PALM/wake");
      f->locked = 0;
      f->used_at = mono_ms();
      if (system("(lipc-set-prop com.lab126.powerd wakeUp 1; lipc-set-prop com.lab126.deviced enable_touch 1; "
                 "[ -s /tmp/pumpkin_light ] && lipc-set-prop com.lab126.powerd flIntensity $(cat /tmp/pumpkin_light)) >/dev/null 2>&1 &") != 0)
        debug(DEBUG_ERROR, "KINDLE", "could not run lipc-set-prop");
      debug(DEBUG_INFO, "KINDLE", "woken by touch");
    }
    if (fast != f->fast) {
      f->fast = fast;
      f->nframes = 0;
      f->fps_t = now_ms();
      if (!fast) f->flash_at = now_ms() + 300;   // back to normal: one clean flash against A2 ghosting
      debug(DEBUG_INFO, "KINDLE", "fast mode %s", fast ? "on" : "off");
    }
    if (fast && now_ms() >= f->fps_t + 1000) {   // screen updates per second, for the Intro app to show
      FILE *ff = fopen("vfs/app_card/PALM/fps_now", "w");
      if (ff) { fprintf(ff, "%d\n", f->nframes); fclose(ff); }
      debug(DEBUG_INFO, "KINDLE", "fast mode: %d refreshes/s", f->nframes);
      f->nframes = 0;
      f->fps_t = now_ms();
    }
    {
      // Home's Brightness writes the level (0..24) here; set the front light through powerd when it changes.
      // The file is a few bytes: read it rather than trust mtime, which has one-second steps.
      FILE *lf = fopen("vfs/app_card/PALM/light", "r");
      int level = -1;
      char cmd[96];
      if (lf) { if (fscanf(lf, "%d", &level) != 1) level = -1; fclose(lf); }
      if (level >= 0 && level <= 24 && level != f->light) {
        f->light = level;
        snprintf(cmd, sizeof(cmd), "lipc-set-prop com.lab126.powerd flIntensity %d >/dev/null 2>&1 &", level);
        if (system(cmd) != 0) debug(DEBUG_ERROR, "KINDLE", "could not run lipc-set-prop");
        debug(DEBUG_INFO, "KINDLE", "front light %d", level);
      }
    }
    {
      // Settings > Power: after a pause the front light goes down (only when it is above a level, so a low light stays) and comes
      // back at the first touch. The level to go back to is f->light; /tmp/pumpkin_dimsave tells the lock code about it.
      FILE *pf = fopen("vfs/app_card/PALM/powermode", "r");
      char mode[16] = "";
      int after = 0, above = 0;
      if (pf) { if (fscanf(pf, "%15s", mode) != 1) mode[0] = 0; fclose(pf); }
      if (pf && !strcmp(mode, "balanced")) { after = 30; above = 15; }   // no file: Normal, nothing changes until a mode is chosen
      else if (!strcmp(mode, "saver") || !strcmp(mode, "max")) { after = 15; above = 8; }
      if (f->dimmed && (f->locked || after == 0 || f->down || mono_ms() - f->used_at < after * 1000LL)) {
        char cmd[128];
        if (!f->locked) {
          snprintf(cmd, sizeof(cmd), "lipc-set-prop com.lab126.powerd flIntensity %d >/dev/null 2>&1; rm -f /tmp/pumpkin_dimsave &", f->light);
          if (system(cmd) != 0) debug(DEBUG_ERROR, "KINDLE", "could not run lipc-set-prop");
          debug(DEBUG_INFO, "KINDLE", "front light back to %d", f->light);
        }
        f->dimmed = 0;
      } else if (!f->dimmed && after > 0 && !f->locked && !f->fast && !f->down && f->light >= above &&
                 mono_ms() - f->used_at >= after * 1000LL) {
        char cmd[160];
        int to = f->light / 3 > 1 ? f->light / 3 : 1;
        snprintf(cmd, sizeof(cmd), "echo %d > /tmp/pumpkin_dimsave; lipc-set-prop com.lab126.powerd flIntensity %d >/dev/null 2>&1 &", f->light, to);
        if (system(cmd) != 0) debug(DEBUG_ERROR, "KINDLE", "could not run lipc-set-prop");
        f->dimmed = 1;
        debug(DEBUG_INFO, "KINDLE", "idle: front light %d -> %d", f->light, to);
      }
      if (f->dimmed && f->light < 0) f->dimmed = 0;
    }
    if (dark != f->dark && f->fbp && f->bpp == 8) {
      int x, y;
      for (y = 0; y < f->sh; y++) {
        uint8_t *row = f->fbp + (size_t)y * f->stride;
        for (x = 0; x < f->sw; x++) row[x] = 255 - row[x];
        if (f->shadow) xmemcpy(f->shadow + (size_t)y * f->sw, row, f->sw);   // the flash below sends it all
      }
      f->dark = dark;
      f->flash_at = now_ms() + FLASH_QUIET_MS;
      debug(DEBUG_INFO, "KINDLE", "dark mode %s", dark ? "on" : "off");
    }
  }
  if (f->flash_at && f->dirty) f->flash_at = now_ms() + FLASH_QUIET_MS;   // still drawing: flash once it has been quiet
  flush(f);

  if (f->du && !f->down && !f->dirty) {   // pen up: the DU area once more in full quality, against ghosting
    FBInkConfig cfg = f->cfg;
    cfg.wfm_mode = WFM_AUTO;
    cfg.is_flashing = false;
    refresh(f, f->uy0, f->ux0, f->ux1 - f->ux0, f->uy1 - f->uy0, &cfg);
    f->du = 0;
  }
  if (f->tdu && !f->down && !f->dirty && now_ms() >= f->tclean_at) {   // typing paused: the text once more, in text quality
    FBInkConfig cfg = f->cfg;
    cfg.wfm_mode = WFM_GL16;
    cfg.is_flashing = false;
    refresh(f, f->ty0, f->tx0, f->tx1 - f->tx0, f->ty1 - f->ty0, &cfg);
    f->tdu = 0;
  }
  if (now_ms() >= f->type_check) {   // the switch back to the old way of drawing typed text
    struct stat st;
    f->type_check = now_ms() + 1000;
    f->typeslow = stat("vfs/app_card/PALM/typeslow", &st) == 0;
  }
  if (f->flash_at && now_ms() >= f->flash_at) {
    // the lock screen (or the app after waking) is drawn: one full flash, so e-ink shows it without ghosting
    FBInkConfig cfg = f->cfg;
    cfg.is_flashing = true;
    refresh(f, 0, 0, 0, 0, &cfg);
    f->flash_at = 0;
  }

  // power: 'P' (power key) toggles; 'L' / 'U' (powerd going to sleep / waking) set the state. The Palm side
  // shows the lock screen on hard key 7 and leaves it on hard key 8 (SysHandleEvent, apps/Lock).
  c = 0;
  if (!f->pend_key && f->kfd >= 0) {
    struct input_event ie;
    while (read(f->kfd, &ie, sizeof(ie)) == sizeof(ie)) {
      if (ie.type == EV_KEY && ie.code == KEY_POWER && ie.value == 1) c = 'P';
    }
  }
  if (!c && !f->pend_key && f->pfd >= 0 && read(f->pfd, &c, 1) != 1) c = 0;
  // auto standby (System > Settings, "Lock after"): as if the power button were pressed
  if (!c && !f->locked && !f->fast && !f->down && f->autolock > 0 && mono_ms() - f->used_at >= f->autolock * 60000LL) {
    struct stat st;
    f->used_at = mono_ms();   // once per period, whatever powerd makes of it
    if (stat("vfs/app_card/PALM/Alarm/ringing", &st) != 0) {
      debug(DEBUG_INFO, "KINDLE", "idle for %d min: locking", f->autolock);
      if (system("lipc-set-prop com.lab126.powerd powerButton 1 >/dev/null 2>&1 &") != 0)
        debug(DEBUG_ERROR, "KINDLE", "could not run lipc-set-prop");
    }
  }
  if (c == 'P' || c == 'L' || c == 'U') {
    f->used_at = mono_ms();
    int lock = c == 'P' ? !f->locked : c == 'L';
    debug(DEBUG_INFO, "KINDLE", "power event %c: %s", c, lock ? "lock" : "unlock");
    if (lock != f->locked) {
      f->locked = lock;
      // The power key also starts powerd's own sleep, which switches the touchscreen off; with the Kindle UI
      // paused nothing switches it back on. On unlock, wake powerd and turn touch on again.
      // The front light goes off while locked (the clock is readable without it) and comes back at its level.
      if (!lock && system("(lipc-set-prop com.lab126.powerd wakeUp 1; lipc-set-prop com.lab126.deviced enable_touch 1; "
                          "[ -s /tmp/pumpkin_light ] && lipc-set-prop com.lab126.powerd flIntensity $(cat /tmp/pumpkin_light)) >/dev/null 2>&1 &") != 0)
        debug(DEBUG_ERROR, "KINDLE", "could not run lipc-set-prop");
      if (lock && system("(if [ -e /tmp/pumpkin_dimsave ]; then mv /tmp/pumpkin_dimsave /tmp/pumpkin_light; else lipc-get-prop com.lab126.powerd flIntensity > /tmp/pumpkin_light; fi; "
                         "lipc-set-prop com.lab126.powerd flIntensity 0; "
                         // touch wake (Home menu): powerd switched touch off for its sleep; switch it on again
                         "if [ -e vfs/app_card/PALM/touchwake ]; then sleep 1; lipc-set-prop com.lab126.deviced enable_touch 1; "
                         "sleep 2; lipc-set-prop com.lab126.deviced enable_touch 1; fi) >/dev/null 2>&1 &") != 0)
        debug(DEBUG_ERROR, "KINDLE", "could not run lipc-set-prop");
      f->flash_at = now_ms() + 1200;
      *arg1 = lock ? WINDOW_KEY_F7 : WINDOW_KEY_F8;
      *arg2 = 0;
      f->pend_key = *arg1;
      return WINDOW_KEYDOWN;
    }
  }

  if (f->pend_key) {   // key up after a bar button press
    *arg1 = f->pend_key;
    *arg2 = 0;
    f->pend_key = 0;
    return WINDOW_KEYUP;
  }

  // PumpkinOS expects a motion to the press position before the button down
  if (f->pending_down == 2) {
    f->pending_down = 1;
    *arg1 = 1;
    *arg2 = 0;
    return WINDOW_BUTTONDOWN;
  }

  // PumpkinOS gives the wait in milliseconds; input_event takes microseconds. Waiting only microseconds
  // made this a busy loop that, in an optimized build, left the app thread no time to handle touches.
  ev = input_event(f, wait * 1000, arg1, arg2);
  if (ev > 0 || f->down) f->used_at = mono_ms();
  if (ev == WINDOW_BUTTONDOWN || ev == WINDOW_BUTTONUP)
    debug(DEBUG_INFO, "KINDLE", "touch %s phys %d,%d logical %d,%d", ev == WINDOW_BUTTONDOWN ? "down" : "up", f->ppx, f->ppy, *arg1, *arg2);

  if (ev == WINDOW_BUTTONDOWN && f->barh > 0 && f->ppy >= f->bar_y) {
    f->press_in_bar = 1;
    f->pressed_btn = f->ppx / (f->sw / NBTN);
    if (f->pressed_btn >= NBTN) f->pressed_btn = NBTN - 1;
    draw_button(f, f->pressed_btn, 1);
    mark_dirty(f, 0, f->bar_y, f->sw, f->sh);
    flush(f);
    return 0;
  }
  if (f->press_in_bar) {
    if (ev == WINDOW_BUTTONUP) {
      f->press_in_bar = 0;
      i = f->pressed_btn;
      draw_button(f, i, 0);
      mark_dirty(f, 0, f->bar_y, f->sw, f->sh);
      flush(f);
      *arg1 = btn_key[i];
      *arg2 = 0;
      f->pend_key = btn_key[i];
      return WINDOW_KEYDOWN;
    }
    return 0;
  }

  switch (ev) {
    case WINDOW_BUTTONDOWN:
      f->pending_down = 2;
      return WINDOW_MOTION;
    case WINDOW_BUTTONUP:
      *arg1 = 1;
      *arg2 = 0;
      break;
  }
  return ev;
}

static void window_status(window_t *window, int *x, int *y, int *buttons) {
  kfb_t *f = (kfb_t *)window;
  *x = f->x;
  *y = f->y;
  *buttons = f->down ? 1 : 0;
}

static int libkindle_setup(int pe) {
  script_int_t s, b;
  if (script_get_integer(pe, 0, &s) == 0 && script_get_integer(pe, 1, &b) == 0) {
    k.scale = s;
    k.barh = b;
    return 0;
  }
  return -1;
}

int libkindle_init(int pe, script_ref_t obj) {
  FBInkState st;

  xmemset(&wp, 0, sizeof(wp));
  xmemset(&k, 0, sizeof(k));
  k.tfd = -1;
  { char *fn = getenv("KINDLE_POWER_FIFO"); k.pfd = fn ? open(fn, O_RDONLY | O_NONBLOCK) : -1; }
  k.cfg.is_quiet = true;

  if ((k.fbfd = fbink_open()) < 0 || fbink_init(k.fbfd, &k.cfg) < 0) {
    debug(DEBUG_ERROR, "KINDLE", "FBInk init failed");
    return -1;
  }
  fbink_get_state(&k.cfg, &st);
  k.fbp = fbink_get_fb_pointer(k.fbfd, &k.fblen);
  k.sw = st.screen_width;
  k.sh = st.screen_height;
  k.bpp = st.bpp;
  k.stride = st.scanline_stride;
  k.inverted = st.inverted_grayscale;
  debug(DEBUG_INFO, "KINDLE", "FBInk: %s (%s) %ux%u bpp %u stride %u mtk %d", st.device_name, st.device_codename,
    st.screen_width, st.screen_height, st.bpp, st.scanline_stride, st.is_mtk);

  wp.create = window_create;
  wp.destroy = window_destroy;
  wp.render = window_render;
  wp.create_texture = window_create_texture;
  wp.destroy_texture = window_destroy_texture;
  wp.update_texture = window_update_texture;
  wp.draw_texture = window_draw_texture;
  wp.update_texture_rect = window_update_texture_rect;
  wp.draw_texture_rect = window_draw_texture_rect;
  wp.event2 = window_event2;
  wp.status = window_status;
  wp.data = &k;

  script_set_pointer(pe, WINDOW_PROVIDER, &wp);
  script_add_iconst(pe, obj, "hdepth", 16);
  script_add_iconst(pe, obj, "screen_width", k.sw);
  script_add_iconst(pe, obj, "screen_height", k.sh);
  script_add_function(pe, obj, "setup", libkindle_setup);
  return 0;
}
