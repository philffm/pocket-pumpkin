// viewer.c: the Mac full screen. The Mac app's helper (mac.sh) freezes Palm OS and runs this on the Mac that is
// already running: it takes over the emulator's two pipes (OSGLUKND.c), draws the picture sideways (the Kindle turned
// onto its long edge) across the whole width, turns the finger and a Bluetooth mouse into the Mac's mouse, and leaves
// on "Back" below the picture, a right click or the power button. GPL-3.0 (links FBInk).
//   pumpkin-vmac PIPEDIR 90|270 EMULATOR_PID
// PIPEDIR has mac.out, mac.in and mac.keep (the picture and a half-read piece, as apps/Mac/mac.c keeps them).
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
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include "fbink.h"

#define MW 512
#define MH 342
static unsigned char mac[MH * MW / 8];   // 1 = black
// sw, sh: the panel, upright. Everything is laid out on the turned screen, sh wide and sw high.
static int fb, sw, sh, stride, ox, oy, dw, dh, turn = 90;
static uint8_t *fbp;
static FBInkConfig cfg;

static int64_t ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000; }

// a point of the turned screen in the panel's memory (as libkindle/turn.h has it)
static uint8_t *at(int x, int y) { return turn == 90 ? fbp + (size_t)x * stride + (sw - 1 - y) : fbp + (size_t)(sh - 1 - x) * stride + y; }

static void fill(int x, int y, int w, int h, int c) {
  int i, j;
  for (i = y; i < y + h; i++) if (i >= 0 && i < sw) for (j = x; j < x + w; j++) if (j >= 0 && j < sh) *at(j, i) = c;
}

// the rows top..bottom of the Mac screen
static void paint(int top, int bottom) {
  int x, y;
  for (y = top * dh / MH; y < (bottom * dh + MH - 1) / MH && y < dh; y++) {
    const unsigned char *row = mac + y * MH / dh * (MW / 8);
    for (x = 0; x < dw; x++) { int m = x * MW / dw; *at(ox + x, oy + y) = (row[m / 8] >> (7 - m % 8)) & 1 ? 0 : 255; }
  }
}

static int qx, qy, qw, qh;   // the Quit button
static void backButton(void) {   // small, in the bottom left corner, over whatever is there
  static const unsigned char g[4][7] = { { 30, 17, 17, 30, 17, 17, 30 }, { 14, 17, 17, 31, 17, 17, 17 },
    { 14, 17, 16, 16, 16, 17, 14 }, { 17, 18, 20, 24, 20, 18, 17 } };   // BACK
  int u = 3, i, r, c, x;
  qw = 96; qh = 45; qx = 8; qy = sw - qh - 8;
  fill(qx, qy, qw, qh, 0); fill(qx + 3, qy + 3, qw - 6, qh - 6, 255);
  x = qx + (qw - 23 * u) / 2;
  for (i = 0; i < 4; i++, x += 6 * u)
    for (r = 0; r < 7; r++) for (c = 0; c < 5; c++) if (g[i][r] & (16 >> c)) fill(x + c * u, qy + (qh - 7 * u) / 2 + r * u, u, u, 0);
}

// a part of the turned screen to the panel; w 0: all of it
static void refresh(int y, int h, int x, int w, int full) {
  cfg.wfm_mode = full ? WFM_GC16 : WFM_DU;
  cfg.is_flashing = full;
  if (!w) fbink_refresh(fb, 0, 0, 0, 0, &cfg);
  else if (turn == 90) fbink_refresh(fb, x, sw - y - h, h, w, &cfg);
  else fbink_refresh(fb, sh - x - w, y, h, w, &cfg);
}

