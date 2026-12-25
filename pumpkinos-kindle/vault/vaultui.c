// vaultui: the screens of the Palm OS data encryption that run before Palm OS (kindle-palmos).
// It draws straight into the Kindle framebuffer (through FBInk for the refreshes) and reads the touchscreen.
//
//   vaultui unlock [-t TITLE] [-m MESSAGE] [-w SECONDS]   passphrase screen; prints the passphrase on stdout
//   vaultui new                                            choose and repeat a passphrase, with the warning
//   vaultui msg TITLE TEXT [PERCENT]                       a progress screen; returns at once
// Exit 0 with the passphrase on stdout, 1 when cancelled. The passphrase is only ever written to stdout,
// which run.sh pipes straight into `vault`.
//
// Built with -DSIM for the desktop: the framebuffer is memory, every refresh is saved as a PGM in
// $VAULTUI_SIM, and taps come from $SIM_TAPS ("delay-ms x y" per line).
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <sys/time.h>
#include <sys/select.h>
#include "font.h"
#include "../bootui/scrturn.h"
#ifndef SIM
#include <sys/ioctl.h>
#include <linux/input.h>
#include "fbink.h"
#endif

static int W, H, stride, bpp, inverted;
static uint8_t *fb;
#ifndef SIM
static int fbfd = -1, tfd = -1, xmin, xmax, ymin, ymax;
static FBInkConfig cfg;
#endif

// ------------------------------------------------------------------ drawing (gray: 0 black .. 255 white)
static uint8_t get(int x, int y) {
  uint8_t g;
  if (x < 0 || y < 0 || x >= W || y >= H) return 255;
  turn_point(&x, &y);
  if (bpp == 8) g = fb[(size_t)y * stride + x];
  else if (bpp == 16) { uint16_t p = ((uint16_t *)(fb + (size_t)y * stride))[x]; g = (uint8_t)(((p >> 5) & 0x3f) << 2); }
  else g = (uint8_t)(((uint32_t *)(fb + (size_t)y * stride))[x] >> 8);
  return inverted ? 255 - g : g;
}
static void put(int x, int y, uint8_t g) {
  if (x < 0 || y < 0 || x >= W || y >= H) return;
  turn_point(&x, &y);
  if (inverted) g = 255 - g;
  if (bpp == 8) fb[(size_t)y * stride + x] = g;
  else if (bpp == 16) ((uint16_t *)(fb + (size_t)y * stride))[x] = (uint16_t)(((g >> 3) << 11) | ((g >> 2) << 5) | (g >> 3));
  else ((uint32_t *)(fb + (size_t)y * stride))[x] = 0xff000000u | (g << 16) | (g << 8) | g;
}
static void fillr(int x0, int y0, int x1, int y1, uint8_t g) { int x, y; for (y = y0; y < y1; y++) for (x = x0; x < x1; x++) put(x, y, g); }
static void box(int x0, int y0, int x1, int y1, int t, uint8_t g) {
  fillr(x0, y0, x1, y0 + t, g); fillr(x0, y1 - t, x1, y1, g); fillr(x0, y0, x0 + t, y1, g); fillr(x1 - t, y0, x1, y1, g);
}
static void rbox(int x0, int y0, int x1, int y1, int t, uint8_t g) {   // rounded corners (radius 2t)
  int r = 3 * t, i;
  fillr(x0 + r, y0, x1 - r, y0 + t, g); fillr(x0 + r, y1 - t, x1 - r, y1, g);
  fillr(x0, y0 + r, x0 + t, y1 - r, g); fillr(x1 - t, y0 + r, x1, y1 - r, g);
  for (i = 0; i < r; i++) {   // quarter circles, drawn as short diagonal runs
    int d = r - (int)(0.5 + (double)r * (1.0 - __builtin_sqrt(1.0 - (double)(r - i) * (r - i) / ((double)r * r))));
    fillr(x0 + r - d, y0 + i, x0 + r - d + t, y0 + i + 1, g); fillr(x1 - r + d - t, y0 + i, x1 - r + d, y0 + i + 1, g);
    fillr(x0 + r - d, y1 - i - 1, x0 + r - d + t, y1 - i, g); fillr(x1 - r + d - t, y1 - i - 1, x1 - r + d, y1 - i, g);
  }
}
static int glyph_index(unsigned char c) { return c >= 32 && c < 127 ? c - 32 : c == 0xb7 ? 95 : 0; }
static int textw(const Font *f, const char *s) {
  int w = 0;
  for (; *s; s++) w += f->g[glyph_index((unsigned char)*s)].adv;
  return w;
}
static void text(const Font *f, const char *s, int x, int y, uint8_t g) {   // y = top of the line
  for (; *s; s++) {
    const Glyph *gl = &f->g[glyph_index((unsigned char)*s)];
    int r, c, bw = (gl->w + 1) / 2;
    for (r = 0; r < gl->h; r++) for (c = 0; c < gl->w; c++) {
      int a = f->data[gl->off + r * bw + c / 2];
      a = (c & 1) ? (a & 15) : (a >> 4);
      if (a) { int px = x + c, py = y + gl->top + r; uint8_t bg = get(px, py); put(px, py, (uint8_t)((bg * (15 - a) + g * a) / 15)); }
    }
    x += gl->adv;
  }
}
static void textc(const Font *f, const char *s, int cx, int y, uint8_t g) { text(f, s, cx - textw(f, s) / 2, y, g); }
static int wrap(const Font *f, const char *s, int x, int y, int w, uint8_t g) {   // returns the y below
  char line[256];
  while (*s) {
    int n = 0, last = -1;
    while (s[n] && s[n] != '\n') {
      memcpy(line, s, n + 1); line[n + 1] = 0;
      if (textw(f, line) > w) break;
      if (s[n] == ' ') last = n;
      n++;
    }
    if (s[n] && s[n] != '\n' && last > 0) n = last;
    memcpy(line, s, n); line[n] = 0;
    text(f, line, x, y, g);
    y += f->height + 6;
    s += n;
    while (*s == ' ') s++;
    if (*s == '\n') s++;
  }
  return y;
}
static void padlock(int cx, int y, int s, uint8_t g) {   // s = body width; a filled body, a thick shackle
  int t = s / 7 + 2, bh = s * 3 / 4, sw = s * 5 / 8, sh = s * 5 / 8, r;
  for (r = 0; r < t; r++) box(cx - sw / 2 + r, y + r, cx + sw / 2 - r, y + sh + t, 1, g);   // shackle (open at the bottom)
  fillr(cx - sw / 2 + t, y + t, cx + sw / 2 - t, y + sh + t, 255);
  fillr(cx - s / 2, y + sh, cx + s / 2, y + sh + bh, g);                                     // body
  fillr(cx - t / 2, y + sh + bh / 3, cx + t / 2 + 1, y + sh + bh * 2 / 3, 255);              // keyhole
}

