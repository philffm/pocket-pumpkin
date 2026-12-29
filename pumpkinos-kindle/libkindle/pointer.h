// A Bluetooth mouse as a pointer. Our Bluetooth program (tools/kbt) sends what the mouse does to a local socket,
// one line per message: "dx dy buttons wheel". Here: a crosshair on the screen (the one of the touch test at the first
// start), left button = a finger, right button = the menu, wheel = page up and down. While a book is open in Reader
// (PALM/Reader/reading) the mouse turns pages instead and there is no pointer.
// Nothing here does anything until the first message arrives.
// Used by libkindle.c and libkindlesim.c; included after put8, mark_dirty and refresh exist.
#include <sys/socket.h>
#include <sys/un.h>

#define PTR_SOCK "/tmp/pumpkin-mouse"
#define PTR_R 24                       // the crosshair's arms, panel pixels
#define PTR_B (PTR_R + 4)              // half of the box it needs (with its white rim)
#define PTR_HIDE_MS 3000
#define PTR_FRAME_MS 100               // the panel is not sent more often than this for the pointer alone

static int ptr_fd = -1;
static int ptr_x, ptr_y;               // where it is, in the drawn (upright) screen
static int ptr_on, ptr_down, ptr_buttons;
static int ptr_drawn, ptr_at_x, ptr_at_y, ptr_sw;   // what is in the picture now
static uint8_t ptr_under[(2 * PTR_B + 1) * (2 * PTR_B + 1)];
static int ptr_moved;                  // the panel does not show the newest place yet
static int ptr_sx0, ptr_sy0, ptr_sx1, ptr_sy1;      // where the panel shows it
static int ptr_tx0, ptr_ty0, ptr_tx1, ptr_ty1, ptr_trail;   // everywhere it went: cleaned when it goes
static int64_t ptr_used, ptr_sent;
static int ptr_rot, ptr_wide;            // the screen the boxes above are for
static int ptr_fast;                   // a refresh for the pointer alone is being sent (refresh() does not wait then)
static int ptr_inside;                 // over the Mac's picture: the Mac draws its own arrow there

static void ptr_open(void) {
  struct sockaddr_un a;
  const char *path = getenv("PUMPKIN_MOUSE") ? getenv("PUMPKIN_MOUSE") : PTR_SOCK;
  if ((ptr_fd = socket(AF_UNIX, SOCK_DGRAM, 0)) < 0) return;
  memset(&a, 0, sizeof(a));
  a.sun_family = AF_UNIX;
  snprintf(a.sun_path, sizeof(a.sun_path), "%s", path);
  unlink(path);
  if (bind(ptr_fd, (struct sockaddr *)&a, sizeof(a)) < 0) { close(ptr_fd); ptr_fd = -1; return; }
  fcntl(ptr_fd, F_SETFL, O_NONBLOCK);
  fcntl(ptr_fd, F_SETFD, FD_CLOEXEC);
}

// the box of the pointer at x,y, cut to the screen
static void ptr_box(kfb_t *f, int x, int y, int *x0, int *y0, int *x1, int *y1) {
  *x0 = x - PTR_B < 0 ? 0 : x - PTR_B;  *y0 = y - PTR_B < 0 ? 0 : y - PTR_B;
  *x1 = x + PTR_B + 1 > f->sw ? f->sw : x + PTR_B + 1;  *y1 = y + PTR_B + 1 > f->sh ? f->sh : y + PTR_B + 1;
}

// the picture as it is without the pointer: called before anything draws into it
static void ptr_lift(kfb_t *f) {
  int x0, y0, x1, y1, y, n = 0;
  if (!ptr_drawn) return;
  ptr_drawn = 0;
  if (ptr_sw != f->sw || !f->fbp) return;   // the screen was turned: that picture is gone
  ptr_box(f, ptr_at_x, ptr_at_y, &x0, &y0, &x1, &y1);
  for (y = y0; y < y1; y++, n += x1 - x0) memcpy(f->fbp + (size_t)y * f->stride + x0, ptr_under + n, x1 - x0);
}

static void ptr_bar(kfb_t *f, int x0, int y0, int x1, int y1, uint8_t g) {
  int x, y;
  for (y = y0; y < y1; y++) for (x = x0; x < x1; x++) put8(f, x, y, g);
}

// the four arms with a gap in the middle and a dot; while the button is down, a box around the middle
static void ptr_paint(kfb_t *f, int x, int y, int grow, uint8_t g) {
  int w = 2 + grow, in = 8 - grow, out = PTR_R + grow;
  ptr_bar(f, x - out, y - w, x - in, y + w, g);
  ptr_bar(f, x + in, y - w, x + out, y + w, g);
  ptr_bar(f, x - w, y - out, x + w, y - in, g);
  ptr_bar(f, x - w, y + in, x + w, y + out, g);
  ptr_bar(f, x - w, y - w, x + w, y + w, g);
  if (ptr_down) {
    int b = 14 + grow, t = 4 + 2 * grow;
    ptr_bar(f, x - b, y - b, x + b, y - b + t, g);
    ptr_bar(f, x - b, y + b - t, x + b, y + b, g);
    ptr_bar(f, x - b, y - b, x - b + t, y + b, g);
    ptr_bar(f, x + b - t, y - b, x + b, y + b, g);
  }
}