// what our Bluetooth program hears from a mouse ("dx dy buttons wheel"), at the place Palm OS listens on when it runs
static const char *mousePath(void) { return getenv("PUMPKIN_MOUSE") ? getenv("PUMPKIN_MOUSE") : "/tmp/pumpkin-mouse"; }
static int openMouse(void) {
  struct sockaddr_un a;
  int fd = socket(AF_UNIX, SOCK_DGRAM, 0);
  if (fd < 0) return -1;
  memset(&a, 0, sizeof(a));
  a.sun_family = AF_UNIX;
  snprintf(a.sun_path, sizeof(a.sun_path), "%s", mousePath());
  unlink(a.sun_path);
  if (bind(fd, (struct sockaddr *)&a, sizeof(a)) < 0) { close(fd); return -1; }
  fcntl(fd, F_SETFL, O_NONBLOCK);
  fcntl(fd, F_SETFD, FD_CLOEXEC);
  return fd;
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

// the power button, not grabbed: Palm OS gets the same press when it goes on, and locks
static int hasKey(const unsigned long *bits, int k) { return (bits[k / (8 * sizeof(long))] >> (k % (8 * sizeof(long)))) & 1; }
static int openPower(void) {   // the Kindle's button: a power key and no letters (a keyboard may claim a power key too)
  char dev[32];
  unsigned long bits[KEY_MAX / (8 * sizeof(long)) + 1];
  int i, fd;
  for (i = 0; i < 10; i++) {
    snprintf(dev, sizeof(dev), "/dev/input/event%d", i);
    if ((fd = open(dev, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) < 0) continue;
    memset(bits, 0, sizeof(bits));
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(bits)), bits) > 0 && hasKey(bits, KEY_POWER) && !hasKey(bits, KEY_A)) return fd;
    close(fd);
  }
  return -1;
}

// the emulator is mac.sh's child: ended but not yet collected counts as gone
static int alive(int pid) {
  char path[64], line[256], *p;
  FILE *f;
  snprintf(path, sizeof(path), "/proc/%d/stat", pid);
  if (pid <= 0 || !(f = fopen(path, "r"))) return pid <= 0;
  p = fgets(line, sizeof(line), f) ? strrchr(line, ')') : NULL;
  fclose(f);
  return p && p[1] && p[2] != 'Z';
}

static volatile sig_atomic_t stop;
static void stopped(int sig) { (void)sig; stop = 1; }

