// Control from a browser (System > Screen in browser): pumpkin-screen writes what was clicked and typed into a
// local pipe, which screen.sh makes only while control is switched on. Lines: "d x y", "m x y", "u x y" (pixels of
// the screen) and "k name" or "k <latin-1 code>". Nothing is taken while the screen is locked.
#define REMOTE_PIPE "/tmp/pumpkin-remote"
static int remote_fd = -1;
static char remote_buf[512];
static int remote_len;

static void remote_scan(void) {
  struct stat st;
  if (stat(REMOTE_PIPE, &st) != 0 || !S_ISFIFO(st.st_mode)) {
    if (remote_fd >= 0) { close(remote_fd); remote_fd = -1; remote_len = 0; }
    return;
  }
  // read and write: the pipe then never reads as ended between two writers
  if (remote_fd < 0) remote_fd = open(REMOTE_PIPE, O_RDWR | O_NONBLOCK);
}

// Locking ends it: what comes after waking may be the PIN pad, which is neither to be seen nor tapped from outside.
// The pipe goes at once, and screen.sh stops its server.
static void remote_off(void) {
  FILE *f = fopen("vfs/app_card/PALM/Screen/request", "w");
  if (f) { fputs("off\n", f); fclose(f); }
  unlink(REMOTE_PIPE);
  if (remote_fd >= 0) { close(remote_fd); remote_fd = -1; }
  remote_len = 0;
}

// the next line, without its newline, whose first letter is one of 'kinds'; lines of other kinds stay
static int remote_line(const char *kinds, char *out, int max) {
  char *nl;
  int n;
  if (remote_fd < 0) return 0;
  if (remote_len < (int)sizeof(remote_buf) - 1) {
    n = read(remote_fd, remote_buf + remote_len, sizeof(remote_buf) - 1 - remote_len);
    if (n > 0) remote_len += n;
  }
  remote_buf[remote_len] = 0;
  nl = memchr(remote_buf, '\n', remote_len);
  if (!nl) { if (remote_len >= (int)sizeof(remote_buf) - 1) remote_len = 0; return 0; }
  if (!strchr(kinds, remote_buf[0])) return 0;
  n = nl - remote_buf;
  snprintf(out, max, "%.*s", n, remote_buf);
  remote_len -= n + 1;
  memmove(remote_buf, nl + 1, remote_len);
  return 1;
}

// a click from the browser: the same states as a finger, at a point of the screen. 0: none
static int remote_touch(kfb_t *f, int *arg1, int *arg2) {
  char line[32], what;
  int px, py, down;
  while (remote_line("dmu", line, sizeof(line))) {
    if (f->locked || sscanf(line, "%c %d %d", &what, &px, &py) != 3 || px < 0 || px >= f->hw_sw || py < 0 || py >= f->hw_sh) continue;
    turn_touch(f, &px, &py);
    f->ppx = px; f->ppy = py;
    f->x = ((px - f->ox) * 1024) / f->scale; f->y = ((py - f->oy) * 1024) / f->scale;
    if (f->x < 0) f->x = 0; else if (f->x >= f->lw) f->x = f->lw - 1;
    if (f->y < 0) f->y = 0; else if (f->y >= f->lh) f->y = f->lh - 1;
    *arg1 = f->x; *arg2 = f->y;
    down = what != 'u';
    f->pending_down = down;
    f->moved = f->touch_changed = 0;
    if (down != f->down) { f->down = down; return down ? WINDOW_BUTTONDOWN : WINDOW_BUTTONUP; }
    if (down) return WINDOW_MOTION;
  }
  return 0;
}

// a typed key as the driver's keyboard code, or 0
static int remote_key(void) {
  char line[32];
  const char *k;
  int c;
  if (!remote_line("k", line, sizeof(line)) || line[1] != ' ') return 0;
  k = line + 2;
  if (*k >= '0' && *k <= '9') { c = atoi(k); return (c >= 32 && c < 256) ? c : 0; }
  if (!strcmp(k, "enter")) return '\n';
  if (!strcmp(k, "back")) return 8;
  if (!strcmp(k, "tab")) return '\t';
  if (!strcmp(k, "left")) return 0x1C;
  if (!strcmp(k, "right")) return 0x1D;
  if (!strcmp(k, "up")) return WINDOW_KEY_UP;
  if (!strcmp(k, "down")) return WINDOW_KEY_DOWN;
  if (!strcmp(k, "esc")) return HID_ESC;
  if (!strcmp(k, "home")) return WINDOW_KEY_HOME;
  if (!strcmp(k, "menu")) return HID_VCHR_MENU;
  if (!strcmp(k, "find")) return HID_VCHR_FIND;
  if (!strncmp(k, "cmd ", 4) && k[4] >= 'a' && k[4] <= 'z') return HID_CMD + k[4];
  return 0;
}
