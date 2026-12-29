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

#include <malloc.h>
#include "sys.h"
#include "script.h"
#include "pwindow.h"
#include "debug.h"
#include "xalloc.h"

#include "fbink.h"
#include "dark_lut.h"   // generated from design/tokens.json (python3 design/check.py --write)

typedef struct {
  int fbfd, tfd;
  uint8_t *fbp;
  size_t fblen;
  int sw, sh, bpp, stride, inverted;   // physical screen
  int lw, lh, scale, ox, oy;           // logical screen and placement
  int xmin, xmax, ymin, ymax;
  int x, y, down, pending_down, moved, touch_changed;
  int dirty, dx0, dy0, dx1, dy1, nrefresh, first;
  int64_t strip_at;                // the last time the keyboard / dock strip was drawn (ms)
  int64_t dirty_at, dirty_since;   // the last draw and the first draw of the pending change (ms): a big change settles before it is sent
  int barh, bar_y, ppx, ppy, press_px, press_in_bar, pend_key, pressed_btn;
  int pfd;              // power events from run.sh (KINDLE_POWER_FIFO): 'L' going to sleep, 'U' waking up, 'P' power key
  int kfd;              // input device with the power key
  int64_t hid_check;    // the next look for a keyboard (kbdhid.h)
  int locked;           // lock screen shown
  int headless_now;     // the panel is left alone (display off), for the pointer
  int dark;             // dark mode: everything drawn inverted (file vfs/app_card/PALM/dark, set from Home)
  int64_t used_at;      // the last touch or power event (monotonic ms)
  int autolock;         // lock after this many idle minutes, 0: never (file vfs/app_card/PALM/autolock)
  int64_t dark_check;   // next time to look for that file (ms)
  int diatop;                  // first panel row of the Graffiti area / keyboard (0: not drawn yet)
  int du, ux0, uy0, ux1, uy1;   // area drawn in DU since the pen went down: redrawn in full quality after
  int fast;             // vfs/app_card/PALM/fast exists (Intro playing): A2 waveform, no periodic flash
  int nframes;          // refreshes since fps_t, written to PALM/fps_now each second in fast mode
  int64_t fps_t;
  int dimmed;           // the front light is dimmed after a pause (Settings > Power); light still holds the level to go back to
  int light;            // front light level last seen in vfs/app_card/PALM/light (set from Home), -1 none
  int warm;             // warm light level (0..24) last seen in vfs/app_card/PALM/warm (set from System), -1 none
  int64_t flash_at;     // full-screen flash due at this time (ms), 0 = none
  uint8_t *shadow;      // the screen as last sent to the panel (8 bpp): what really changed is refreshed, no more
  long acc;             // area refreshed since the last flash: the next periodic flash is due by area, not by count
  FBInkConfig cfg;
  // the picture turned (turn.h)
  uint8_t *hw;                 // the panel's own memory; fbp points to a turned buffer when rot is not 0
  int hw_sw, hw_sh, hw_stride, rot, lw0, want_scale;
  int tw, th;   // the touch panel's size in pixels: the whole frame buffer, also when part of it is left out (the inset)
  int64_t turn_looked;
  int64_t osd_until, osd_looked, touch_at;   // osd.h
  int osd_on, osd_x, osd_y, osd_sw, osd_light, osd_vol;
  uint8_t *osd_under, *osd_drawn;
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

static void ptr_lift(kfb_t *f);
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
  int hr;               // 1: a texture in logical pixels; 2 or more: in panel pixels, hr per logical one (the sharp keyboard, dia.c)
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

static int kb_wide = 402;   // the upright logical width, 0 when turned: the keyboard's height follows it (kbd_alpha below)
static window_t *window_create(int encoding, int *width, int *height, int xfactor, int yfactor, int rotate, int fullscreen, int software, char *driver, void *data) {
  kfb_t *f = (kfb_t *)data;
  int s;

  if (!f->fbp) return NULL;
  stop_bootui();
  f->lw = *width;
  f->lh = *height;
  f->lw0 = f->lw;
  kb_wide = f->lw0;
  f->want_scale = f->scale;
  f->hw = f->fbp;
  f->hw_sw = f->sw;
  f->hw_sh = f->sh;
  f->hw_stride = f->stride;
  f->rot = 0;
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
    { FILE *lf = fopen("vfs/app_card/PALM/light", "r"); if (lf) { if (fscanf(lf, "%d", &f->light) != 1) f->light = -1; fclose(lf); } }
    f->warm = -1;   // same for the warm light; run.sh writes the file only on a Kindle that has the property
    { FILE *wf = fopen("vfs/app_card/PALM/warm", "r"); if (wf) { if (fscanf(wf, "%d", &f->warm) != 1) f->warm = -1; fclose(wf); } } }
  { int y, v = f->dark ? dark_lut[255] : 0xff; if (f->inverted) v = 255 - v;   // the dark paper token, not a plain 0
    for (y = 0; y < f->sh; y++) xmemset(f->fbp + (size_t)y * f->stride, v, f->stride); }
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
#define KBD_BAR_H 28   // with the keyboard open the dock is not under it: a slim bar of this height (dia.c)
// The keyboard is as much taller than Retro's 188 as the (upright) screen is wider than Retro's 402, so its keys keep their shape
// when the 320 columns are stretched across the screen (dia.c kbd_height does the same sum). kb_wide: the upright width, 0 when turned.
#define KBD_PCT 80   // the same share in dia.c (kbd_height, kbdfit.patch): 80 % of what keeps Retro's key shape, so the keys come out wider than tall
static int kbd_alpha(void) { return kb_wide > 402 ? 188 * kb_wide / 402 * KBD_PCT / 100 : 188; }
#define DOCK_TEX_H_TALL (kbd_alpha() + 76)   // the panel (light, sound) is as tall as the keyboard, with the dock under it: alpha 188 + 76
#define DOCK_TEX_H_KBD (kbd_alpha() + 28)   // with the keyboard open: alpha 188 (dia.c KBD_ALPHA_HEIGHT 94) + the slim bar 28
#define DOCK_TEX_H_LEAN 158   // a book is open: the flat area 130 + the reading bar 28 (only the bar shows)
#define DOCK_TEX_H_GRIP 140   // the reading bar folded into its grip of 10
#define DOCK_TEX_H_AWAY KBD_BAR_H   // a real keyboard: the input area is open but only the bar shows (alpha 0)
#define ONE_ROWS 52   // the dock in one row (dia.c ONE_H): the flat area 130 + 52
#define DOCK_TEX_H_ONE 182
#define SLIM(h) ((h) == DOCK_TEX_H_KBD || (h) == DOCK_TEX_H_LEAN || (h) == DOCK_TEX_H_GRIP || (h) == DOCK_TEX_H_AWAY || (h) == DOCK_TEX_H_ONE)   // strips without the two-row dock

static texture_t *window_create_texture(window_t *window, int width, int height) {
  texture_t *t = xcalloc(1, sizeof(texture_t));
  if (t) {
    t->width = width;
    t->height = height;
    t->size = width * height * 2;
    t->b16 = xcalloc(1, t->size);
    t->hr = 1;
    { kfb_t *f = (kfb_t *)window; if (f && f->lw > 0 && width > f->lw && width % f->lw == 0) t->hr = width / f->lw; }   // wider than the screen: made for the panel
    // the Palm DIA (Graffiti + icon strip, 320x224) is dark artwork: draw it inverted, dark-on-light suits e-ink
    t->invert = (width == 320 && (height == DOCK_TEX_H || SLIM(height) || height == DOCK_TEX_H_TALL));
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
    // the rectangle comes from the strip (dia.c) and may reach past the texture, for instance a held key's row on a keyboard of another height:
    // cut it to what the texture holds, so nothing is read or written outside it
    if (tx < 0) { w += tx; tx = 0; }
    if (ty < 0) { h += ty; ty = 0; }
    if (tx + w > t->width) w = t->width - tx;
    if (ty + h > t->height) h = t->height - ty;
    if (w <= 0 || h <= 0) return 0;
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

static int64_t now_ms(void);
static void mark_dirty(kfb_t *f, int x0, int y0, int x1, int y1) {
  f->dirty_at = now_ms();
  if (!f->dirty) {
    f->dirty_since = f->dirty_at;
    f->dx0 = x0; f->dy0 = y0; f->dx1 = x1; f->dy1 = y1; f->dirty = 1;
  } else {
    if (x0 < f->dx0) f->dx0 = x0;
    if (y0 < f->dy0) f->dy0 = y0;
    if (x1 > f->dx1) f->dx1 = x1;
    if (y1 > f->dy1) f->dy1 = y1;
  }
}

#ifndef SETTLE_PERCENT
#define SETTLE_PERCENT 20   // a change of more than this part of the panel (in percent of its area) settles first
#endif
#ifndef SETTLE_MS
#define SETTLE_MS 220       // ... until nothing was drawn for this long
#endif
#ifndef SETTLE_MAX_MS
#define SETTLE_MAX_MS 700   // ... but is sent after this long at the latest
#endif

// One refresh on top of another that is still running (e-ink takes about half a second) can leave both
// pictures on the panel, the old one ghosting through the new. A refresh that overlaps one sent less than
// 600 ms ago waits for that one to finish first. Except a DU on top of a DU while the pen is down (Graffiti ink,
// a key lighting up or going out): black and white only, and waiting there made the line trail the finger.
static int lastX0, lastY0, lastX1, lastY1;
static int64_t lastAt;
static int lastDu;
static int64_t now_ms(void);
static int dock_band_top;
#include "turn.h"
#include "osd.h"

// "Display off" (System > Screen in browser, or the page): PALM/Screen/headless exists. The panel is left as it is, and only the
// picture in memory (what the browser reads) is kept up to date. The power button brings the display back.
static int headless;   // the panel is being left alone
static int headless_flag(void) {   // the file is there (looked at now and then)
  static int64_t looked;
  static int on;
  struct stat st;
  if (now_ms() - looked >= 300) { looked = now_ms(); on = stat("vfs/app_card/PALM/Screen/headless", &st) == 0; }
  return on;
}
#include "widgets.h"
#include "term.h"

static void refresh(kfb_t *f, int y, int x, int w, int h, FBInkConfig *cfg);
static long headless_since;
static int64_t term_at;
static void headless_enter(kfb_t *f, int flash) {   // the terminal page to the panel, then the Palm picture back into memory
  static uint8_t *save;
  size_t n = (size_t)f->stride * f->sh;
  if (f->bpp == 8 && f->fbp && (save || (save = xmalloc(n)))) {
    FBInkConfig c = f->cfg;
    xmemcpy(save, f->fbp, n);
    term_draw(f, headless_since);
    c.wfm_mode = WFM_GC16; c.is_flashing = flash;
    refresh(f, 0, 0, 0, 0, &c);
    fbink_wait_for_complete(f->fbfd, LAST_MARKER);
    xmemcpy(f->fbp, save, n);
  }
  headless = 1;
  term_at = now_ms();
  refresh(f, 0, 0, 0, 0, &f->cfg);   // only copies the Palm picture back into the panel memory
}
static int ptr_fast;
static void refresh(kfb_t *f, int y, int x, int w, int h, FBInkConfig *cfg) {
  int full = w == 0 && h == 0, x1 = full ? f->sw : x + w, y1 = full ? f->sh : y + h, x0 = full ? 0 : x, y0 = full ? 0 : y;
  if (headless) { if (f->rot) turn_blit(f, x0, y0, x1, y1); lastAt = 0; return; }
  int ink = (f->down || ptr_fast) && cfg->wfm_mode == WFM_DU && !cfg->is_flashing;
  if (!(ink && lastDu) && lastAt && now_ms() - lastAt < 600 && x0 < lastX1 && x1 > lastX0 && y0 < lastY1 && y1 > lastY0)
    fbink_wait_for_complete(f->fbfd, LAST_MARKER);
  if (f->rot) {   // turned: the drawn part goes to its place in the panel's memory first
    int tx = x0, ty = y0, tw = x1 - x0, th = y1 - y0;
    turn_blit(f, x0, y0, x1, y1);
    turn_rect(f, &tx, &ty, &tw, &th);
    fbink_refresh(f->fbfd, full ? 0 : ty, full ? 0 : tx, full ? 0 : tw, full ? 0 : th, cfg);
  } else fbink_refresh(f->fbfd, y, x, w, h, cfg);
  lastX0 = x0; lastY0 = y0; lastX1 = x1; lastY1 = y1; lastAt = now_ms(); lastDu = ink;
}

#define MAXBANDS 6
typedef struct { int x0, y0, x1, y1; } band_t;

// What changed since the last refresh, as horizontal bands of changed rows (a gap of BANDGAP unchanged rows
// starts a new band). Typing changes a key at the bottom and a line at the top: two small bands, not one box over
// the whole screen. Copies the changed pixels into the shadow. Returns the number of bands (0: nothing changed).
#define BANDGAP 24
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
    if (n == 0 || gap >= BANDGAP) {
      if (n == MAXBANDS) n--;   // too many: the last one grows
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
  band_t b[MAXBANDS];
  int n = 1, i;
  long area = 0, screen = (long)f->sw * f->sh;
  if (!f->dirty) return;
  // Folding the keyboard in or out redraws a large part of the screen several times in a row (the strip changes height, the app
  // lays itself out again, the bar and dock are drawn): a big change with the strip drawn in it (not a page turn) waits until nothing was drawn for SETTLE_MS (at most
  // SETTLE_MAX_MS), so it goes to the panel once. Small changes (typing, a key, the pen) are sent at once.
  {
    long dr = (long)(f->dx1 - f->dx0) * (f->dy1 - f->dy0);
    if (!f->first && !f->fast && !f->down && dr > screen * SETTLE_PERCENT / 100 &&
        now_ms() - f->strip_at < SETTLE_MAX_MS && now_ms() - f->dirty_at < SETTLE_MS && now_ms() - f->dirty_since < SETTLE_MAX_MS) return;
  }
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
    int big = !f->fast && !f->down && area > screen * 4 / 10;
    // a small change with the pen up (a status line counting, a clock, a sync message) in GL16, made for text
    // on white: no flashing of the line each time; the periodic flash cleans up what it leaves
    // DU only inside the keyboard / Graffiti area (a pressed key, ink): the letter that appears in a field while a
    // key is down, and the moving cursor, go in GL16, which leaves no bars behind
    int inDia = f->diatop > 0 && f->dy0 >= f->diatop;
    // (only a key or a stroke of ink: a whole row, such as the variants of a held key, has gray letters that DU cannot draw and leaves ghosts of the old row)
    f->cfg.wfm_mode = f->fast ? WFM_A2 : (f->down && inDia && area < screen / 40) ? WFM_DU : area < screen / 8 ? WFM_GL16 : WFM_GC16;
    if (f->cfg.wfm_mode == WFM_DU) {
      if (!f->du) { f->ux0 = f->dx0; f->uy0 = f->dy0; f->ux1 = f->dx1; f->uy1 = f->dy1; f->du = 1; }
      else { if (f->dx0 < f->ux0) f->ux0 = f->dx0; if (f->dy0 < f->uy0) f->uy0 = f->dy0; if (f->dx1 > f->ux1) f->ux1 = f->dx1; if (f->dy1 > f->uy1) f->uy1 = f->dy1; }
    }
    if (!f->fast && f->cfg.wfm_mode != WFM_DU) f->acc += area;
    f->cfg.is_flashing = !f->fast && (f->first || big || f->acc > screen * (f->dark ? 2 : 5));
    if (f->cfg.is_flashing) f->acc = 0;
    if (f->fast) f->nframes++;
    if (f->first) {
      // first frame: full-screen flash so nothing from the previous app is left
      refresh(f, 0, 0, 0, 0, &f->cfg);
    } else if (f->cfg.is_flashing) {   // one flash over everything that changed
      refresh(f, f->dy0, f->dx0, f->dx1 - f->dx0, f->dy1 - f->dy0, &f->cfg);
    } else {
      for (i = 0; i < n; i++) refresh(f, b[i].y0, b[i].x0, b[i].x1 - b[i].x0, b[i].y1 - b[i].y0, &f->cfg);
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
#include "dock_hi.h"    // the first panel: 1072 px wide (Retro), one strip row is 2.67 panel rows
#include "dock_hi2.h"   // the Paperwhite 2024: 1264 px wide, one strip row is 2 panel rows (dockgen/gen.py PANEL=pw)
// the sharp dock art that fits this panel (none: the stretched strip stays); set by dock_pick() at the start of a strip draw
static struct { int w, cw, h, bar, left; const unsigned char *const (*tab)[2][2][2]; } dh;   // left: the icon row is mirrored (PALM/lefthand)   // bar: the slim bar under the keyboard has sharp art for this panel too
static void dock_pick(int sw) {
  { struct stat st; dh.left = stat("vfs/app_card/PALM/lefthand", &st) == 0; }
  if (abs(sw - DOCK_HI_W) <= 8) { dh.w = DOCK_HI_W; dh.cw = DOCK_HI_CW; dh.h = DOCK_HI_H; dh.tab = dock_hi_tab; dh.bar = 0; }
  else if (abs(sw - DOCK_HI2_W) <= 8) { dh.w = DOCK_HI2_W; dh.cw = DOCK_HI2_CW; dh.h = DOCK_HI2_H; dh.tab = dock_hi2_tab; dh.bar = 1; }
  else dh.w = 0;
}
static inline int nib(const unsigned char *img, int i) { return (i & 1) ? (img[i >> 1] & 0x0f) : (img[i >> 1] >> 4); }
static inline uint8_t dockRef(int level) {   // the gray dia.c leaves in the texture for a dock level (drawn inverted)
  int c = 255 - (level * 255) / 15;
  return gray565((uint16_t)(((c >> 3) << 11) | ((c >> 2) << 5) | (c >> 3)));
}

// the sharp pixel for a pixel of the strip, -1: none. Each button or cell has an active picture too: one probe
// pixel of its region (light when plain, black when active) says which of the two the strip holds.
// the slim bar under the keyboard (Home, Keys, Pad, fold away): five pictures (bar_img.h, what dia.c draws) with a sharp twin each
// (bar_hi2.h). Which one the strip holds is found by comparing its 28 rows; none (a button pressed, ...): the stretched bar stays.
#include "bar_img.h"
#include "bar_hi2.h"
static const unsigned char *const bar_lo[6] = { bar_keys, bar_pad, bar_hw_off, bar_hw_keys, bar_hw_pad, bar_read };
static const unsigned char *const bar_hi[6] = { bar_hi2_keys, bar_hi2_pad, bar_hi2_hw_off, bar_hi2_hw_keys, bar_hi2_hw_pad, bar_hi2_read };
static int bar_which(const uint16_t *rows) {
  int v, i, best = -1, bestd = BAR_W * BAR_H / 8;
  for (v = 0; v < 6; v++) {
    int d = 0;
    for (i = 0; i < BAR_W * BAR_H && d < bestd; i++) if (gray565(rows[i]) != dockRef(nib(bar_lo[v], i))) d++;
    if (d < bestd) { bestd = d; best = v; }
  }
  return best;
}

// The icon row's cells, as in dia.c (dockgen/gen.py ccx): compact the five equal ones; at the full width a split row, Home, Menu and Find at the
// left edge, Settings and the input key at the right edge, 40 strip columns each, a gap between.
// The dock on a screen turned onto its side with Width: Full screen: the strip's 320 columns are not stretched over the long side (the round buttons
// would turn into ovals), the pictures keep their size and are spread: Home, Menu and Find at the left edge, Settings and the input key at the right
// edge, the page keys in the middle, the five round buttons in the middle of five equal parts. The same in dia.c (land_col), which maps taps back.
// kx: panel pixels per strip column, the upright width at the scale the picture has on its side (so round buttons stay round)
static int land_col(int c, int sw, double kx, int iconrow) {
  double mid = sw / 2.0, h = (192 - 128) / 2.0 + 3;
  int t, i;
  if (iconrow) {
    if (c < 120 * kx) t = (int)(c / kx);
    else if (c >= sw - 80 * kx) t = 240 + (int)((c - (sw - 80 * kx)) / kx);
    else if (c >= mid - h * kx && c < mid + h * kx) t = 160 + (int)((c - mid) / kx);
    else t = c < mid ? 119 : 240;   // the plain background of the row
  } else {
    i = c * 5 / sw;
    t = 32 + 64 * i + (int)((c - (i + .5) * sw / 5) / kx);
    if (t < 64 * i) t = 64 * i; else if (t > 64 * i + 63) t = 64 * i + 63;
  }
  return t < 0 ? 0 : t >= DOCK_W ? DOCK_W - 1 : t;
}
static int cell_of(int x, int full) {   // the cell (0..4) that holds a strip column, -1: none (the gap)
  if (!full) return x / (DOCK_W / DOCK_CELLS);
  if (x < 120) return x / 40;
  if (x >= 240) return 3 + (x - 240) / 40;
  return -1;
}
static int cell_c(int k, int full) { return full ? (k < 3 ? 20 + 40 * k : 260 + 40 * (k - 3)) : 32 + 64 * k; }
// Left-handed: each cell is drawn at its mirror place (its middle reflected), the picture itself not mirrored. hand_x: the art column drawn at a
// strip column (a column of the gap that appears there: a gap column of the art, plain background); hand_dst: where the strip has an art column.
static int hand_x(int x, int full) {
  int k = cell_of(DOCK_W - 1 - x, full);
  return k < 0 ? 160 : x - DOCK_W + 2 * cell_c(k, full);
}
static int hand_dst(int x, int full) {
  int k = cell_of(x, full);
  return k < 0 ? x : x + DOCK_W - 2 * cell_c(k, full);
}
#include "one_sharp.h"
static int dock_sharp(const uint16_t *strip, int tc, int dockRow, uint8_t g, int full, int hi_i, int hiw) {
  int left = dh.left && dockRow < DOCK_ROW;
  int r, on = 0, i, tcs = tc;   // tcs: the strip's own column, tc: where the art has it
  if (left) {
    int c = hi_i % hiw, xu = c * DOCK_W / hiw, c2;
    c2 = c + (hand_x(xu, full) - xu) * hiw / DOCK_W;   // the sharp picture's column: the same shift
    if (c2 < 0 || c2 >= hiw) return -1;
    hi_i += c2 - c;
    tc = hand_x(tc, full);
  }
  i = dockRow * DOCK_W + tc; (void)tcs;
  for (r = 0; r < DOCK_REGIONS; r++) {
    const short *q = full ? dock_region_f[r] : dock_region[r];
    if (tc >= q[0] && tc < q[0] + q[2] && dockRow >= q[1] && dockRow < q[1] + q[3]) {
      on = gray565(strip[q[5] * DOCK_W + (left && r < DOCK_CELLS ? hand_dst(q[4], full) : q[4])]) > 127;   // the strip is kept inverted (the probe of a cell: where the strip has it)
      break;
    }
  }
  // shown and hidden differ only in the chevron, where their grays can coincide: one pixel there says which it is;
  // the same for the last cell's input symbol (keys or pad)
  static int chev[2] = { -1, -1 }, sym[2] = { -1, -1 };
  const unsigned char *sh = dock_tab[full ? 0 : 1][0][0][0], *hd = dock_tab[full ? 0 : 1][1][0][0];
  const unsigned char *hdp = dock_tab[full ? 0 : 1][1][0][1];
  if (chev[full] < 0) {
    int k, best = -1;
    for (k = 0; k < DOCK_W * DOCK_ROW; k++) if (abs(nib(sh, k) - nib(hd, k)) > best) { best = abs(nib(sh, k) - nib(hd, k)); chev[full] = k; }
    best = -1; sym[full] = 0;
    for (k = 0; k < DOCK_W * DOCK_ROW; k++) if (abs(nib(hd, k) - nib(hdp, k)) > best) { best = abs(nib(hd, k) - nib(hdp, k)); sym[full] = k; }
  }
  int cs = chev[full], ss = sym[full];   // (art positions; where the strip has them)
  if (dh.left) {
    if (cs / DOCK_W < DOCK_ROW) cs = cs / DOCK_W * DOCK_W + hand_dst(cs % DOCK_W, full);
    if (ss / DOCK_W < DOCK_ROW) ss = ss / DOCK_W * DOCK_W + hand_dst(ss % DOCK_W, full);
  }
  int hidden = gray565(strip[cs]) == dockRef(nib(hd, chev[full]));
  int pad = gray565(strip[ss]) == dockRef(nib(hdp, sym[full])) && gray565(strip[ss]) != dockRef(nib(hd, sym[full]));
  const unsigned char *lo = dock_tab[full ? 0 : 1][hidden ? 1 : 0][on][pad];
  const unsigned char *hi = dh.tab[full ? 0 : 1][hidden ? 1 : 0][on][pad];
  return g == dockRef(nib(lo, i)) ? nib(hi, hi_i) : -1;
}

static int dock_band_top = -1;   // first panel row of the dock or bar, from the last strip draw
static char dock_last[160];

// On its side the bottom bar is stretched much wider than it is tall. Its boxes may be, their frames and pictures not:
// the middle of each button and its two sides (FRAME columns) are taken at the height's scale (and as much wider as
// upright), the empty parts between fill what is left. e: the buttons' edges in the strip's 320 columns.
#define BAR_FRAME 6
static int bar_column(int c, const int *e, int n, int sw, double kx) {
  int i, k;
  double a, b, mid, r, t[6], s[6];
  for (i = 0; i < n; i++) {
    a = e[i] * sw / (double)DOCK_W;
    b = e[i + 1] * sw / (double)DOCK_W;
    if (c < a || c >= b) continue;
    r = (e[i + 1] - e[i]) / 2.0 - BAR_FRAME - 3;
    if (r > 20) r = 20;
    mid = (a + b) / 2;
    t[0] = e[i];                        s[0] = a;
    t[1] = e[i] + BAR_FRAME;            s[1] = a + BAR_FRAME * kx;
    t[2] = (e[i] + e[i + 1]) / 2.0 - r; s[2] = mid - r * kx;
    t[3] = (e[i] + e[i + 1]) / 2.0 + r; s[3] = mid + r * kx;
    t[4] = e[i + 1] - BAR_FRAME;        s[4] = b - BAR_FRAME * kx;
    t[5] = e[i + 1];                    s[5] = b;
    for (k = 0; k < 4 && c >= s[k + 1]; k++) {}
    return (int)(t[k] + (c - s[k]) * (t[k + 1] - t[k]) / (s[k + 1] - s[k]));
  }
  return (c * DOCK_W) / sw;
}

// A texture made in panel pixels (hr per logical pixel): the rectangle is given in logical pixels as for every texture, but each panel pixel
// takes its own pixel from the texture, no stretching. dia.c uses it for the keyboard picture (the 320 column strip made keys look twice as wide).
// The picture is in plain light-paper grays; the dark tokens and the inverted mode are applied as for the strip.
static int draw_hires(kfb_t *f, texture_t *t, int tx, int ty, int w, int h, int x, int y) {
  int S = f->scale, hr = t->hr, px0, px1, py0, py1, px, py;
  if (f->bpp != 8) return 0;   // the stretched strip under it stays
  if (x < 0) { tx -= x; w += x; x = 0; }
  if (y < 0) { ty -= y; h += y; y = 0; }
  if (x + w > f->lw) w = f->lw - x;
  if (y + h > f->lh) h = f->lh - y;
  if (w <= 0 || h <= 0 || tx < 0 || ty < 0 || (tx + w) * hr > t->width || (ty + h) * hr > t->height) return -1;
  px0 = f->ox + (x * S) / 1024; px1 = f->ox + ((x + w) * S) / 1024;
  py0 = f->oy + (y * S) / 1024; py1 = f->oy + ((y + h) * S) / 1024;
  if (px1 > f->sw) px1 = f->sw;
  if (py1 > f->sh) py1 = f->sh;
  for (py = py0; py < py1; py++) {
    int sy = ty * hr + ((py - py0) * hr * 1024) / S, sx;
    uint16_t *src;
    uint8_t *row = f->fbp + (size_t)py * f->stride;
    if (sy >= (ty + h) * hr) sy = (ty + h) * hr - 1;
    src = &t->b16[(size_t)sy * t->width];
    for (px = px0; px < px1; px++) {
      uint8_t g;
      sx = tx * hr + ((px - px0) * hr * 1024) / S;
      if (sx >= (tx + w) * hr) sx = (tx + w) * hr - 1;
      g = gray565(src[sx]);
      if (f->dark) g = dark_lut[g];
      if (f->inverted) g = 255 - g;
      row[px] = g;
    }
  }
  mark_dirty(f, px0, py0, px1, py1);
  return 0;
}

static int window_draw_texture_rect(window_t *window, texture_t *t, int tx, int ty, int w, int h, int x, int y) {
  kfb_t *f = (kfb_t *)window;
  int S, px0, px1, py0, py1, px, py, lx, ly, n;
  ptr_lift(f);   // nothing is drawn over the pointer, and nothing keeps it
  turn_poll(f);   // a turn just asked for comes before anything is drawn in the new width (turn.h)
  static uint8_t grow[4096];
  static int lxmap[4096];
  uint8_t *row;

  if (!t || !f->fbp) return -1;
  if (t->hr > 1) return draw_hires(f, t, tx, ty, w, h, x, y);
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
  // The dock (or, with the keyboard open, the slim bar) once stayed black on a Kindle while the strip itself was right, so
  // something else wrote those rows. Here: remember where they are, and log any draw of another texture that reaches them.
  if (t->invert) f->strip_at = now_ms();
  if (t->invert) dock_pick(f->sw);
  if (t->invert) dock_band_top = f->oy + ((y - ty + t->height - (t->height == DOCK_TEX_H_GRIP ? 10 : t->height == DOCK_TEX_H_ONE ? ONE_ROWS : SLIM(t->height) ? KBD_BAR_H : DOCK_H)) * S) / 1024;
  else if (dock_band_top > 0 && py1 > dock_band_top) {
    snprintf(dock_last, sizeof(dock_last), "t=%p %dx%d tx %d ty %d w %d h %d at %d,%d rows %d..%d dark %d", (void *)t, t->width, t->height, tx, ty, w, h, x, y, py0, py1, f->dark);
    debug(DEBUG_INFO, "KINDLE", "dockband overlapped by %s", dock_last);
  }
  int sx0 = f->sw, sx1 = 0;   // columns written by stretched keyboard rows
  int full = 1;
  if (t->invert) { struct stat st; full = stat("vfs/app_card/PALM/dockfull", &st) == 0; }
  int land = full && (f->rot == 90 || f->rot == 270);   // the dock spread over the long side, not stretched (land_col)
  uint16_t cuts[256];   // where each row of the split keys is cut (dia.c), read once for the whole draw
  int ncuts = 0;
  if ((f->rot == 90 || f->rot == 270) && t->invert && t->height == DOCK_TEX_H_KBD) {
    FILE *sf = fopen("vfs/app_card/PALM/kbdsplit", "r");
    if (sf) {
      ncuts = fread(cuts, 2, 256, sf);
      fclose(sf);
    }
    if (ncuts > t->height - KBD_BAR_H) ncuts = t->height - KBD_BAR_H;
  }
  static const int cells_read[7] = { 0, 53, 107, 160, 213, 267, 320 }, cells_hw[6] = { 4, 52, 112, 190, 268, 316 }, cells_keys[5] = { 4, 56, 160, 264, 316 };
  const int *cells = NULL;   // the bottom bar's buttons, when it is shown on its side
  int ncells = 0;
  if ((f->rot == 90 || f->rot == 270) && t->invert && SLIM(t->height) && t->height != DOCK_TEX_H_GRIP && t->height != DOCK_TEX_H_ONE) {
    struct stat st;
    if (t->height == DOCK_TEX_H_LEAN) { cells = cells_read; ncells = 6; }
    else if (stat("vfs/app_card/PALM/hwkbd", &st) == 0) { cells = cells_hw; ncells = 5; }
    else { cells = cells_keys; ncells = 4; }
  }
  int barv = -1;   // the sharp slim bar to show, -1: none
  if (t->invert && !cells && dh.bar && f->bpp == 8 && (t->height == DOCK_TEX_H_KBD || t->height == DOCK_TEX_H_AWAY || t->height == DOCK_TEX_H_LEAN) &&
      abs((KBD_BAR_H * S) / 1024 - BAR_HI2_H) <= 2)
    barv = bar_which(t->b16 + (size_t)(t->height - KBD_BAR_H) * t->width);
  one_t one = { 0 };   // the sharp one-row dock
  if (t->invert && t->height == DOCK_TEX_H_ONE && t->width == DOCK_W && f->bpp == 8)
    one_look(&one, t->b16 + (size_t)(t->height - ONE_ROWS) * t->width, f->sw, S);
  for (py = py0; py < py1; py++) {
    ly = ((py - f->oy) * 1024) / S;
    if (ly < y) ly = y; else if (ly >= y + h) ly = y + h - 1;
    uint16_t *src = &t->b16[(ty + ly - y) * t->width + tx];
    row = f->fbp + (size_t)py * f->stride;
    // the dock and the keyboard or panel (a tall strip) span the whole panel width: their rows are stretched from
    // the strip's 320 columns to the screen's (dia.c maps taps there back the same way). Where the dock is
    // unchanged, the sharp pixels of dock_hi.h take its place (drawn for a 1072 px panel).
    // (compact dock, the default: only the keyboard and panel are stretched, the dock keeps its own width)
    if (t->invert && t->width == DOCK_W && f->bpp == 8 && (t->height >= DOCK_H || SLIM(t->height)) &&
        ((full && !SLIM(t->height) && ty + ly - y >= t->height - DOCK_H) || SLIM(t->height))) {
      int tr = ty + ly - y, top = t->height - DOCK_H, dockRow = -1, hy = -1;
      uint16_t *trow = &t->b16[tr * t->width];
      int c, c0 = (tx * f->sw) / DOCK_W, c1 = ((tx + w) * f->sw + DOCK_W - 1) / DOCK_W;
      if (c1 > f->sw) c1 = f->sw;
      // on its side the keys are drawn in two halves, at the left and right edge (dia.c split_keys wrote where to cut)
      int cut = -1;
      if (tr < ncuts && cuts[tr] <= DOCK_W) { cut = cuts[tr]; c0 = 0; c1 = f->sw; }
      int landRow = land && !SLIM(t->height) && tr >= top ? (tr - top < DOCK_ROW ? 1 : 2) : 0;   // 1: the icon row, 2: the round buttons
      if (landRow) { c0 = 0; c1 = f->sw; }
      // the sharp art is drawn for one width and one scale (Retro on a 1072 px panel); other scales, such as the
      // Sharp pixel style's 2, keep the stretched strip
      if (!SLIM(t->height) && tr >= top && dh.w && abs((DOCK_H * S) / 1024 - dh.h) <= 2) {
        dockRow = tr - top;
        hy = py - f->oy - (((y - ty) + top) * S) / 1024;
        if (hy < 0 || hy >= dh.h) dockRow = -1;
      }
      int barRow = -1;
      if (barv >= 0 && tr >= t->height - KBD_BAR_H) {
        barRow = py - f->oy - (((y - ty) + t->height - KBD_BAR_H) * S) / 1024;
        if (barRow < 0 || barRow >= BAR_HI2_H) barRow = -1;
      }
      for (c = c0; c < c1; c++) {
        int tc = (c * DOCK_W) / f->sw, hi = -1;
        if (cells && tr >= t->height - KBD_BAR_H) {
          tc = bar_column(c, cells, ncells, f->sw, S * 1.26 / 1024);
          if (tc < 0) tc = 0; else if (tc >= DOCK_W) tc = DOCK_W - 1;
        }
        if (cut >= 0) {
          if (c < cut * f->sw / 400) tc = c * 400 / f->sw;
          else if (c >= f->sw - (DOCK_W - cut) * f->sw / 400) tc = DOCK_W - 1 - (f->sw - 1 - c) * 400 / f->sw;
          else tc = 0;   // between the halves: the strip's background
          if (tc < 0) tc = 0; else if (tc >= DOCK_W) tc = DOCK_W - 1;
        }
        if (landRow) tc = land_col(c, f->sw, (double)f->lw0 * S / 1024 / DOCK_W, landRow == 1);
        uint8_t g = gray565(trow[tc]);
        if (dockRow >= 0 && c < dh.w) {
          hi = dock_sharp(t->b16 + (size_t)top * t->width, tc, dockRow, g, 1, hy * dh.w + c, dh.w);
        }
        if (barRow >= 0 && c < BAR_HI2_W) hi = nib(bar_hi[barv], barRow * BAR_HI2_W + c);
        if (one.w && tr >= t->height - ONE_ROWS) hi = one_pixel(&one, c, py - f->oy - (((y - ty) + t->height - ONE_ROWS) * S) / 1024);
        g = hi >= 0 ? (uint8_t)(hi * 17) : (uint8_t)(255 - g);
        if (f->dark) g = dark_lut[g];   // the tone curve of the dark tokens (design/tokens.json color_dark), not a plain inversion
        if (f->inverted) g = 255 - g;
        row[c] = g;
      }
      if (c0 < sx0) sx0 = c0;
      if (c1 > sx1) sx1 = c1;
      continue;
    }
    int dockRow = -1, hy = -1;
    // the sharp art is drawn for one scale (a 1072 px panel): on others the scaled-up strip stays as it is
    if (!full && t->invert && !SLIM(t->height) && t->width == DOCK_W && t->height >= DOCK_H && f->bpp == 8 && dh.w && abs((DOCK_W * S) / 1024 - dh.cw) <= 8) {
      int tr = ty + ly - y, top = t->height - DOCK_H;
      if (tr >= top) {
        dockRow = tr - top;
        hy = py - f->oy - (((y - ty) + top) * S) / 1024;
        if (hy < 0 || hy >= dh.h) dockRow = -1;
      }
    }
    for (px = 0; px < n; px++) {
      uint8_t g = gray565(src[lxmap[px]]);
      if (dockRow >= 0) {
        int tc = tx + lxmap[px], hx = px0 + px - f->ox - ((x - tx) * S) / 1024;
        if (tc >= 0 && tc < DOCK_W && hx >= 0 && hx < dh.cw) {
          int hi = dock_sharp(t->b16 + (size_t)(t->height - DOCK_H) * t->width, tc, dockRow, g, 0, hy * dh.cw + hx, dh.cw);
          if (hi >= 0) {
            g = (uint8_t)(hi * 17);
            if (f->dark) g = dark_lut[g];   // the tone curve of the dark tokens (design/tokens.json color_dark), not a plain inversion
            if (f->inverted) g = 255 - g;
            row[px0 + px] = g;
            continue;
          }
        }
      }
      if (t->invert) g = 255 - g;
      if (f->dark) g = dark_lut[g];   // the tone curve of the dark tokens (design/tokens.json color_dark), not a plain inversion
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
  int px = (int)((int64_t)(rx - f->xmin) * (f->tw ? f->tw : f->hw_sw) / (f->xmax - f->xmin + 1));
  int py = (int)((int64_t)(ry - f->ymin) * (f->th ? f->th : f->hw_sh) / (f->ymax - f->ymin + 1));
  if (px >= f->hw_sw) px = f->hw_sw - 1;   // a touch in the strip the inset leaves out is at the edge of what is drawn
  if (py >= f->hw_sh) py = f->hw_sh - 1;
  turn_touch(f, &px, &py);
  int lx = ((px - f->ox) * 1024) / f->scale, ly = ((py - f->oy) * 1024) / f->scale;
  f->ppx = px;
  f->ppy = py;
  if (lx < 0) lx = 0; else if (lx >= f->lw) lx = f->lw - 1;
  if (ly < 0) ly = 0; else if (ly >= f->lh) ly = f->lh - 1;
  f->x = lx;
  f->y = ly;
}

#include "kbdhid.h"
#include "remote.h"
static int64_t mono_ms(void);
#include "pointer.h"

// A damaged heap ends Palm OS at once. By default glibc prints a backtrace first, and collecting it needs the very
// allocator that is locked: the process then hangs for good (seen on a Kindle, "malloc(): memory corruption").
// 2 = abort without printing; the launcher notes exit status 134 in died.log.
__attribute__((constructor)) static void abort_on_damaged_heap(void) { mallopt(M_CHECK_ACTION, 2); }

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
    if ((r = remote_touch(f, arg1, arg2)) != 0) return r;
    r = read(f->tfd, &ev, sizeof(ev));
    if (r != sizeof(ev)) {
      int top = f->tfd;
      FD_ZERO(&fds);
      FD_SET(f->tfd, &fds);
      if (remote_fd >= 0) { FD_SET(remote_fd, &fds); if (remote_fd > top) top = remote_fd; }
      if (ptr_fd >= 0) { FD_SET(ptr_fd, &fds); if (ptr_fd > top) top = ptr_fd; }
      tv.tv_sec = us / 1000000;
      tv.tv_usec = us % 1000000;
      if (select(hid_fdset(&fds, top) + 1, &fds, NULL, NULL, &tv) <= 0) return 0;
      if (hid_ready(&fds)) return 0;   // a key on a keyboard: window_event2 reads it
      if (ptr_fd >= 0 && FD_ISSET(ptr_fd, &fds)) return 0;   // the mouse: window_event2 reads it
      if (remote_fd >= 0 && FD_ISSET(remote_fd, &fds)) {
        us = 0;
        if (remote_len && remote_buf[0] == 'k') return 0;   // a typed key: window_event2 reads it
        continue;
      }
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

// A crash trace: when Palm OS dies with SIGSEGV, the addresses of the call chain, the registers and the memory map go to crash.log
// (in the run folder), then the old handler runs as before (the instruction faults again). PumpkinOS puts its own handler in
// after this library is loaded, so ct_poll() looks again every half second and puts ours in front when it is not there.
#include <execinfo.h>
#include <ucontext.h>
static struct sigaction ct_old;
static void ct_handler(int sig, siginfo_t *si, void *ucv) {
  void *bt[48];
  int n, fd, m;
  char buf[512];
  ucontext_t *uc = (ucontext_t *)ucv;
  fd = open("crash.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
  if (fd >= 0) {
#ifdef __arm__
    dprintf(fd, "=== signal %d at %p, pc %p lr %p sp %p\n", sig, si->si_addr, (void *)uc->uc_mcontext.arm_pc, (void *)uc->uc_mcontext.arm_lr, (void *)uc->uc_mcontext.arm_sp);
#else
    (void)uc;
    dprintf(fd, "=== signal %d at %p\n", sig, si->si_addr);
#endif
    m = open("/proc/self/maps", O_RDONLY);
    if (m >= 0) {
      ssize_t r;
      while ((r = read(m, buf, sizeof(buf))) > 0) if (write(fd, buf, r) < 0) break;
      close(m);
    }
#ifdef __arm__
    // the stack, to read return addresses from (the libraries have no unwind tables); through /proc so that its end does no harm
    if ((m = open("/proc/self/mem", O_RDONLY)) >= 0) {
      uint32_t w[256];
      ssize_t r = pread(m, w, sizeof(w), (off_t)uc->uc_mcontext.arm_sp);
      int i;
      dprintf(fd, "--- stack\n");
      for (i = 0; i < r / 4; i++) dprintf(fd, "%08x%c", (unsigned)w[i], i % 8 == 7 ? '\n' : ' ');
      close(m);
      dprintf(fd, "\n");
    }
#endif
    // last: it can fault by itself on a broken stack, and everything above is in the file by then
    n = backtrace(bt, 48);
    dprintf(fd, "--- %d frames\n", n);
    backtrace_symbols_fd(bt, n, fd);
    close(fd);
  }
  sigaction(sig, &ct_old, NULL);   // back to the old handler: it runs when the instruction faults again
}
static void ct_poll(void) {
  static int64_t next;
  struct sigaction cur, mine;
  struct timeval tv;
  int64_t t;
  gettimeofday(&tv, NULL);
  t = (int64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000;
  if (t < next) return;
  next = t + 500;
  if (sigaction(SIGSEGV, NULL, &cur) != 0 || cur.sa_sigaction == ct_handler) return;
  ct_old = cur;
  memset(&mine, 0, sizeof(mine));
  mine.sa_sigaction = ct_handler;
  mine.sa_flags = SA_SIGINFO | SA_NODEFER;
  sigemptyset(&mine.sa_mask);
  sigaction(SIGSEGV, &mine, NULL);
}

static int window_event2(window_t *window, int wait, int *arg1, int *arg2) {
  ct_poll();
  kfb_t *f = (kfb_t *)window;
  ptr_lift(f);
  turn_poll(f);
  int ev, i;
  char c;

  if (now_ms() >= f->dark_check) {   // dark mode switched in Home: invert what is on screen now, then flash
    struct stat st;
    int dark = stat("vfs/app_card/PALM/dark", &st) == 0;
    int fast = stat("vfs/app_card/PALM/fast", &st) == 0;
    f->dark_check = now_ms() + (fast ? 100 : 300);
    if (dock_band_top > 0 && dock_band_top + 10 < f->sh && f->bpp == 8 && f->fbp && !f->dark && !f->locked) {   // watchdog for the black dock band
      static int black;
      int v = f->fbp[(size_t)(dock_band_top + 10) * f->stride + 5];
      if (v < 64 && !black) { black = 1; debug(DEBUG_ERROR, "KINDLE", "dock band dark (%d) at row %d; last overlapping draw: %s", v, dock_band_top + 10, dock_last[0] ? dock_last : "none"); }
      else if (v >= 64) black = 0;
    }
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
      // System's "Warm light" tile writes the warm level (0..24) here. powerd mixes the warm and the cool channel itself
      // (currentAmberLevel; measured on the Paperwhite 12th gen, docs/PAPERWHITE-2024.md), so this is the same as the light.
      FILE *wf = fopen("vfs/app_card/PALM/warm", "r");
      int level = -1;
      char cmd[96];
      if (wf) { if (fscanf(wf, "%d", &level) != 1) level = -1; fclose(wf); }
      if (level >= 0 && level <= 24 && level != f->warm) {
        f->warm = level;
        snprintf(cmd, sizeof(cmd), "lipc-set-prop com.lab126.powerd currentAmberLevel %d >/dev/null 2>&1 &", level);
        if (system(cmd) != 0) debug(DEBUG_ERROR, "KINDLE", "could not run lipc-set-prop");
        debug(DEBUG_INFO, "KINDLE", "warm light %d", level);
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
        for (x = 0; x < f->sw; x++) row[x] = dark ? dark_lut[row[x]] : 255 - row[x];   // on: through the curve; off: back (the apps draw over it, and the flash below sends it all)
        if (f->shadow) xmemcpy(f->shadow + (size_t)y * f->sw, row, f->sw);   // the flash below sends it all
      }
      f->dark = dark;
      f->flash_at = now_ms() + 600;
      debug(DEBUG_INFO, "KINDLE", "dark mode %s", dark ? "on" : "off");
    }
  }
  if (f->flash_at && f->dirty) f->flash_at = now_ms() + 600;   // still drawing: flash once it has been quiet
  osd_poll(f);
  f->headless_now = headless;
  ptr_show(f, f->dirty);
  flush(f);

  if (f->du && !f->down && !f->dirty) {   // pen up: the DU area once more in full quality, against ghosting
    FBInkConfig cfg = f->cfg;
    cfg.wfm_mode = WFM_AUTO;
    cfg.is_flashing = false;
    refresh(f, f->uy0, f->ux0, f->ux1 - f->ux0, f->uy1 - f->uy0, &cfg);
    f->du = 0;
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
  // the repaint marker: Palm OS was frozen for the Mac full screen and turn_poll has not looked yet, so no idle lock now
  if (!c && !f->locked && !f->fast && !f->down && !headless && f->autolock > 0 && mono_ms() - f->used_at >= f->autolock * 60000LL &&
      access("/tmp/pumpkin-repaint", F_OK) != 0) {
    struct stat st;
    f->used_at = mono_ms();   // once per period, whatever powerd makes of it
    if (stat("vfs/app_card/PALM/Alarm/ringing", &st) != 0) {
      debug(DEBUG_INFO, "KINDLE", "idle for %d min: locking", f->autolock);
      if (system("lipc-set-prop com.lab126.powerd powerButton 1 >/dev/null 2>&1 &") != 0)
        debug(DEBUG_ERROR, "KINDLE", "could not run lipc-set-prop");
    }
  }
  { static int64_t wd_at;   // the widget lines for the lock screen, Home and the session screen
    if (now_ms() - wd_at >= 60000) { wd_at = now_ms(); wd_make(); } }
  { int on = headless_flag();
    if (on && !headless) { headless_since = (long)time(NULL); headless_enter(f, 1); }
    else if (on && headless) {   // the widgets are brought up to date every few minutes (System > Widgets), a full flash now and then
      static int updates;
      char ids[WD_N + 2][16];
      int every = 15;
      wd_config("session", &every, ids, WD_N + 2);
      if (every > 0 && now_ms() - term_at >= (int64_t)every * 60000) { headless_enter(f, ++updates % 4 == 0); }
    }
    else if (!on && headless) { FBInkConfig back = f->cfg; headless = 0; back.wfm_mode = WFM_GC16; back.is_flashing = 1; refresh(f, 0, 0, 0, 0, &back); f->acc = 0; } }   // the display comes back: one full refresh
  if (c == 'P' && headless) { remove("vfs/app_card/PALM/Screen/headless"); f->used_at = mono_ms(); c = 0; }   // power: display on, no lock
  if (c == 'P' || c == 'L' || c == 'U') {
    f->used_at = mono_ms();
    int lock = c == 'P' ? !f->locked : c == 'L';
    debug(DEBUG_INFO, "KINDLE", "power event %c: %s", c, lock ? "lock" : "unlock");
    if (lock != f->locked) {
      f->locked = lock;
      if (lock) remote_off();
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

  // a real keyboard: look for one every other second, then pass its keys on; nothing is typed into a locked screen
  if (now_ms() >= f->hid_check) {
    f->hid_check = now_ms() + 2000;
    hid_scan();
    remote_scan();
  }
  if ((i = hid_read()) != 0 || (i = remote_key()) != 0 || (!f->locked && (i = hid_hold()) != 0)) {
    f->used_at = mono_ms();
    if (i == HID_LIGHT_DOWN || i == HID_LIGHT_UP) {   // the file the loop above turns into the front light
      int level = f->light < 0 ? 0 : f->light;
      level += i == HID_LIGHT_UP ? 2 : -2;
      if (level < 0) level = 0;
      if (level > 24) level = 24;
      if (!f->locked) { FILE *lf = fopen("vfs/app_card/PALM/light", "w"); if (lf) { fprintf(lf, "%d", level); fclose(lf); } }
    } else
    if (!f->locked && i == WINDOW_KEY_F7) {   // Cmd+L: as if the power button were pressed
      if (system("lipc-set-prop com.lab126.powerd powerButton 1 >/dev/null 2>&1 &") != 0) debug(DEBUG_ERROR, "KINDLE", "could not run lipc-set-prop");
    } else if (!f->locked) {
      *arg1 = i;
      *arg2 = 0;
      f->pend_key = i;
      return WINDOW_KEYDOWN;
    }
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
  { int key = 0;
    ev = ptr_event(f, arg1, arg2, &key);
    if (key) { f->pend_key = key; *arg1 = key; *arg2 = 0; return WINDOW_KEYDOWN; }
    if (!ev && (ptr_on || ptr_moved) && (wait < 0 || wait > 100)) wait = 100;   // to hide it again in time
    if (!ev) ev = input_event(f, wait * 1000, arg1, arg2);
  }
  if (ev > 0 || f->down) f->used_at = mono_ms();
  if (f->down) f->touch_at = mono_ms();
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

// copy and paste: with len > 0 keep the text, with NULL give it back (Palm OS has no clipboard of its own here)
static char *window_clipboard(window_t *window, char *text, int len) {
  static char clip[4096];
  if (text && len > 0) {
    // libpumpkin hands the text over as UTF-8 but takes it back as Windows-1252: keep it as that
    const unsigned char *s = (const unsigned char *)text;
    int i, n = 0;
    for (i = 0; i < len && n < (int)sizeof(clip) - 1; i++) {
      if (s[i] == 0xC3 && i + 1 < len && s[i + 1] >= 0xC0) {   // as libpumpkin writes letters from 0xC0 on: C3, then the letter itself
        clip[n++] = s[++i];
      } else if ((s[i] == 0xC2 || s[i] == 0xC3) && i + 1 < len && (s[i + 1] & 0xC0) == 0x80) {
        clip[n++] = ((s[i] & 3) << 6) | (s[i + 1] & 0x3F);
        i++;
      } else if (s[i] == 0xE2 && i + 2 < len && s[i + 1] == 0x82 && s[i + 2] == 0xAC) {   // euro sign
        clip[n++] = 0x80;
        i += 2;
      } else {
        clip[n++] = s[i];
      }
    }
    clip[n] = 0;
  }
  return clip;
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
  ptr_open();
  k.fbp = fbink_get_fb_pointer(k.fbfd, &k.fblen);
  k.sw = st.screen_width;
  k.sh = st.screen_height;
  k.tw = k.sw; k.th = k.sh;   // touches are counted over the whole panel, the inset below only shortens what is drawn
  {   // PALM/System/inset "right bottom" (device.sh, from screen_inset in the device file): the part of the frame buffer the glass does not
      // show. Palm OS then gets only the visible part, so its bottom bars and the keyboard are not on the edge. Missing file: everything.
    FILE *nf = fopen("vfs/app_card/PALM/System/inset", "r"); int ir = 0, ib = 0;
    if (nf) { if (fscanf(nf, "%d %d", &ir, &ib) != 2) ir = ib = 0; fclose(nf); }
    if (ir > 0 && ir < 64 && (int)k.sw > ir + 200) k.sw -= ir;
    if (ib > 0 && ib < 64 && (int)k.sh > ib + 200) k.sh -= ib;
    debug(DEBUG_INFO, "KINDLE", "FBInk view %ux%u origin %u,%u; inset %d,%d; drawn into %ux%u", st.view_width, st.view_height,
      st.view_hori_origin, st.view_vert_origin, ir, ib, k.sw, k.sh);
  }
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
  wp.clipboard = window_clipboard;
  wp.data = &k;

  script_set_pointer(pe, WINDOW_PROVIDER, &wp);
  script_add_iconst(pe, obj, "hdepth", 16);
  script_add_iconst(pe, obj, "screen_width", k.sw);
  script_add_iconst(pe, obj, "screen_height", k.sh);
  script_add_function(pe, obj, "setup", libkindle_setup);
  return 0;
}