// The keyboards are held while the Mac has the screen, so that nothing typed arrives in Palm OS later; their keys go to
// the Mac, each at its place on the keyboard (a US Mac keyboard; on a German one Y and Z are swapped back).
static int kbd[8], nkbd, qwertz;
static void holdKeyboards(void) {
  char dev[32];
  unsigned long bits[KEY_MAX / (8 * sizeof(long)) + 1];
  int i, fd;
  for (i = 0; i < 16; i++) {   // one we hold already refuses a second grab and is closed again
    int s;
    for (s = 0; s < nkbd && kbd[s] >= 0; s++);
    if (s == 8) break;
    snprintf(dev, sizeof(dev), "/dev/input/event%d", i);
    if ((fd = open(dev, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) < 0) continue;
    memset(bits, 0, sizeof(bits));
    // a keyboard as Palm OS knows one (kbdhid.h): letters, space and Return; a headset's buttons claim them all, not it
    char name[64] = "";
    ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name);
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(bits)), bits) > 0 && hasKey(bits, KEY_A) && hasKey(bits, KEY_Z) && hasKey(bits, KEY_SPACE) &&
        hasKey(bits, KEY_ENTER) && !strstr(name, "Media Remote") && ioctl(fd, EVIOCGRAB, 1) == 0) { kbd[s] = fd; if (s == nkbd) nkbd++; continue; }
    close(fd);   // closed, and so let go, at the end
  }
}
static int macCode(int key) {
  static const struct { short from, to; } map[] = {
    { KEY_A, 0 }, { KEY_S, 1 }, { KEY_D, 2 }, { KEY_F, 3 }, { KEY_H, 4 }, { KEY_G, 5 }, { KEY_Z, 6 }, { KEY_X, 7 }, { KEY_C, 8 }, { KEY_V, 9 },
    { KEY_B, 11 }, { KEY_Q, 12 }, { KEY_W, 13 }, { KEY_E, 14 }, { KEY_R, 15 }, { KEY_Y, 16 }, { KEY_T, 17 }, { KEY_1, 18 }, { KEY_2, 19 },
    { KEY_3, 20 }, { KEY_4, 21 }, { KEY_6, 22 }, { KEY_5, 23 }, { KEY_EQUAL, 24 }, { KEY_9, 25 }, { KEY_7, 26 }, { KEY_MINUS, 27 }, { KEY_8, 28 },
    { KEY_0, 29 }, { KEY_RIGHTBRACE, 30 }, { KEY_O, 31 }, { KEY_U, 32 }, { KEY_LEFTBRACE, 33 }, { KEY_I, 34 }, { KEY_P, 35 }, { KEY_ENTER, 36 },
    { KEY_L, 37 }, { KEY_J, 38 }, { KEY_APOSTROPHE, 39 }, { KEY_K, 40 }, { KEY_SEMICOLON, 41 }, { KEY_BACKSLASH, 42 }, { KEY_COMMA, 43 },
    { KEY_SLASH, 44 }, { KEY_N, 45 }, { KEY_M, 46 }, { KEY_DOT, 47 }, { KEY_TAB, 48 }, { KEY_SPACE, 49 }, { KEY_GRAVE, 50 }, { KEY_BACKSPACE, 51 },
    { KEY_ESC, 53 }, { KEY_LEFTMETA, 55 }, { KEY_RIGHTMETA, 55 }, { KEY_LEFTCTRL, 55 }, { KEY_RIGHTCTRL, 55 }, { KEY_LEFTSHIFT, 56 },
    { KEY_RIGHTSHIFT, 56 }, { KEY_CAPSLOCK, 57 }, { KEY_LEFTALT, 58 }, { KEY_RIGHTALT, 58 }, { KEY_LEFT, 123 }, { KEY_RIGHT, 124 },
    { KEY_DOWN, 125 }, { KEY_UP, 126 },
  };
  size_t i;
  if (qwertz && (key == KEY_Y || key == KEY_Z)) key = key == KEY_Y ? KEY_Z : KEY_Y;
  for (i = 0; i < sizeof(map) / sizeof(map[0]); i++) if (map[i].from == key) return map[i].to;
  return -1;
}

