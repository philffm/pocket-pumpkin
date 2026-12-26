// A real keyboard (Bluetooth through kindle-hid-passthrough, or anything else that shows up as /dev/input/eventN).
// Included by libkindle.c and libkindlesim.c. Characters are Windows-1252, the same codes the on-screen keyboard sends.
// The layout follows PALM/keyboard (the on-screen keyboard's choice): 0 or no file = German, anything else = US.
// An Apple keyboard (vendor 05ac) gets the Mac's Option combinations in German, others get AltGr as on a PC.
#include <time.h>
#include <errno.h>

#define HID_LIGHT_DOWN (-2)   // not Palm keys: libkindle sets the front light itself
#define HID_LIGHT_UP   (-3)
#define HID_MAX 4
#define HID_NODES 24
// What shortcuts send, besides WINDOW_KEY_HOME and the Palm's hard keys
#define HID_VCHR_MENU 0x105   // vchrMenu, vchrFind (Chars.h): libpumpkin marks these as commands
#define HID_VCHR_FIND 0x10A
#define HID_CMD 0x200         // + letter: Ctrl or Cmd with it (shortcuts.patch)
#define HID_PREV 0x280        // back to the app before (shortcuts.patch)
#define HID_ESC 0x281         // closes an open menu, else Home (shortcuts.patch)
#define HID_SHEET_ON 0x282    // Cmd or Windows held: the shortcuts sheet (keys.patch), and let go of
#define HID_SHEET_OFF 0x283
#define HID_HOLD_MS 900

static int hid_fd[HID_MAX] = { -1, -1, -1, -1 };
static int hid_node[HID_MAX];
static int hid_apple[HID_MAX];
static int hid_shift, hid_alt, hid_ctrl, hid_meta, hid_caps, hid_de = 1;
static int hid_meta_used;   // another key came while Cmd or the Windows key was down: letting go is not Home
static int hid_sheet;
static long long hid_meta_at;
static long long hid_ms(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000; }
// asked at every turn: a key held down may send nothing more
static int hid_hold(void) {
  if (!hid_meta || hid_meta_used || hid_sheet || hid_ms() - hid_meta_at < HID_HOLD_MS) return 0;
  hid_sheet = hid_meta_used = 1;
  return HID_SHEET_ON;
}

static int hid_bit(const unsigned long *bits, int n) {
  return (bits[n / (8 * sizeof(long))] >> (n % (8 * sizeof(long)))) & 1;
}

// tells libpumpkin whether a keyboard is there (the slim bar gets a tab for it, the on-screen keys stay away)
static void hid_flag(void) {
  static int told = -1;
  int s, have = 0;
  for (s = 0; s < HID_MAX; s++) if (hid_fd[s] >= 0) have = 1;
  if (have == told) return;
  told = have;
  if (have) { FILE *f = fopen("vfs/app_card/PALM/hwkbd", "w"); if (f) { fputs("1", f); fclose(f); } }
  else remove("vfs/app_card/PALM/hwkbd");
}

// Nodes already looked at and found to be no keyboard. They are not opened again while the node stays the same one:
// each open of an input device asks the kernel for a large block in one piece, and doing that for every node every other
// second once ended with the kernel killing Palm OS when memory was fragmented. stat() asks for nothing.
static struct { ino_t ino; struct timespec ctim; } hid_no[HID_NODES];

static int hid_seen(int i, const struct stat *st) {
  return hid_no[i].ino == st->st_ino && hid_no[i].ctim.tv_sec == st->st_ctim.tv_sec && hid_no[i].ctim.tv_nsec == st->st_ctim.tv_nsec;
}

static void hid_reject(int i, const struct stat *st, int fd) {
  hid_no[i].ino = st->st_ino;
  hid_no[i].ctim = st->st_ctim;
  close(fd);
}

