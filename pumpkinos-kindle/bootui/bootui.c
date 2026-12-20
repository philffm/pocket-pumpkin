// bootui: the start screen of PumpkinOS on Kindle (kindle-palmos), drawn before Palm OS shows Home.
// A 90s power-on self test in a pixel font. With -t it stops at STYLUS for a touch test: three targets
// to tap (the first start after an install). Then it prints LOADING APPLICATIONS with a bar and goes
// to the background, where the bar keeps moving until Palm OS takes the screen: libkindle sends
// SIGTERM, bootui fills the bar, greets by the local time (GOOD MORNING. ... HELLO, NIGHT OWL.) and exits.
//
//   bootui [-t] [-d] [-v VERSION]      -t touch test, -d dark mode (white on black)
//   bootui [-d] -u VERSION [FILE]      software update: Diskette installs VERSION. The bar follows the percent
//                                      in FILE until it reads 100 (run.sh's unpacking writes it); without FILE
//                                      it fills by itself (the update is already unpacked). Then it exits.
//   bootui [-d] -m                     asks "mount the drive?" over what is on screen and puts the screen back.
//                                      Exit 0 = mount, 1 = not now (or no answer in 30 s). usb.sh runs it.
//
// Built with -DSIM for the desktop: refreshes are saved as PGM in $BOOTUI_SIM, taps come from $SIM_TAPS.
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/types.h>
#include <time.h>
#include <sys/time.h>
#include <sys/select.h>
#include "font8x16.h"
#include "scrturn.h"
#ifndef SIM
#include <sys/ioctl.h>
#include <linux/input.h>
#include "fbink.h"
#endif

static int W, H, stride, bpp, inverted, dark;
static uint8_t *fb;
#ifndef SIM
static int fbfd = -1, tfd = -1, xmin, xmax, ymin, ymax;
static FBInkConfig cfg;
#endif

// ------------------------------------------------------------------ drawing (gray: 0 black .. 255 white)
static void put(int x, int y, uint8_t g) {
  if (x < 0 || y < 0 || x >= W || y >= H) return;
  turn_point(&x, &y);
  if (dark) g = 255 - g;
  if (inverted) g = 255 - g;
  if (bpp == 8) fb[(size_t)y * stride + x] = g;
  else if (bpp == 16) ((uint16_t *)(fb + (size_t)y * stride))[x] = (uint16_t)(((g >> 3) << 11) | ((g >> 2) << 5) | (g >> 3));
  else ((uint32_t *)(fb + (size_t)y * stride))[x] = 0xff000000u | (g << 16) | (g << 8) | g;
}
static void fillr(int x0, int y0, int x1, int y1, uint8_t g) { int x, y; for (y = y0; y < y1; y++) for (x = x0; x < x1; x++) put(x, y, g); }

#define S 3                 // one font pixel = 3x3 screen pixels: 24x48 per character
#define CW (8 * S)
#define LH 58               // line pitch
#define MX 48               // left margin
#define TOP 72
static void glyph(int c, int x, int y) {
  int r, b;
  if (c < 32 || c > 126) c = '?';
  for (r = 0; r < 16; r++) for (b = 0; b < 8; b++)
    if (font8x16[c - 32][r] & (0x80 >> b)) fillr(x + b * S, y + r * S, x + b * S + S, y + r * S + S, 0);
}
static void text(const char *s, int x, int y) { for (; *s; s++, x += CW) glyph((unsigned char)*s, x, y); }