int main(int argc, char **argv) {
  FBInkState st;
  int touch, power, out, xmin = 0, xmax = 1, ymin = 0, ymax = 1, emu;
  FILE *to;
  static unsigned char in[5 + sizeof(mac)];
  size_t have = 0;
  int rx = 0, ry = 0, finger = 0, pending = 0, held = 0, lastx = -100, lasty = -100;
  int64_t pressAt = 0, releaseAt = 0, lastUp = 0, lastDraw = 0, lastClean = 0;
  int dirtyTop = MH, dirtyBottom = 0, changes = 0;
  char path[512], inPath[512], keepPath[512], saved[128];

  int mouse, mx = MW / 2, my = MH / 2, button = 0;
  if (argc != 4 && argc != 5) { fprintf(stderr, "usage: pumpkin-vmac PIPEDIR 90|270 EMULATOR_PID [qwertz]\n"); return 2; }
  qwertz = argc == 5 && !strcmp(argv[4], "qwertz");
  if (atoi(argv[2]) == 270) turn = 270;
  emu = atoi(argv[3]);
  snprintf(path, sizeof(path), "%s/mac.out", argv[1]);
  snprintf(inPath, sizeof(inPath), "%s/mac.in", argv[1]);
  snprintf(keepPath, sizeof(keepPath), "%s/mac.keep", argv[1]);
  cfg.is_quiet = true;
  if ((fb = fbink_open()) < 0 || fbink_init(fb, &cfg) < 0) { fprintf(stderr, "FBInk init failed\n"); return 1; }
  fbink_get_state(&cfg, &st);
  { size_t len; fbp = fbink_get_fb_pointer(fb, &len); }
  sw = st.screen_width; sh = st.screen_height; stride = st.scanline_stride;
  if (!fbp || st.bpp != 8) { fprintf(stderr, "needs an 8 bit frame buffer\n"); return 1; }
  // the whole width, in the Mac's own shape; Back goes in what is left below
  if (sh < MW || sw < MH + 100) { fprintf(stderr, "screen too small\n"); return 1; }
  dw = sh;
  dh = dw * MH / MW;
  if (dh > sw - 80) { dh = sw - 80; dw = dh * MW / MH; }
  ox = (sh - dw) / 2; oy = 0;

  {   // the picture the app had, with the piece it had half read
    FILE *k = fopen(keepPath, "rb");
    if (k) { if (fread(mac, 1, sizeof(mac), k) == sizeof(mac)) have = fread(in, 1, sizeof(in), k); fclose(k); }
  }
  signal(SIGPIPE, SIG_IGN);
  signal(SIGTERM, stopped); signal(SIGINT, stopped); signal(SIGHUP, stopped);
  out = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
  { int w = open(inPath, O_WRONLY | O_NONBLOCK | O_CLOEXEC); to = w >= 0 ? fdopen(w, "w") : NULL; }
  if (out < 0 || !to) { fprintf(stderr, "no Mac to attach to\n"); return 1; }
  touch = openTouch(&xmin, &xmax, &ymin, &ymax);
  if (touch < 0 && !getenv("PUMPKIN_VMAC_NOTOUCH")) { fprintf(stderr, "no touch screen: leaving, there would be no way out\n"); return 1; }
  power = openPower();
  holdKeyboards();
  // the Bluetooth program keeps sending to the same name: Palm OS's socket stands aside and comes back
  snprintf(saved, sizeof(saved), "%s.palm", mousePath());
  if (rename(mousePath(), saved) < 0) saved[0] = 0;
  mouse = openMouse();

  fill(0, 0, sh, sw, 255);
  fill(0, oy + dh, sh, 4, 0);
  paint(0, MH);
  backButton();
  refresh(0, 0, 0, 0, 1);

  for (;;) {
    struct pollfd p[12] = { { out, POLLIN, 0 }, { touch, POLLIN, 0 }, { mouse, POLLIN, 0 }, { power, POLLIN, 0 } };
    struct input_event ev;
    int64_t now;
    int n, quit = 0;
    { int k; for (k = 0; k < 8; k++) p[4 + k] = (struct pollfd){ k < nkbd ? kbd[k] : -1, POLLIN, 0 }; }
    poll(p, 12, 20);
    {   // the keys
      int k, code;
      static int64_t looked;
      if (ms() - looked > 2000) { looked = ms(); holdKeyboards(); }
      for (k = 0; k < nkbd; k++) {
        ssize_t got;
        while ((got = read(kbd[k], &ev, sizeof(ev))) == sizeof(ev))
          if (ev.type == EV_KEY && ev.value != 2 && (code = macCode(ev.code)) >= 0) fprintf(to, "k %d %d\n", code, ev.value);
        if (got < 0 && errno == ENODEV) { close(kbd[k]); kbd[k] = -1; }   // the keyboard went
      }
    }
    // the picture: take everything that is there, draw at most every 100 ms
    while ((n = read(out, in + have, have < 5 ? 5 - have : 5 + (size_t)(((in[3] << 8 | in[4]) - (in[1] << 8 | in[2])) * (MW / 8)) - have)) > 0) {
      int top, bottom;
      have += n;
      if (have < 5) continue;
      top = in[1] << 8 | in[2]; bottom = in[3] << 8 | in[4];
      if (in[0] != 'F' || top >= bottom || bottom > MH) { have = 0; break; }
      if (have < 5 + (size_t)(bottom - top) * (MW / 8)) continue;
      memcpy(mac + top * (MW / 8), in + 5, (size_t)(bottom - top) * (MW / 8));
      if (top < dirtyTop) dirtyTop = top;
      if (bottom > dirtyBottom) dirtyBottom = bottom;
      have = 0;
    }
    if (stop || !alive(emu)) break;
    while (power >= 0 && read(power, &ev, sizeof(ev)) == sizeof(ev))
      if (ev.type == EV_KEY && ev.code == KEY_POWER && ev.value == 1) quit = 1;
    now = ms();
    while (touch >= 0 && read(touch, &ev, sizeof(ev)) == sizeof(ev)) {
      if (ev.type == EV_ABS && ev.code == ABS_MT_POSITION_X) rx = ev.value;
      else if (ev.type == EV_ABS && ev.code == ABS_MT_POSITION_Y) ry = ev.value;
      else if (ev.type == EV_ABS && ev.code == ABS_MT_TRACKING_ID) finger = ev.value >= 0;
      else if (ev.type == EV_KEY && ev.code == BTN_TOUCH) finger = ev.value != 0;
      else if (ev.type == EV_SYN && ev.code == SYN_REPORT) {
        int ux = (int)((int64_t)(rx - xmin) * sw / (xmax - xmin + 1)), uy = (int)((int64_t)(ry - ymin) * sh / (ymax - ymin + 1));
        int px = turn == 90 ? uy : sh - 1 - uy, py = turn == 90 ? sw - 1 - ux : ux;   // on the turned screen
        if (finger && !held && px < qx + qw + 40 && py >= qy - 30) quit = 1;
        else if (finger) {
          mx = (px - ox) * MW / dw; my = (py - oy) * MH / dh;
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
    {   // the mouse: its movements move the Mac's pointer, the left button is its button
      char m[48];
      int len, dx, dy, buttons, wheel;
      while (mouse >= 0 && (len = recv(mouse, m, sizeof(m) - 1, 0)) > 0) {
        m[len] = 0;
        if (sscanf(m, "%d %d %d %d", &dx, &dy, &buttons, &wheel) != 4) continue;
        mx += dx; my += dy;
        mx = mx < 0 ? 0 : mx >= MW ? MW - 1 : mx;
        my = my < 0 ? 0 : my >= MH ? MH - 1 : my;
        if (dx || dy) fprintf(to, "m %d %d\n", mx, my);
        if (buttons & 2) quit = 1;   // the Mac has one button: the other one leaves
        if ((buttons & 1) != button) {
          button = buttons & 1;
          if (button) { fputs("d\n", to); fflush(to); usleep(40000); }   // the Mac looks once a tick: a quick click stays visible to it
          else fputs("u\n", to);
        }
      }
    }
    if (pending && now >= pressAt) { fputs("d\n", to); pending = 0; }
    if (releaseAt && !pending && now >= releaseAt) { fputs("u\n", to); releaseAt = 0; }
    if (quit) break;
    fflush(to);
    if (dirtyBottom > dirtyTop && now - lastDraw >= 80) {
      paint(dirtyTop, dirtyBottom);
      changes += dirtyBottom - dirtyTop;
      // a clean redraw now and then, against ghosting
      if (changes > 6 * MH && now - lastClean > 20000) { refresh(oy, dh, ox, dw, 1); changes = 0; lastClean = now; }
      else {
        int y0 = dirtyTop * dh / MH, y1 = (dirtyBottom * dh + MH - 1) / MH;
        refresh(oy + y0, (y1 > dh ? dh : y1) - y0, ox, dw, 0);
      }
      dirtyTop = MH; dirtyBottom = 0; lastDraw = now;
    }
  }
  if (held || button) fputs("u\n", to);
  fputs("k 55 0\nk 56 0\nk 58 0\n", to);   // no modifier stays down on the Mac
  fclose(to);   // the pipe stays open in mac.sh: the Mac goes on
  close(out);
  {
    FILE *k = fopen(keepPath, "wb");
    if (k) { fwrite(mac, 1, sizeof(mac), k); fwrite(in, 1, have, k); fclose(k); }
  }
  if (touch >= 0) ioctl(touch, EVIOCGRAB, 0);
  if (mouse >= 0) { close(mouse); unlink(mousePath()); }
  if (saved[0]) rename(saved, mousePath());
  fill(0, 0, sh, sw, 255);
  refresh(0, 0, 0, 0, 1);
  return 0;
}