// open keyboards that appeared since the last look
static void hid_scan(void) {
  unsigned long bits[(KEY_MAX + 8 * sizeof(long)) / (8 * sizeof(long))];
  struct input_id id;
  char dev[32], name[64];
  int i, s, fd;

  for (i = 0; i < HID_NODES; i++) {
    for (s = 0; s < HID_MAX; s++) if (hid_fd[s] >= 0 && hid_node[s] == i) break;
    if (s < HID_MAX) continue;
    for (s = 0; s < HID_MAX && hid_fd[s] >= 0; s++);
    if (s == HID_MAX) return;
    snprintf(dev, sizeof(dev), "/dev/input/event%d", i);
    struct stat st;
    if (stat(dev, &st) == -1) { hid_no[i].ino = 0; continue; }
    if (hid_seen(i, &st)) continue;
    if ((fd = open(dev, O_RDONLY | O_NONBLOCK)) == -1) continue;
    xmemset(bits, 0, sizeof(bits));
    // a keyboard has letters, space and Return; the power key and page turners do not
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(bits)), bits) < 0 || !hid_bit(bits, KEY_A) || !hid_bit(bits, KEY_Z) ||
        !hid_bit(bits, KEY_SPACE) || !hid_bit(bits, KEY_ENTER)) {
      hid_reject(i, &st, fd);
      continue;
    }
    xmemset(&id, 0, sizeof(id));
    xmemset(name, 0, sizeof(name));
    if (ioctl(fd, EVIOCGID, &id) < 0) id.vendor = 0;
    if (ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name) < 0) name[0] = 0;
    if (strstr(name, "Media Remote")) { hid_reject(i, &st, fd); continue; }   // a headset's buttons, though it claims all the keys
    hid_fd[s] = fd;
    hid_node[s] = i;
    hid_apple[s] = id.vendor == 0x05ac || id.vendor == 0x004c;   // USB and Bluetooth ids of Apple
    hid_shift = hid_alt = hid_ctrl = hid_meta = 0;
    debug(DEBUG_INFO, "KINDLE", "keyboard %s on %s%s", name, dev, hid_apple[s] ? " (Apple)" : "");
  }
  hid_flag();
}

typedef struct { int code; unsigned char n, s; } hid_key_t;   // key, plain, with shift

static const hid_key_t hid_us[] = {
  {KEY_1,'1','!'}, {KEY_2,'2','@'}, {KEY_3,'3','#'}, {KEY_4,'4','$'}, {KEY_5,'5','%'}, {KEY_6,'6','^'},
  {KEY_7,'7','&'}, {KEY_8,'8','*'}, {KEY_9,'9','('}, {KEY_0,'0',')'}, {KEY_MINUS,'-','_'}, {KEY_EQUAL,'=','+'},
  {KEY_Q,'q','Q'}, {KEY_W,'w','W'}, {KEY_E,'e','E'}, {KEY_R,'r','R'}, {KEY_T,'t','T'}, {KEY_Y,'y','Y'},
  {KEY_U,'u','U'}, {KEY_I,'i','I'}, {KEY_O,'o','O'}, {KEY_P,'p','P'}, {KEY_LEFTBRACE,'[','{'}, {KEY_RIGHTBRACE,']','}'},
  {KEY_A,'a','A'}, {KEY_S,'s','S'}, {KEY_D,'d','D'}, {KEY_F,'f','F'}, {KEY_G,'g','G'}, {KEY_H,'h','H'},
  {KEY_J,'j','J'}, {KEY_K,'k','K'}, {KEY_L,'l','L'}, {KEY_SEMICOLON,';',':'}, {KEY_APOSTROPHE,'\'','"'},
  {KEY_GRAVE,'`','~'}, {KEY_BACKSLASH,'\\','|'}, {KEY_102ND,'\\','|'},
  {KEY_Z,'z','Z'}, {KEY_X,'x','X'}, {KEY_C,'c','C'}, {KEY_V,'v','V'}, {KEY_B,'b','B'}, {KEY_N,'n','N'},
  {KEY_M,'m','M'}, {KEY_COMMA,',','<'}, {KEY_DOT,'.','>'}, {KEY_SLASH,'/','?'},
  {0,0,0}
};

// German (QWERTZ): what differs from the US table. 0xE4 ä, 0xF6 ö, 0xFC ü, 0xDF ß, 0xA7 §, 0xB0 °, 0xB4 acute
static const hid_key_t hid_german[] = {
  {KEY_2,'2','"'}, {KEY_3,'3',0xA7}, {KEY_6,'6','&'}, {KEY_7,'7','/'}, {KEY_8,'8','('}, {KEY_9,'9',')'},
  {KEY_0,'0','='}, {KEY_MINUS,0xDF,'?'}, {KEY_EQUAL,0xB4,'`'}, {KEY_Y,'z','Z'}, {KEY_Z,'y','Y'},
  {KEY_LEFTBRACE,0xFC,0xDC}, {KEY_RIGHTBRACE,'+','*'}, {KEY_SEMICOLON,0xF6,0xD6}, {KEY_APOSTROPHE,0xE4,0xC4},
  {KEY_GRAVE,'^',0xB0}, {KEY_BACKSLASH,'#','\''}, {KEY_102ND,'<','>'}, {KEY_COMMA,',',';'}, {KEY_DOT,'.',':'},
  {KEY_SLASH,'-','_'},
  {0,0,0}
};