// into the picture, keeping what is under it
static void ptr_put(kfb_t *f) {
  int x0, y0, x1, y1, y, n = 0;
  if (ptr_drawn || !ptr_on || f->bpp != 8 || !f->fbp) return;
  if (ptr_x >= f->sw) ptr_x = f->sw - 1;
  if (ptr_y >= f->sh) ptr_y = f->sh - 1;
  ptr_box(f, ptr_x, ptr_y, &x0, &y0, &x1, &y1);
  for (y = y0; y < y1; y++, n += x1 - x0) memcpy(ptr_under + n, f->fbp + (size_t)y * f->stride + x0, x1 - x0);
  ptr_paint(f, ptr_x, ptr_y, 2, 255);
  ptr_paint(f, ptr_x, ptr_y, 0, 0);
  ptr_drawn = 1; ptr_at_x = ptr_x; ptr_at_y = ptr_y; ptr_sw = f->sw;
}

static void ptr_hide(void) { if (ptr_on) { ptr_on = 0; ptr_moved = 1; } }

// Gone: black and white leaves traces, one pass in gray over where it went (as soon as nothing else is being drawn)
static void ptr_clean(kfb_t *f, int busy) {
  if (ptr_on || !ptr_trail || busy) return;
  ptr_trail = 0;
  if (ptr_tx1 > f->sw) ptr_tx1 = f->sw;
  if (ptr_ty1 > f->sh) ptr_ty1 = f->sh;
  if (ptr_tx0 >= ptr_tx1 || ptr_ty0 >= ptr_ty1) return;
  FBInkConfig cfg = f->cfg;
  cfg.wfm_mode = WFM_GL16;
  cfg.is_flashing = false;
  refresh(f, ptr_ty0, ptr_tx0, ptr_tx1 - ptr_tx0, ptr_ty1 - ptr_ty0, &cfg);
}

