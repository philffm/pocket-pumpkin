// viewer.c: the Kindle side of the Mac: starts the emulator (OSGLUKND.c), draws its rows at twice the size,
// turns the finger into the mouse, and offers Quit below the picture. GPL-3.0 (links FBInk).
//   pumpkin-vmac EMULATOR DIRECTORY      (vMac.ROM and disk1.dsk are in DIRECTORY)
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "fbink.h"

#define MW 512
#define MH 342
static unsigned char mac[MH * MW / 8];   // 1 = black
static int fb, sw, sh, stride, ox, oy, scale;
static uint8_t *fbp;
static FBInkConfig cfg;

static int64_t ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000; }

static void fill(int x, int y, int w, int h, int c) {
  int i;
  for (i = y; i < y + h; i++) if (i >= 0 && i < sh) memset(fbp + (size_t)i * stride + x, c, w);
}

// the rows top..bottom of the Mac screen, scaled by a whole number so the dither patterns stay even
static void paint(int top, int bottom) {
  int x, y, k;
  for (y = top; y < bottom; y++) {
    uint8_t *line = fbp + (size_t)(oy + y * scale) * stride + ox;
    for (x = 0; x < MW; x++) memset(line + x * scale, (mac[y * (MW / 8) + x / 8] >> (7 - x % 8)) & 1 ? 0 : 255, scale);
    for (k = 1; k < scale; k++) memcpy(line + (size_t)k * stride, line, MW * scale);
  }
}

static int qx, qy, qw, qh;   // the Quit button
static void quitButton(void) {
  static const unsigned char g[4][7] = { { 14, 17, 17, 17, 21, 18, 13 }, { 17, 17, 17, 17, 17, 17, 14 },
    { 14, 4, 4, 4, 4, 4, 14 }, { 31, 4, 4, 4, 4, 4, 4 } };   // QUIT
  int u = 8, i, r, c, x;
  qw = 260; qh = 110; qx = (sw - qw) / 2; qy = sh - qh - 40;
  fill(qx, qy, qw, qh, 0); fill(qx + 6, qy + 6, qw - 12, qh - 12, 255);
  x = qx + (qw - 23 * u) / 2;
  for (i = 0; i < 4; i++, x += 6 * u)
    for (r = 0; r < 7; r++) for (c = 0; c < 5; c++) if (g[i][r] & (16 >> c)) fill(x + c * u, qy + (qh - 7 * u) / 2 + r * u, u, u, 0);
}

static void refresh(int y, int h, int x, int w, int full) {
  cfg.wfm_mode = full ? WFM_GC16 : WFM_DU;
  cfg.is_flashing = full;
  fbink_refresh(fb, y, x, w, h, &cfg);
}

static int openTouch(int *xmin, int *xmax, int *ymin, int *ymax) {
  char dev[32];
  int i, fd;
  for (i = 0; i < 10; i++) {
    struct input_absinfo ax, ay;
    snprintf(dev, sizeof(dev), "/dev/input/event%d", i);
    if ((fd = open(dev, O_RDONLY | O_NONBLOCK)) < 0) continue;
    if (ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), &ax) == 0 && ax.maximum > 0 && ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), &ay) == 0 && ay.maximum > 0) {
      *xmin = ax.minimum; *xmax = ax.maximum; *ymin = ay.minimum; *ymax = ay.maximum;
      ioctl(fd, EVIOCGRAB, 1);
      return fd;
    }
    close(fd);
  }
  return -1;
}