// the third level of a German keyboard; 0x80 is the euro sign, 0xB5 µ
static int hid_third(int code, int apple) {
  if (apple) {
    switch (code) {
      case KEY_L: return '@';
      case KEY_E: return 0x80;
      case KEY_5: return '[';
      case KEY_6: return ']';
      case KEY_7: return hid_shift ? '\\' : '|';
      case KEY_8: return '{';
      case KEY_9: return '}';
      case KEY_N: return '~';
    }
  } else {
    switch (code) {
      case KEY_Q: return '@';
      case KEY_E: return 0x80;
      case KEY_7: return '{';
      case KEY_8: return '[';
      case KEY_9: return ']';
      case KEY_0: return '}';
      case KEY_MINUS: return '\\';
      case KEY_102ND: return '|';
      case KEY_RIGHTBRACE: return '~';
      case KEY_M: return 0xB5;
    }
  }
  return 0;
}

// a key press to the code Palm OS gets, or 0
static int hid_translate(int code, int apple) {
  const hid_key_t *k;
  int c, shift = hid_shift;

  if (hid_ctrl || hid_meta) {
    if (code == KEY_SPACE) return HID_VCHR_FIND;
    if (code == KEY_TAB) return HID_PREV;
  }
  switch (code) {
    // the front light: the brightness keys, or F1 and F2 where an Apple keyboard sends those (nothing maps them there)
    case KEY_BRIGHTNESSDOWN: case KEY_F1: return HID_LIGHT_DOWN;
    case KEY_BRIGHTNESSUP: case KEY_F2: return HID_LIGHT_UP;
    case KEY_ENTER: case KEY_KPENTER: return '\n';
    case KEY_BACKSPACE: case KEY_DELETE: return 8;
    case KEY_TAB: return '\t';
    case KEY_SPACE: return ' ';
    case KEY_LEFT: return 0x1C;    // chrLeftArrow, chrRightArrow: fields move the cursor
    case KEY_RIGHT: return 0x1D;
    case KEY_UP: case KEY_PAGEUP: return WINDOW_KEY_UP;       // the Palm's up and down buttons
    case KEY_DOWN: case KEY_PAGEDOWN: return WINDOW_KEY_DOWN;
    case KEY_ESC: return HID_ESC;
    case KEY_HOMEPAGE: return WINDOW_KEY_HOME;
  }
  if (code == KEY_COMPOSE || code == KEY_MENU) return HID_VCHR_MENU;
  if (hid_ctrl || hid_meta) {
    switch (code) {
      case KEY_M: return HID_VCHR_MENU;
      case KEY_L: return WINDOW_KEY_F7;   // lock
      case KEY_1: return WINDOW_KEY_F1;   // the Palm's four app buttons
      case KEY_2: return WINDOW_KEY_F2;
      case KEY_3: return WINDOW_KEY_F3;
      case KEY_4: return WINDOW_KEY_F4;
    }
    // by the letter on the key, so Cmd+Z is Z on a German keyboard too
    if (hid_de) for (k = hid_german; k->code; k++) if (k->code == code) return (k->n >= 'a' && k->n <= 'z') ? HID_CMD + k->n : 0;
    for (k = hid_us; k->code; k++) if (k->code == code) return (k->n >= 'a' && k->n <= 'z') ? HID_CMD + k->n : 0;
    return 0;
  }
  if (hid_alt && hid_de) return hid_third(code, apple);
  if (hid_alt) return 0;
  if (hid_caps && ((code >= KEY_Q && code <= KEY_P) || (code >= KEY_A && code <= KEY_L) || (code >= KEY_Z && code <= KEY_M) ||
                   (hid_de && (code == KEY_LEFTBRACE || code == KEY_SEMICOLON || code == KEY_APOSTROPHE)))) shift = !shift;
  if (hid_de) {
    for (k = hid_german; k->code; k++) if (k->code == code) return shift ? k->s : k->n;
  }
  for (k = hid_us; k->code; k++) {
    if (k->code == code) {
      c = shift ? k->s : k->n;
      return c;
    }
  }
  return 0;
}