// ------------------------------------------------------------------ refresh and touch
#ifdef SIM
static int simn;
static void refresh(int x0, int y0, int x1, int y1, int flash) {
  char p[256];
  const char *d = getenv("BOOTUI_SIM");
  FILE *f;
  int y;
  (void)x0; (void)y0; (void)x1; (void)y1; (void)flash;
  snprintf(p, sizeof(p), "%s/frame_%03d.pgm", d ? d : "/tmp", simn++);
  if ((f = fopen(p, "wb")) == NULL) return;
  fprintf(f, "P5\n%d %d\n255\n", pw, ph);
  for (y = 0; y < ph; y++) fwrite(fb + (size_t)y * stride, 1, pw, f);
  fclose(f);
}
static FILE *taps;
static int open_screen(void) {
  W = 1072; H = 1448; stride = W; bpp = 8; inverted = 0;
  fb = malloc((size_t)W * H);
  turn_init(&W, &H, turn_read());
  taps = getenv("SIM_TAPS") ? fopen(getenv("SIM_TAPS"), "r") : NULL;
  return fb ? 0 : -1;
}
static int wait_tap(int *x, int *y, int ms) {
  int d;
  char line[64];
  if (!taps || !fgets(line, sizeof(line), taps) || sscanf(line, "%d %d %d", &d, x, y) != 3) { usleep(ms * 1000); return 0; }
  usleep(d * 1000);
  turn_back(x, y);
  return 1;
}
#else
static void refresh(int x0, int y0, int x1, int y1, int flash) {
  cfg.is_flashing = flash;
  cfg.wfm_mode = flash ? WFM_AUTO : WFM_DU;
  if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > W) x1 = W; if (y1 > H) y1 = H;
  turn_box(&x0, &y0, &x1, &y1);
  fbink_refresh(fbfd, y0, x0, x1 - x0, y1 - y0, &cfg);
}
static int open_screen(void) {
  FBInkState st;
  size_t len;
  char dev[32];
  int i, fd;
  memset(&cfg, 0, sizeof(cfg));
  cfg.is_quiet = 1;
  if ((fbfd = fbink_open()) < 0 || fbink_init(fbfd, &cfg) < 0) return -1;
  fbink_get_state(&cfg, &st);
  W = st.screen_width; H = st.screen_height; bpp = st.bpp; stride = st.scanline_stride; inverted = st.inverted_grayscale;
  fb = fbink_get_fb_pointer(fbfd, &len);
  turn_init(&W, &H, turn_read());
  for (i = 0; i < 10; i++) {   // the touchscreen: the input device with multitouch positions
    struct input_absinfo ax, ay;
    snprintf(dev, sizeof(dev), "/dev/input/event%d", i);
    if ((fd = open(dev, O_RDONLY | O_NONBLOCK)) < 0) continue;
    if (ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), &ax) == 0 && ax.maximum > 0 && ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), &ay) == 0 && ay.maximum > 0) {
      xmin = ax.minimum; xmax = ax.maximum; ymin = ay.minimum; ymax = ay.maximum; tfd = fd; break;
    }
    close(fd);
  }
  return fb ? 0 : -1;
}
static int wait_tap(int *x, int *y, int ms) {   // a finger lifted: 1 with its position; 0 after ms
  static int rx, ry, down;
  struct input_event ev;
  struct timeval tv;
  fd_set fds;
  if (tfd < 0) { usleep(ms * 1000); return 0; }
  for (;;) {
    while (read(tfd, &ev, sizeof(ev)) == sizeof(ev)) {
      if (ev.type == EV_ABS && (ev.code == ABS_MT_POSITION_X || ev.code == ABS_X)) rx = ev.value;
      else if (ev.type == EV_ABS && (ev.code == ABS_MT_POSITION_Y || ev.code == ABS_Y)) ry = ev.value;
      else if ((ev.type == EV_ABS && ev.code == ABS_MT_TRACKING_ID) || (ev.type == EV_KEY && ev.code == BTN_TOUCH)) {
        int d = ev.type == EV_KEY ? ev.value != 0 : ev.value >= 0;
        if (down && !d) {
          *x = (int)((int64_t)(rx - xmin) * pw / (xmax - xmin + 1));
          *y = (int)((int64_t)(ry - ymin) * ph / (ymax - ymin + 1));
          turn_back(x, y);
          down = 0;
          return 1;
        }
        down = d;
      }
    }
    FD_ZERO(&fds); FD_SET(tfd, &fds);
    tv.tv_sec = ms / 1000; tv.tv_usec = (ms % 1000) * 1000;
    if (select(tfd + 1, &fds, NULL, NULL, &tv) <= 0) return 0;
  }
}
#endif

// ------------------------------------------------------------------ the self test
static int line;                       // next line number
static int ly(int n) { return TOP + n * LH; }
static void say(const char *s) {       // a new line, typed out with a short pause
  int y = ly(line++);
  text(s, MX, y);
  refresh(MX, y, W, y + 16 * S, 0);
  usleep(220000);
}
static void sayAt(int n, const char *s) {   // rewrite a line
  int y = ly(n);
  fillr(MX, y, W, y + 16 * S, 255);
  text(s, MX, y);
  refresh(MX, y, W, y + 16 * S, 0);
}
static void cursor(int n, int on) {
  int y = ly(n);
  fillr(MX, y + 4 * S, MX + CW - S, y + 15 * S, on ? 0 : 255);
  refresh(MX, y, MX + CW, y + 16 * S, 0);
}
static int barLine, barN;
static void bar(int n) {               // [################], 16 steps
  char s[24];
  int i;
  s[0] = '[';
  for (i = 0; i < 16; i++) s[i + 1] = i < n ? '#' : '.';
  s[17] = ']'; s[18] = 0;
  sayAt(barLine, s);
  barN = n;
}