// Over the Mac app's picture (PALM/Mac/view: "left top panX panY width height", there while nothing covers it) there is
// no crosshair: the movement goes to the emulator's pipe, and the Mac's arrow follows.
static int ptr_over(kfb_t *f, int *mx, int *my) {
  static int64_t looked;
  static int v[6], have;
  if (now_ms() - looked >= 200) {
    FILE *file = fopen("vfs/app_card/PALM/Mac/view", "r");
    looked = now_ms();
    have = file && fscanf(file, "%d %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) == 6;
    if (file) fclose(file);
  }
  if (!have || f->x < v[0] || f->y < v[1] || f->x >= v[0] + v[4] || f->y >= v[1] + v[5]) return 0;
  *mx = f->x - v[0] + v[2];
  *my = f->y - v[1] + v[3];
  return 1;
}

static int ptr_mac(kfb_t *f) {
  char m[32];
  int n, fd, mx, my;
  if (!ptr_over(f, &mx, &my)) return 0;
  n = snprintf(m, sizeof(m), "m %d %d\n", mx, my);
  if ((fd = open(getenv("PUMPKIN_MACIN") ? getenv("PUMPKIN_MACIN") : "/tmp/mac.in", O_WRONLY | O_NONBLOCK)) >= 0) {
    if (write(fd, m, n) < 0) { }   // full: the next movement says it again
    close(fd);
  }
  return 1;
}

// Puts the pointer on the panel. busy: the screen has other changes waiting; they are sent the usual way and take the
// pointer with them. Otherwise only its old and new place are sent, in black and white, and copied into the shadow.
static void ptr_show(kfb_t *f, int busy) {
  int x0, y0, x1, y1, y;
  if (f->rot != ptr_rot || f->sw != ptr_wide) { ptr_rot = f->rot; ptr_wide = f->sw; ptr_sx1 = 0; ptr_trail = 0; }   // turned: the old places are not on this picture
  if (ptr_on && (f->locked || (mono_ms() - ptr_used >= PTR_HIDE_MS && !ptr_down))) ptr_hide();
  if (f->headless_now) return;
  {
    static int wanted;
    int mx, my, want;
    if (ptr_on) ptr_inside = ptr_over(f, &mx, &my);
    want = ptr_on && !ptr_inside;
    if (want != wanted) { wanted = want; ptr_moved = 1; }   // taken off the picture: the panel has to be told too
    if (want) ptr_put(f); else ptr_lift(f);
  }
  if (!f->shadow) return;
  if (!ptr_moved) { ptr_clean(f, busy); return; }
  if (!busy && now_ms() - ptr_sent < PTR_FRAME_MS) return;
  x0 = f->sw; y0 = f->sh; x1 = y1 = 0;
  if (ptr_sx1) { x0 = ptr_sx0; y0 = ptr_sy0; x1 = ptr_sx1; y1 = ptr_sy1; }
  if (ptr_drawn) {
    int a, b, c, d;
    ptr_box(f, ptr_at_x, ptr_at_y, &a, &b, &c, &d);
    if (a < x0) x0 = a;
    if (b < y0) y0 = b;
    if (c > x1) x1 = c;
    if (d > y1) y1 = d;
    ptr_sx0 = a; ptr_sy0 = b; ptr_sx1 = c; ptr_sy1 = d;
    if (!ptr_trail) { ptr_tx0 = a; ptr_ty0 = b; ptr_tx1 = c; ptr_ty1 = d; ptr_trail = 1; }
    else { if (a < ptr_tx0) ptr_tx0 = a; if (b < ptr_ty0) ptr_ty0 = b; if (c > ptr_tx1) ptr_tx1 = c; if (d > ptr_ty1) ptr_ty1 = d; }
  } else ptr_sx1 = 0;
  ptr_moved = 0;
  ptr_sent = now_ms();
  if (x1 > f->sw) x1 = f->sw;
  if (y1 > f->sh) y1 = f->sh;
  if (x0 >= x1 || y0 >= y1) return;
  if (busy) { mark_dirty(f, x0, y0, x1, y1); return; }
  for (y = y0; y < y1; y++) memcpy(f->shadow + (size_t)y * f->sw + x0, f->fbp + (size_t)y * f->stride + x0, x1 - x0);
  FBInkConfig cfg = f->cfg;
  cfg.wfm_mode = WFM_DU;
  cfg.is_flashing = false;
  ptr_fast = 1;
  refresh(f, y0, x0, x1 - x0, y1 - y0, &cfg);
  ptr_fast = 0;
  ptr_clean(f, busy);
}

// One message of the mouse, as an event of the screen. 0: nothing for Palm OS. *key: a key to press (menu, page).
// One change of a button per call, so a quick click is not lost.
static int ptr_event(kfb_t *f, int *arg1, int *arg2, int *key) {
  char m[48];
  int n, dx, dy, buttons, wheel, moved = 0;
  *key = 0;
  if (ptr_fd < 0) return 0;
  while ((n = recv(ptr_fd, m, sizeof(m) - 1, MSG_DONTWAIT)) > 0) {
    m[n] = 0;
    if (sscanf(m, "%d %d %d %d", &dx, &dy, &buttons, &wheel) != 4) continue;
    int pressed = buttons & ~ptr_buttons, released = ptr_buttons & ~buttons;
    ptr_buttons = buttons;
    if ((released & 1) && ptr_down) {   // whatever happened since it was pressed, a press is always let go
      ptr_down = 0; f->down = 0; ptr_moved = 1;
      *arg1 = f->x; *arg2 = f->y;
      return WINDOW_BUTTONUP;
    }
    if (f->locked || f->headless_now) continue;
    f->used_at = mono_ms();
    if (access("vfs/app_card/PALM/Reader/reading", F_OK) == 0) {   // a book is open: a page turner
      ptr_hide();
      if ((pressed & 1) || wheel < 0) *key = WINDOW_KEY_DOWN;
      else if ((pressed & 2) || wheel > 0) *key = WINDOW_KEY_UP;
      if (*key) return 0;
      continue;
    }
    if (!ptr_on) { if (!ptr_used) { ptr_x = f->sw / 2; ptr_y = f->sh / 2; } ptr_on = 1; }
    ptr_used = mono_ms();
    if (dx || dy) {
      ptr_x += dx; ptr_y += dy;
      if (ptr_x < 0) ptr_x = 0; else if (ptr_x >= f->sw) ptr_x = f->sw - 1;
      if (ptr_y < 0) ptr_y = 0; else if (ptr_y >= f->sh) ptr_y = f->sh - 1;
      moved = 1;
    }
    ptr_moved = 1;
    if (wheel) *key = wheel < 0 ? WINDOW_KEY_DOWN : WINDOW_KEY_UP;
    if (pressed & 2) *key = 0x105;   // vchrMenu
    f->ppx = ptr_x; f->ppy = ptr_y;
    f->x = ((ptr_x - f->ox) * 1024) / f->scale; f->y = ((ptr_y - f->oy) * 1024) / f->scale;
    if (f->x < 0) f->x = 0; else if (f->x >= f->lw) f->x = f->lw - 1;
    if (f->y < 0) f->y = 0; else if (f->y >= f->lh) f->y = f->lh - 1;
    *arg1 = f->x; *arg2 = f->y;
    ptr_inside = ptr_mac(f);
    if ((pressed & 1) && !f->down) { ptr_down = 1; f->down = 1; return WINDOW_BUTTONDOWN; }
    if (*key) return 0;
  }
  if (moved && ptr_down) { *arg1 = f->x; *arg2 = f->y; return WINDOW_MOTION; }
  return 0;
}