int main(int argc, char **argv) {
  FBInkState st;
  int down[2], up[2], touch, xmin = 0, xmax = 1, ymin = 0, ymax = 1, pid;
  FILE *to;
  unsigned char in[5 + sizeof(mac)];
  size_t have = 0;
  int rx = 0, ry = 0, finger = 0, pending = 0, held = 0, lastx = -100, lasty = -100;
  int64_t pressAt = 0, releaseAt = 0, lastUp = 0, lastDraw = 0, lastClean = 0;
  int dirtyTop = MH, dirtyBottom = 0, changes = 0;

  if (argc != 3) { fprintf(stderr, "usage: pumpkin-vmac EMULATOR DIRECTORY\n"); return 2; }
  cfg.is_quiet = true;
  if ((fb = fbink_open()) < 0 || fbink_init(fb, &cfg) < 0) { fprintf(stderr, "FBInk init failed\n"); return 1; }
  fbink_get_state(&cfg, &st);
  { size_t len; fbp = fbink_get_fb_pointer(fb, &len); }
  sw = st.screen_width; sh = st.screen_height; stride = st.scanline_stride;
  if (!fbp || st.bpp != 8) { fprintf(stderr, "needs an 8 bit frame buffer\n"); return 1; }
  scale = sw / MW < 1 ? 1 : sw / MW;
  if (MW * scale > sw || MH * scale + 200 > sh) { fprintf(stderr, "screen too small\n"); return 1; }
  ox = (sw - MW * scale) / 2; oy = (sh - MH * scale) / 3;
  fill(0, 0, sw, sh, 255);
  fill(ox - 4, oy - 4, MW * scale + 8, MH * scale + 8, 0);
  paint(0, MH);
  quitButton();
  refresh(0, 0, 0, 0, 1);

  signal(SIGPIPE, SIG_IGN);
  if (pipe(down) || pipe(up)) return 1;
  if ((pid = fork()) == 0) {
    dup2(down[0], 0); dup2(up[1], 1);
    close(down[0]); close(down[1]); close(up[0]); close(up[1]);
    if (chdir(argv[2])) _exit(126);
    execl(argv[1], argv[1], (char *)NULL);
    _exit(127);
  }
  close(down[0]); close(up[1]);
  to = fdopen(down[1], "w");
  fcntl(up[0], F_SETFL, O_NONBLOCK);
  touch = openTouch(&xmin, &xmax, &ymin, &ymax);
  if (touch < 0) { fprintf(stderr, "no touch screen: leaving, there would be no way out\n"); fclose(to); waitpid(pid, NULL, 0); return 1; }

  for (;;) {
    struct pollfd p[2] = { { up[0], POLLIN, 0 }, { touch, POLLIN, 0 } };
    struct input_event ev;
    int64_t now;
    int n, quit = 0;
    poll(p, 2, 20);
    // the picture: take everything that is there, draw at most every 100 ms
    while ((n = read(up[0], in + have, have < 5 ? 5 - have : 5 + (size_t)(((in[3] << 8 | in[4]) - (in[1] << 8 | in[2])) * (MW / 8)) - have)) > 0) {
      int top, bottom;
      have += n;
      if (have < 5) continue;
      top = in[1] << 8 | in[2]; bottom = in[3] << 8 | in[4];
      if (in[0] != 'F' || top >= bottom || bottom > MH) { n = 0; break; }
      if (have < 5 + (size_t)(bottom - top) * (MW / 8)) continue;
      memcpy(mac + top * (MW / 8), in + 5, (size_t)(bottom - top) * (MW / 8));
      if (top < dirtyTop) dirtyTop = top;
      if (bottom > dirtyBottom) dirtyBottom = bottom;
      have = 0;
    }
    if (n == 0) break;   // the emulator has ended (the Mac was shut down)
    now = ms();
    while (touch >= 0 && read(touch, &ev, sizeof(ev)) == sizeof(ev)) {
      if (ev.type == EV_ABS && ev.code == ABS_MT_POSITION_X) rx = ev.value;
      else if (ev.type == EV_ABS && ev.code == ABS_MT_POSITION_Y) ry = ev.value;
      else if (ev.type == EV_ABS && ev.code == ABS_MT_TRACKING_ID) finger = ev.value >= 0;
      else if (ev.type == EV_KEY && ev.code == BTN_TOUCH) finger = ev.value != 0;
      else if (ev.type == EV_SYN && ev.code == SYN_REPORT) {
        int px = (int)((int64_t)(rx - xmin) * sw / (xmax - xmin + 1)), py = (int)((int64_t)(ry - ymin) * sh / (ymax - ymin + 1));
        if (finger && !held && px >= qx && px < qx + qw && py >= qy && py < qy + qh) quit = 1;
        else if (finger) {
          int mx = (px - ox) / scale, my = (py - oy) / scale;
          // a second tap close by and soon after lands on the first, so that it counts as a double click
          if (!held && now - lastUp < 700 && abs(mx - lastx) < 8 && abs(my - lasty) < 8) { mx = lastx; my = lasty; }
          if (!held) { held = 1; lastx = mx; lasty = my; pressAt = now + 60; pending = 1; releaseAt = 0; }
          fprintf(to, "m %d %d\n", mx, my);   // the mouse gets there first, the button follows
        } else if (held) {
          held = 0; lastUp = now;
          releaseAt = pending ? pressAt + 80 : now;
        }
      }
    }
    if (pending && now >= pressAt) { fputs("d\n", to); pending = 0; }
    if (releaseAt && !pending && now >= releaseAt) { fputs("u\n", to); releaseAt = 0; }
    if (quit) { fputs("q\n", to); fflush(to); break; }
    fflush(to);
    if (dirtyBottom > dirtyTop && now - lastDraw >= 100) {
      paint(dirtyTop, dirtyBottom);
      changes += dirtyBottom - dirtyTop;
      // a clean redraw now and then, against ghosting
      if (changes > 6 * MH && now - lastClean > 20000) { refresh(oy, MH * scale, ox, MW * scale, 1); changes = 0; lastClean = now; }
      else refresh(oy + dirtyTop * scale, (dirtyBottom - dirtyTop) * scale, ox, MW * scale, 0);
      dirtyTop = MH; dirtyBottom = 0; lastDraw = now;
    }
  }
  fclose(to);   // end of file: the emulator closes its disks
  { int i; for (i = 0; i < 40 && waitpid(pid, NULL, WNOHANG) == 0; i++) usleep(100000);
    if (i == 40) { kill(pid, SIGKILL); waitpid(pid, NULL, 0); } }
  if (touch >= 0) ioctl(touch, EVIOCGRAB, 0);
  fill(0, 0, sw, sh, 255);
  refresh(0, 0, 0, 0, 1);
  return 0;
}