// a crosshair target, a box around it once hit, and a pixel stylus pointing at it
static void target(int cx, int cy, int hit, int stylus) {
  int t = 6, r = 36;
  fillr(cx - r, cy - t / 2, cx + r, cy + t / 2 + 1, 0);
  fillr(cx - t / 2, cy - r, cx + t / 2 + 1, cy + r, 0);
  if (hit) {
    fillr(cx - 22, cy - 22, cx + 22, cy - 14, 0); fillr(cx - 22, cy + 14, cx + 22, cy + 22, 0);
    fillr(cx - 22, cy - 22, cx - 14, cy + 22, 0); fillr(cx + 14, cy - 22, cx + 22, cy + 22, 0);
  }
  if (stylus) {   // a diagonal pen, 8 px blocks, tip next to the cross
    static const char *pen[] = { "....##", "...#.#", "..#.#.", ".#.#..", "#.#...", "##...." };
    int i, j, x0 = cx + 12, y0 = cy - 60;
    for (i = 0; i < 6; i++) for (j = 0; j < 6; j++) if (pen[i][j] == '#') fillr(x0 + j * 8, y0 + i * 8, x0 + j * 8 + 8, y0 + i * 8 + 8, 0);
  } else {
    fillr(cx + 12, cy - 60, cx + 60, cy - 12, 255);
  }
  refresh(cx - r, cy - 64, cx + 64, cy + r, 0);
}
static int touchTest(void) {           // 1 when all three were tapped
  int side = W > H;   // the screen on its side has less room below the text
  int pts[3][2] = { { 160, side ? 700 : 940 }, { W - 160, side ? 970 : 1340 }, { W / 2, side ? 840 : 1140 } };
  const char *msg[3] = { "TAP THE CROSS", "AND THIS ONE", "AND THE MIDDLE" };
  int i, x, y, ok = 1, msgY = side ? 560 : 800;
  for (i = 0; i < 3; i++) {
    fillr(0, msgY, W, msgY + 16 * S, 255);
    text(msg[i], (W - (int)strlen(msg[i]) * CW) / 2, msgY);
    refresh(0, msgY, W, msgY + 16 * S, 0);
    target(pts[i][0], pts[i][1], 0, 1);
    if (!wait_tap(&x, &y, 20000)) { ok = 0; break; }   // nobody there: go on without
    target(pts[i][0], pts[i][1], 1, 0);
  }
  fillr(0, msgY, W, H, 255);
  refresh(0, msgY, W, H, 0);
  return ok;
}

static volatile sig_atomic_t done;
static int unlinked;
static void onterm(int s) { (void)s; done = 1; }

static long readNum(const char *path, const char *key) {   // a number from a /proc or /sys file
  char l[128];
  long v = -1;
  FILE *f = fopen(path, "r");
  if (!f) return -1;
  while (fgets(l, sizeof(l), f)) {
    char *p = key ? strstr(l, key) : l;
    if (p) { p += key ? strlen(key) : 0; while (*p == ' ' || *p == ':' || *p == '\t') p++; v = atol(p); break; }
  }
  fclose(f);
  return v;
}