// ------------------------------------------------------------------ refresh and touch
#ifdef SIM
static int simn;
static void refresh(int x0, int y0, int x1, int y1, int flash) {
  char p[256];
  const char *d = getenv("VAULTUI_SIM");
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
static int wait_tap(int *x, int *y, int ms) {   // 1 tap, 0 timeout
  int d;
  char line[64];
  if (!taps || !fgets(line, sizeof(line), taps) || sscanf(line, "%d %d %d", &d, x, y) != 3) { usleep(ms * 1000); if (!taps || feof(taps)) exit(3); return 0; }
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
  return fb && tfd >= 0 ? 0 : -1;
}
static int wait_tap(int *x, int *y, int ms) {   // a finger lifted: 1 with its position; 0 after ms
  static int rx, ry, down;
  struct input_event ev;
  struct timeval tv;
  fd_set fds;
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

// ------------------------------------------------------------------ keyboard
enum { K_CHAR = 1, K_SHIFT, K_SYM, K_DEL, K_SPACE, K_OK, K_SHOW, K_CANCEL, K_BACK, K_CHECK };
typedef struct { int x0, y0, x1, y1, code; char ch; char label[8]; } Key;
static Key keys[64];
static int nkeys, shift, sym, show;
static int kbTop;

static void addKey(int x0, int y0, int x1, int y1, int code, char ch, const char *label) {
  Key *k = &keys[nkeys++];
  k->x0 = x0; k->y0 = y0; k->x1 = x1; k->y1 = y1; k->code = code; k->ch = ch;
  snprintf(k->label, sizeof(k->label), "%s", label);
}

static void drawKey(Key *k, int pressed) {
  uint8_t bg = (k->code == K_OK || pressed) ? 0 : 255, fg = bg ? 0 : 255;
  fillr(k->x0, k->y0, k->x1, k->y1, 230);
  fillr(k->x0 + 3, k->y0 + 3, k->x1 - 3, k->y1 - 3, bg);
  rbox(k->x0, k->y0, k->x1, k->y1, 4, 0);
  if ((k->code == K_SHIFT && shift) || (k->code == K_SYM && sym) || (k->code == K_SHOW && show)) box(k->x0 + 9, k->y0 + 9, k->x1 - 9, k->y1 - 9, 3, 0);
  textc(k->label[1] ? &F_bold : &F_big, k->label, (k->x0 + k->x1) / 2, (k->y0 + k->y1) / 2 - (k->label[1] ? F_bold.height : F_big.height) / 2, fg);
}

static void layoutKeyboard(void) {
  static const char *lower[] = { "1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm" };
  static const char *upper[] = { "1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM" };
  static const char *syms[] = { "1234567890", "!@#$%&*()?", "-_=+;:'\"/", ".,<>[]{}~" };
  const char **rows = sym ? syms : shift ? upper : lower;
  int m = 20, g = 12, kw = (W - 2 * m - 9 * g) / 10, kh = W > H ? 86 : 108, r, i, y, x, n;
  nkeys = 0;
  kbTop = H - (5 * kh + 4 * g + 2 * m);
  y = kbTop + m;
  for (r = 0; r < 4; r++, y += kh + g) {
    n = (int)strlen(rows[r]);
    x = (W - (n * kw + (n - 1) * g)) / 2;
    if (r == 3) {   // Shift ... Del around the last row
      int side = kw * 3 / 2;
      addKey(m, y, m + side, y + kh, K_SHIFT, 0, "Shift");
      addKey(W - m - side, y, W - m, y + kh, K_DEL, 0, "Del");
    }
    for (i = 0; i < n; i++, x += kw + g) { char l[2] = { rows[r][i], 0 }; addKey(x, y, x + kw, y + kh, K_CHAR, rows[r][i], l); }
  }
  addKey(m, y, m + kw * 2 + g, y + kh, K_SYM, 0, sym ? "abc" : "#+=");
  addKey(m + 2 * (kw + g), y, m + 4 * kw + 3 * g, y + kh, K_SHOW, 0, "Show");
  addKey(m + 4 * (kw + g), y, W - m - 3 * kw - 3 * g, y + kh, K_SPACE, ' ', "space");
  addKey(W - m - 3 * kw - 2 * g, y, W - m, y + kh, K_OK, 0, "OK");
}

static void drawKeyboard(void) {
  int i;
  fillr(0, kbTop, W, H, 230);
  fillr(0, kbTop, W, kbTop + 4, 0);
  for (i = 0; i < nkeys; i++) if (keys[i].y0 >= kbTop) drawKey(&keys[i], 0);   // not the tap areas above (Cancel, check box)
}

static Key *hit(int x, int y) {
  int i;
  for (i = 0; i < nkeys; i++) if (x >= keys[i].x0 && x < keys[i].x1 && y >= keys[i].y0 && y < keys[i].y1) return &keys[i];
  return NULL;
}

// ------------------------------------------------------------------ screens
static void header(const char *title, const char *right, int cancel) {
  int th = 116;
  fillr(0, 0, W, H, 255);
  fillr(0, th - 6, W, th, 0);
  fillr(0, 14, textw(&F_big, title) + 60, th - 6, 0);
  text(&F_big, title, 28, 26, 255);
  if (cancel) {
    int w = textw(&F_bold, cancel == 2 ? "Back" : "Cancel") + 44;
    rbox(W - 24 - w, 18, W - 24, th - 20, 4, 0);
    textc(&F_bold, cancel == 2 ? "Back" : "Cancel", W - 24 - w / 2, 18 + (th - 38 - F_bold.height) / 2, 0);
    addKey(W - 24 - w, 10, W - 16, th, cancel == 2 ? K_BACK : K_CANCEL, 0, "");
  } else if (right && right[0]) text(&F_bold, right, W - 28 - textw(&F_bold, right), 40, 0);
}

static char pass[257];
static int plen;
static int fieldY;

static void drawField(const char *label) {
  int x0 = 56, x1 = W - 56, i, x;
  fillr(0, fieldY, W, fieldY + 140, 255);
  text(&F_bold, label, x0, fieldY, 0);
  fillr(x0, fieldY + 126, x1, fieldY + 132, 0);
  x = x0 + 4;
  if (show) { char t[260]; snprintf(t, sizeof(t), "%s", pass); text(&F_big, t, x, fieldY + 56, 0); x += textw(&F_big, t); }
  else for (i = 0; i < plen && x < x1 - 40; i++) { fillr(x + 6, fieldY + 80, x + 30, fieldY + 104, 0); x += 40; }
  fillr(x + 4, fieldY + 56, x + 8, fieldY + 118, 0);   // cursor
}

static void drawMsg(int y, const char *msg) {
  fillr(0, y, W, y + 2 * (F_reg.height + 6), 255);
  if (msg && msg[0]) wrap(&F_bold, msg, 56, y, W - 112, 0);
}

// a passphrase screen; returns 1 with the text in pass[], 0 cancelled, 2 back. check: the "I wrote it down"
// box must be ticked. waitUntil: OK does nothing before this time.
static int entry(const char *title, const char *right, const char *heading, const char *body, const char *label,
                 const char *msg, int cancel, int check, time_t waitUntil, int (*accept)(char *why)) {
  int x, y, checked = 0, msgY, checkY = 0, bodyY;
  char why[160];
  Key *k;
  plen = 0; pass[0] = 0; shift = sym = show = 0;
  for (;;) {   // whole screen
    nkeys = 0;
    header(title, right, cancel);
    layoutKeyboard();
    y = 130;
    if (heading) { padlock(96, y, 70, 0); text(&F_big, heading, 170, y + 20, 0); y += 120; }
    bodyY = y;
    y = wrap(&F_reg, body, 56, y, W - 112, 0) + 16;
    fieldY = y;
    drawField(label);
    msgY = fieldY + 160;
    if (check) {   // the warning box with the check box
      int bx0 = 40, bx1 = W - 40, by = msgY + 2 * (F_reg.height + 6) + 10, ty;
      ty = wrap(&F_reg, "There is no reset. If you forget it, your Palm data is gone. What is in Nextcloud comes back with the next sync.", bx0 + 30, by + 90, bx1 - bx0 - 60, 0);
      rbox(bx0, by, bx1, ty + 100, 6, 0);
      text(&F_big, "No passphrase, no data", bx0 + 30, by + 18, 0);
      checkY = ty + 20;
      box(bx0 + 30, checkY, bx0 + 90, checkY + 60, 5, 0);
      if (checked) fillr(bx0 + 44, checkY + 14, bx0 + 76, checkY + 46, 0);
      text(&F_bold, "I wrote it down", bx0 + 110, checkY + 12, 0);
      addKey(bx0 + 20, checkY - 10, bx1, checkY + 70, K_CHECK, 0, "");
    }
    drawMsg(msgY, msg);
    drawKeyboard();
    refresh(0, 0, W, H, 1);
    (void)bodyY;
    for (;;) {   // taps
      if (!wait_tap(&x, &y, 1000)) {
        if (waitUntil && time(NULL) >= waitUntil) { waitUntil = 0; drawMsg(msgY, "You can try again now."); refresh(0, msgY, W, msgY + 90, 0); }
        continue;
      }
      if ((k = hit(x, y)) == NULL) continue;
      if (k->code == K_CANCEL) return 0;
      if (k->code == K_BACK) return 2;
      if (k->code == K_CHECK) { checked = !checked; fillr(70, checkY + 5, 125, checkY + 55, 255); box(70, checkY, 130, checkY + 60, 5, 0); if (checked) fillr(84, checkY + 14, 116, checkY + 46, 0); refresh(60, checkY - 10, 140, checkY + 70, 0); continue; }
      if (k->code == K_CHAR || k->code == K_SPACE) {
        if (plen < 256) { pass[plen++] = k->ch; pass[plen] = 0; }
        if (shift && !sym) { shift = 0; layoutKeyboard(); drawKeyboard(); refresh(0, kbTop, W, H, 0); }
      } else if (k->code == K_DEL) { if (plen) pass[--plen] = 0; }
      else if (k->code == K_SHIFT) { shift = !shift; sym = 0; layoutKeyboard(); drawKeyboard(); refresh(0, kbTop, W, H, 0); continue; }
      else if (k->code == K_SYM) { sym = !sym; shift = 0; layoutKeyboard(); drawKeyboard(); refresh(0, kbTop, W, H, 0); continue; }
      else if (k->code == K_SHOW) { show = !show; drawKey(k, 0); refresh(k->x0, k->y0, k->x1, k->y1, 0); }
      else if (k->code == K_OK) {
        if (waitUntil && time(NULL) < waitUntil) { char t[64]; snprintf(t, sizeof(t), "Wait %ld s.", (long)(waitUntil - time(NULL))); drawMsg(msgY, t); refresh(0, msgY, W, msgY + 90, 0); continue; }
        if (check && !checked) { drawMsg(msgY, "Tick \"I wrote it down\" first."); refresh(0, msgY, W, msgY + 90, 0); continue; }
        why[0] = 0;
        if (!accept || accept(why)) return 1;
        drawMsg(msgY, why); refresh(0, msgY, W, msgY + 90, 0);
        continue;
      }
      drawField(label);
      refresh(0, fieldY, W, fieldY + 140, 0);
    }
  }
}

static int strength(void) {
  int lo = 0, up = 0, dg = 0, ot = 0, i, s;
  for (i = 0; i < plen; i++) {
    char c = pass[i];
    if (c >= 'a' && c <= 'z') lo = 1; else if (c >= 'A' && c <= 'Z') up = 1; else if (c >= '0' && c <= '9') dg = 1; else ot = 1;
  }
  s = plen * 5 + (lo + up + dg + ot) * 8;
  return s > 100 ? 100 : s;
}

static int acceptNew(char *why) {
  if (plen < 10) { strcpy(why, "At least 10 characters, please. A short sentence works well."); return 0; }
  return 1;
}

static char first[257];
static int acceptRepeat(char *why) {
  if (strcmp(first, pass)) { strcpy(why, "That's not the same. Type it once more, or go back."); return 0; }
  return 1;
}

static void msgScreen(const char *title, const char *body, int pct) {
  int y;
  nkeys = 0;
  header("Pocket Pumpkin", "", 0);
  padlock(W / 2, 220, 170, 0);
  textc(&F_big, title, W / 2, 500, 0);
  y = wrap(&F_reg, body, 80, 600, W - 160, 0) + 30;
  if (pct >= 0) {
    box(80, y, W - 80, y + 44, 5, 0);
    fillr(85, y + 5, 85 + (W - 170) * (pct > 100 ? 100 : pct) / 100, y + 39, 0);
  }
  refresh(0, 0, W, H, 1);
}

int main(int argc, char **argv) {
  if (argc > 1 && !strcmp(argv[1], "new")) unsetenv("PUMPKIN_ROTLAST");   // setting up: its long text needs the screen upright
  if (argc < 2 || open_screen()) { fprintf(stderr, "usage: vaultui unlock|new|msg ... (and a Kindle screen)\n"); return 1; }
  if (!strcmp(argv[1], "msg") && argc >= 4) { msgScreen(argv[2], argv[3], argc > 4 ? atoi(argv[4]) : -1); return 0; }
  if (!strcmp(argv[1], "unlock")) {
    const char *title = "Your data is encrypted", *msg = "";
    int i, wait = 0;
    for (i = 2; i + 1 < argc; i += 2) {
      if (!strcmp(argv[i], "-t")) title = argv[i + 1];
      else if (!strcmp(argv[i], "-m")) msg = argv[i + 1];
      else if (!strcmp(argv[i], "-w")) wait = atoi(argv[i + 1]);
    }
    if (entry("Pocket Pumpkin", "locked", title, "Enter your passphrase to start.", "Passphrase", msg, 1, 0, wait ? time(NULL) + wait : 0, NULL) != 1) return 1;
    printf("%s\n", pass);
    return 0;
  }
  if (!strcmp(argv[1], "new")) {
    const char *msg = "";
    for (;;) {
      int r = entry("Encryption", "step 1 of 2", NULL,
        "Choose a passphrase: at least 10 characters. A short sentence works well, like \"mint kindle reads palm\". You type it each time Pocket Pumpkin starts.",
        "New passphrase", msg, 1, 0, 0, acceptNew);
      if (r != 1) return 1;
      (void)strength;
      strcpy(first, pass);
      r = entry("Encryption", "step 2 of 2", NULL, "Type it once more.", "Repeat passphrase", "", 2, 1, 0, acceptRepeat);
      if (r == 0) return 1;
      if (r == 1) break;
      msg = "";
    }
    printf("%s\n", pass);
    return 0;
  }
  return 1;
}