// the next typed key from any keyboard, or 0; a keyboard that went away is closed
static int hid_read(void) {
  struct input_event ie;
  int s, n, c, down;

  for (s = 0; s < HID_MAX; s++) {
    if (hid_fd[s] < 0) continue;
    while ((n = read(hid_fd[s], &ie, sizeof(ie))) == sizeof(ie)) {
      if (ie.type != EV_KEY) continue;
      down = ie.value != 0;   // 1 pressed, 2 repeating
      switch (ie.code) {
        case KEY_LEFTSHIFT: hid_shift = down ? hid_shift | 1 : hid_shift & ~1; continue;
        case KEY_RIGHTSHIFT: hid_shift = down ? hid_shift | 2 : hid_shift & ~2; continue;
        case KEY_LEFTALT: hid_alt = down ? hid_alt | 1 : hid_alt & ~1; continue;
        case KEY_RIGHTALT: hid_alt = down ? hid_alt | 2 : hid_alt & ~2; continue;
        case KEY_LEFTCTRL: hid_ctrl = down ? hid_ctrl | 1 : hid_ctrl & ~1; if (down) hid_meta_used = 1; continue;
        case KEY_RIGHTCTRL: hid_ctrl = down ? hid_ctrl | 2 : hid_ctrl & ~2; if (down) hid_meta_used = 1; continue;
        case KEY_LEFTMETA: case KEY_RIGHTMETA: {
          int bit = ie.code == KEY_LEFTMETA ? 1 : 2, was = hid_meta;
          if (ie.value == 2) continue;
          hid_meta = down ? hid_meta | bit : hid_meta & ~bit;
          if (down && !was) { hid_meta_used = hid_ctrl || hid_alt || hid_shift; hid_meta_at = hid_ms(); }
          if (!down && was && !hid_meta && hid_sheet) { hid_sheet = 0; return HID_SHEET_OFF; }
          if (!down && was && !hid_meta && !hid_meta_used) return WINDOW_KEY_HOME;   // Cmd or Windows alone: Home
          continue;
        }
        case KEY_CAPSLOCK: if (ie.value == 1) hid_caps = !hid_caps; continue;
      }
      if (!down) continue;
      hid_meta_used = 1;
      {
        FILE *lf = fopen("vfs/app_card/PALM/keyboard", "r");
        int l = lf ? fgetc(lf) : -1;
        if (lf) fclose(lf);
        hid_de = l < '1' || l > '9';
      }
      c = hid_translate(ie.code, hid_apple[s]);
      // for finding out why a shortcut does nothing: only keys that are not text (with Ctrl or Cmd, F keys, unknown ones)
      if (ie.value == 1 && (hid_ctrl || hid_meta || c == 0 || (ie.code >= KEY_F1 && ie.code <= KEY_F10)))
        debug(DEBUG_INFO, "KINDLE", "shortcut key %d%s%s -> %d", ie.code, hid_meta ? " cmd" : "", hid_ctrl ? " ctrl" : "", c);
      // held down, only typing and moving repeat: a repeating Home or shortcut piles up while an app is busy
      if (ie.value == 2 && !((c >= 32 && c < 256) || c == 8 || c == HID_LIGHT_DOWN || c == HID_LIGHT_UP || c == 0x1C || c == 0x1D || c == WINDOW_KEY_UP || c == WINDOW_KEY_DOWN)) continue;
      if (c != 0) return c;
    }
    if (n < 0 && errno != EAGAIN && errno != EINTR) {
      debug(DEBUG_INFO, "KINDLE", "keyboard on event%d gone", hid_node[s]);
      close(hid_fd[s]);
      hid_fd[s] = -1;
      hid_shift = hid_alt = hid_ctrl = hid_meta = 0;
      hid_flag();
    }
  }
  return 0;
}

// add the keyboards to a select set, so a key press ends the wait; returns the highest descriptor
static int hid_fdset(fd_set *fds, int max) {
  int s;
  for (s = 0; s < HID_MAX; s++) {
    if (hid_fd[s] < 0) continue;
    FD_SET(hid_fd[s], fds);
    if (hid_fd[s] > max) max = hid_fd[s];
  }
  return max;
}

static int hid_ready(const fd_set *fds) {
  int s;
  for (s = 0; s < HID_MAX; s++) if (hid_fd[s] >= 0 && FD_ISSET(hid_fd[s], fds)) return 1;
  return 0;
}