// ------------------------------------------------------------------ software update: Diskette at work
// Diskette, the floppy from Intro, 16x16 pixels: . white, # black, + gray (the metal shutter)
static const char *disk[16] = {
  "##############..",
  "#..+++++++++#.#.",
  "#..++##+++++#..#",
  "#..++##+++++#..#",
  "#..+++++++++#..#",
  "#..#########...#",
  "#..............#",
  "#..............#",
  "#.############.#",
  "#.#..........#.#",
  "#.#.########.#.#",
  "#.#..........#.#",
  "#.#.######...#.#",
  "#.#..........#.#",
  "#.############.#",
  "################",
};
static void floppy(int x, int y, int px) {
  int i, j;
  for (j = 0; j < 16; j++)
    for (i = 0; i < 16; i++) {
      char c = disk[j][i];
      if (c != '.') fillr(x + i * px, y + j * px, x + (i + 1) * px, y + (j + 1) * px, c == '#' ? 0 : 150);
    }
}
static void centered(const char *t, int y) {
  int x = (W - (int)strlen(t) * CW) / 2;
  fillr(0, y, W, y + 16 * S, 255);
  text(t, x, y);
  refresh(0, y, W, y + 16 * S, 0);
}
static int readPct(const char *path) {
  FILE *f = fopen(path, "r");
  int p = -1;
  if (f) { if (fscanf(f, "%d", &p) != 1) p = -1; fclose(f); }
  return p;
}
static void updateScreen(const char *version, const char *file) {
  char s[48];
  int px = 14, fy = H / 2 - 16 * px - 40, by = H / 2 + 60, bx0 = W / 2 - 300, bx1 = W / 2 + 300, pct = 0, shown = -1, i;
  fillr(0, 0, W, H, 255);
  refresh(0, 0, W, H, 1);
  floppy(W / 2 - 8 * px, fy, px);
  refresh(0, fy, W, fy + 16 * px, 0);
  snprintf(s, sizeof(s), "INSTALLING %s", version);
  centered(s, by - 90);
  fillr(bx0, by, bx1, by + 6, 0); fillr(bx0, by + 42, bx1, by + 48, 0);   // the bar's frame
  fillr(bx0, by, bx0 + 6, by + 48, 0); fillr(bx1 - 6, by, bx1, by + 48, 0);
  refresh(bx0, by, bx1, by + 48, 0);
  centered("YOUR DATA STAYS PUT.", by + 90);
  for (i = 0; i < 1500 && pct < 100; i++) {   // at most 10 minutes
    if (file) { int p = readPct(file); if (p > pct) pct = p > 100 ? 100 : p; }
    else pct += 7;
    if (pct > 100) pct = 100;
    if (pct != shown) {
      int x = bx0 + 12 + (bx1 - bx0 - 24) * pct / 100;
      fillr(bx0 + 12, by + 12, x, by + 36, 0);
      refresh(bx0, by, bx1, by + 48, 0);
      shown = pct;
    }
    usleep(file ? 400000 : 90000);
  }
  centered("DONE. STARTING AGAIN.", by + 90);
  usleep(900000);
}

// ------------------------------------------------------------------ a cable went in: mount the drive?
static void frame(int x0, int y0, int x1, int y1, int t) {
  fillr(x0, y0, x1, y0 + t, 0); fillr(x0, y1 - t, x1, y1, 0); fillr(x0, y0, x0 + t, y1, 0); fillr(x1 - t, y0, x1, y1, 0);
}
static void label(const char *s, int cx, int y) { text(s, cx - (int)strlen(s) * CW / 2, y); }
static int askMount(void) {   // a Palm alert: title bar, two lines, two buttons
  const int x0 = 60, x1 = W - 60, y0 = H / 2 - 210, y1 = H / 2 + 210;
  const int by0 = y1 - 130, by1 = y1 - 40, a0 = x0 + 40, a1 = W / 2 - 20, b0 = W / 2 + 20, b1 = x1 - 40;
  size_t len = (size_t)stride * ph;
  uint8_t *save = malloc(len);
  int x, y, answer = 1, d = dark;
  time_t until = time(NULL) + 30;
  if (!save) return 1;
  memcpy(save, fb, len);
#ifndef SIM
  // the taps are ours: the app underneath must not get them (stderr goes to usb.log)
  if (tfd < 0) fprintf(stderr, "usbask: no touchscreen found\n");
  else if (ioctl(tfd, EVIOCGRAB, 1) != 0) perror("usbask: touch grab");
#endif
  signal(SIGTERM, onterm);
  fillr(x0, y0, x1, y1, 255);
  frame(x0, y0, x1, y1, 5);
  fillr(x0, y0, x1, y0 + 84, 0);
  dark = !d; label("Cable plugged in", W / 2, y0 + 18); dark = d;   // white on the title bar
  label("Mount the Kindle drive?", W / 2, y0 + 124);
  label("Palm OS closes until then.", W / 2, y0 + 190);
  frame(a0, by0, a1, by1, 4); label("Mount", (a0 + a1) / 2, by0 + 21);
  frame(b0, by0, b1, by1, 4); label("Not now", (b0 + b1) / 2, by0 + 21);
  refresh(x0, y0, x1, y1, 1);
  while (!done && time(NULL) < until) {
    if (!wait_tap(&x, &y, 1000)) continue;
    if (y < by0 - 20 || y > by1 + 20) continue;
    if (x >= a0 && x < a1) { answer = 0; break; }
    if (x >= b0 && x < b1) break;
  }
  if (answer == 0) {
    fillr(x0 + 5, y0 + 84, x1 - 5, y1 - 5, 255);
    label("Closing Palm OS...", W / 2, y0 + 190);
    refresh(x0, y0, x1, y1, 1);
  } else {
    memcpy(fb, save, len);
    refresh(x0, y0, x1, y1, 1);
  }
#ifndef SIM
  usleep(200000);   // a finger still on the glass stays with us
  if (tfd >= 0) ioctl(tfd, EVIOCGRAB, 0);
#endif
  free(save);
  return answer;
}

