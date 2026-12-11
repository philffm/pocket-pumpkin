// Kindle e-ink window provider for PumpkinOS: draws through FBInk, scales the
// logical Palm screen by an integer factor, reads multitouch input.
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
  FBInkConfig cfg;
} kfb_t;

struct texture_t {
  int width, height, size;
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

static window_t *window_create(int encoding, int *width, int *height, int xfactor, int yfactor, int rotate, int fullscreen, int software, char *driver, void *data) {
  kfb_t *f = (kfb_t *)data;
  int s;

  if (!f->fbp) return NULL;
  f->lw = *width;
  f->lh = *height;
  // largest uniform scale that fits, in 1/1024 units (fractional, nearest neighbour)
  s = (f->sw * 1024) / f->lw;
  if ((f->sh * 1024) / f->lh < s) s = (f->sh * 1024) / f->lh;
  if (f->scale > 0 && f->scale * 1024 < s) s = f->scale * 1024;
  f->scale = s;
  f->ox = (f->sw - (f->lw * s) / 1024) / 2;
  f->oy = (f->sh - (f->lh * s) / 1024) / 2;
  f->tfd = open_touch(f);
  f->first = 1;
  debug(DEBUG_INFO, "KINDLE", "screen %dx%d bpp %d stride %d, logical %dx%d scale %d/1024 at %d,%d",
    f->sw, f->sh, f->bpp, f->stride, f->lw, f->lh, f->scale, f->ox, f->oy);

  // clear the whole framebuffer to white (refreshed with the first frame)
  { int y; for (y = 0; y < f->sh; y++) xmemset(f->fbp + (size_t)y * f->stride, f->inverted ? 0x00 : 0xff, f->stride); }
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

static texture_t *window_create_texture(window_t *window, int width, int height) {
  texture_t *t = xcalloc(1, sizeof(texture_t));
  if (t) {
    t->width = width;
    t->height = height;
    t->size = width * height * 2;
    t->b16 = xcalloc(1, t->size);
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

static void flush(kfb_t *f) {
  if (!f->dirty) return;
  f->cfg.is_flashing = f->first || (++f->nrefresh % 30) == 0;
  if (f->first) {
    // first frame: full-screen flash so nothing from the previous app is left
    fbink_refresh(f->fbfd, 0, 0, 0, 0, &f->cfg);
  } else {
    fbink_refresh(f->fbfd, f->dy0, f->dx0, f->dx1 - f->dx0, f->dy1 - f->dy0, &f->cfg);
  }
  f->dirty = 0;
  f->first = 0;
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

  for (py = py0; py < py1; py++) {
    ly = ((py - f->oy) * 1024) / S;
    if (ly < y) ly = y; else if (ly >= y + h) ly = y + h - 1;
    uint16_t *src = &t->b16[(ty + ly - y) * t->width + tx];
    row = f->fbp + (size_t)py * f->stride;
    for (px = 0; px < n; px++) {
      uint8_t g = gray565(src[lxmap[px]]);
      if (f->inverted) g = 255 - g;
      switch (f->bpp) {
        case 8:  row[px0 + px] = g; break;
        case 16: ((uint16_t *)row)[px0 + px] = src[lxmap[px]]; break;
        case 32: ((uint32_t *)row)[px0 + px] = 0xff000000u | (g << 16) | (g << 8) | g; break;
      }
    }
  }
  (void)grow;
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

static int window_event2(window_t *window, int wait, int *arg1, int *arg2) {
  kfb_t *f = (kfb_t *)window;
  int ev;

  flush(f);

  // PumpkinOS expects a motion to the press position before the button down
  if (f->pending_down == 2) {
    f->pending_down = 1;
    *arg1 = 1;
    *arg2 = 0;
    return WINDOW_BUTTONDOWN;
  }

  ev = input_event(f, wait, arg1, arg2);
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

static int libkindle_scale(int pe) {
  script_int_t s;
  if (script_get_integer(pe, 0, &s) == 0) { k.scale = s; return 0; }
  return -1;
}

int libkindle_init(int pe, script_ref_t obj) {
  FBInkState st;

  xmemset(&wp, 0, sizeof(wp));
  xmemset(&k, 0, sizeof(k));
  k.tfd = -1;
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
  script_add_function(pe, obj, "scale", libkindle_scale);
  return 0;
}