int main(int argc, char **argv) {
  char s[64];
  const char *version = "0.13";
  int i, test = 0, mem, mhz, n;
  for (i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "-t")) test = 1;
    else if (!strcmp(argv[i], "-d")) dark = 1;
    else if (!strcmp(argv[i], "-v") && i + 1 < argc) version = argv[++i];
    else if (!strcmp(argv[i], "-m")) return open_screen() < 0 ? 1 : askMount();
    else if (!strcmp(argv[i], "-u") && i + 1 < argc) {
      const char *v = argv[++i], *file = i + 1 < argc ? argv[i + 1] : NULL;
      if (open_screen() < 0) return 1;
      updateScreen(v, file);
      return 0;
    }
  }
  if (open_screen() < 0) return 1;
  fillr(0, 0, W, H, 255);
  refresh(0, 0, W, H, 1);

  snprintf(s, sizeof(s), "POCKET ORGANIZER BIOS %s", version); say(s);
  say("(C) 1996-2026 NOBODY IN PARTICULAR");
  line++;
  mhz = (int)(readNum("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq", NULL) / 1000);
  if (mhz > 0) snprintf(s, sizeof(s), "CPU ........ ARM %d MHZ OK", mhz); else snprintf(s, sizeof(s), "CPU ........ ARM OK");
  say(s);
  mem = (int)readNum("/proc/meminfo", "MemTotal");
  n = line++;
  for (i = 1; i <= 4; i++) {   // the memory count, the way old PCs did it
    snprintf(s, sizeof(s), "MEMORY ..... %dK%s", mem > 0 ? mem * i / 4 : 0, i == 4 ? " OK" : "");
    sayAt(n, s);
    usleep(160000);
  }
  snprintf(s, sizeof(s), "SCREEN ..... %dX%d PAPER", W, H); say(s);
  n = line++;
  if (test) {
    sayAt(n, "STYLUS ..... TAP THE TARGETS");
    sayAt(n, touchTest() ? "STYLUS ..... FINGER DETECTED" : "STYLUS ..... SKIPPED");
  } else {
    sayAt(n, "STYLUS ..... READY");
  }
  usleep(200000);
  line++;
  say("LOADING APPLICATIONS");
  barLine = line++;
  bar(0);

  // Palm OS starts now: keep the bar moving in the background until libkindle asks us to finish
  // The pid file is written by the parent, before run.sh can start Palm OS: libkindle looks for it as
  // soon as Palm OS opens the screen, and a file written later by the child could come too late (the
  // bar then kept drawing over Home).
  {
    pid_t child = fork();
    if (child > 0) {
      FILE *f = fopen("/tmp/bootui.pid", "w");
      if (f) { fprintf(f, "%d\n", (int)child); fclose(f); }
      return 0;
    }
    if (child < 0) return 0;
  }
  setsid();
  signal(SIGTERM, onterm);
  for (i = 0; !done && i < 150; i++) {   // at most 60 s
    usleep(400000);
    if (access("/tmp/bootui.pid", F_OK) != 0) { unlinked = 1; break; }   // Palm OS has the screen
    if (!done && barN < 14 && i % 2 == 1) bar(barN + 1);
    if (!done) cursor(line, i % 2 == 0);
  }
  if (unlinked) return 0;   // don't draw over Palm OS
  cursor(line, 0);
  bar(16);
  line++;
  {   // greeting by the local time of day (run.sh exports the Kindle's TZ)
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    int h = tm ? tm->tm_hour : 9;
    say(h >= 4 && h < 12 ? "GOOD MORNING." : h >= 12 && h < 18 ? "GOOD AFTERNOON." : h >= 18 && h < 23 ? "GOOD EVENING." : "HELLO, NIGHT OWL.");
  }
  usleep(500000);
  unlink("/tmp/bootui.pid");
  return 0;
}
