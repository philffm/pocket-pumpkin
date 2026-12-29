// A Bluetooth Low Energy mouse ("HID over GATT"), to turn pages: left button or wheel down is Page Down, right button
// or wheel up is Page Up. It has its own LE
// session beside the mesh or bitchat one; only a connect in the making has to wait for the other.
// Pairing is "just works" (a mouse has nothing to type on); its long term key is kept in DIR/lekeys like a node's.
// A sleeping mouse does not call: it only advertises when moved, so a connection is left pending at a low duty.
static struct {
  int waiting;             // a pending connect to a saved mouse, not timed out
  uint32_t retry;          // not before
  int step, n, i;
  struct { uint16_t h, ccc, ref; uint8_t id, type; } rep[8];
  uint16_t map_h, start, end, next, ccc_last;
  uint8_t map[600];
  int map_n;
  uint8_t id;              // the mouse's input report
  int btn_off, btn_bits, wheel_off, wheel_bits, x_off, x_bits, y_off, y_bits;
  uint16_t h_mouse;
  char name[48];         // what it advertised, kept until it is saved
} hog;
enum { HOG_SERVICE, HOG_ATTRS, HOG_REFS, HOG_MAP, HOG_SUB };
static void mouse_input(int dx, int dy, int buttons, int wheel);

static int le_logging(void) {
  for (int i = 0; i < N_SESS; i++) if (sess[i].state > LE_OFF && sess[i].state < LE_READY && !(sess[i].hid && hog.waiting)) return 1;
  return 0;
}

// Gives up whatever the LE link does now: a pending connect is cancelled, a live one closed.
static void le_drop(void) {
  if (ls->l) {
    if (ls->l->up) { ls->l->closing = 1; cmd_handle(0x0406, ls->l->handle, 0x13); }
    else { le_cancel(); ls->l->used = 0; }
    ls->l = NULL;
  }
  if (ls->hid) {
    if (hog_on) { mouse_input(0, 0, 0, 0); hog_on = 0; input_unused(); bat_forget(ls->addr); dirty = 1; }
    hog.waiting = 0;
  }
}
static void hog_unwait(void) {   // before a scan or anything else that needs the radio's LE side
  les_t *was = ls;
  if (!hog.waiting) return;
  ls = &sess[S_MOUSE];
  le_drop();
  ls->state = LE_OFF;
  hog.retry = now_ms() + 1000;
  ls = was;
}
static void hog_connect(const uint8_t *a, int atype, int background) {
  uint8_t p[25] = { 0 };
  ls = &sess[S_NODE];
  if (node_connecting() && background) return;   // hog_tick takes it up when the chip is free
  if (node_connecting()) le_fail("The mouse was paired instead");
  ls = &sess[S_MOUSE];
  le_drop();
  memset(ls, 0, sizeof(*ls));
  memset(&hog, 0, sizeof(hog));
  memcpy(ls->addr, a, 6); ls->atype = atype; ls->hid = 1; ls->mtu = 23;
  le_scan(0);
  if (!(ls->l = link_new(a, 1))) return;
  ls->l->le = 1;
  le_keys_load();
  put16(p, background ? 0x0800 : 0x60); put16(p + 2, 0x30); p[4] = 0; p[5] = atype; memcpy(p + 6, a, 6); p[12] = 0;
  put16(p + 13, 0x18); put16(p + 15, 0x28); put16(p + 17, 0); put16(p + 19, 0x1f4);
  cmd(0x200d, p, 25);
  hog.waiting = background;
  le_set(LE_CONNECTING, NULL);
  if (!background) fm_pause();
}
static dev_t_ *hog_saved(void) {
  for (int i = 0; i < 12; i++) if (devs[i].used && devs[i].kind == 'm' && devs[i].type >= 0 && !devs[i].away && !devs[i].stale) return &devs[i];
  return NULL;
}
static void hog_tick(void) {
  uint32_t now = now_ms();
  dev_t_ *d;
  les_t *m = &sess[S_MOUSE], *was = ls;
  if (hog.waiting || le_scanning || scanning || is_pairing || node_connecting() || (int32_t)(now - hog.retry) < 0) return;
  if (!(m->state == LE_OFF || (m->state == LE_FAILED && (int32_t)(now - m->until + 10000) > 0))) return;
  if ((d = hog_saved())) { hog_connect(d->addr, d->type & 1, 1); ls = was; }
}
static void hog_fail(const char *why) {
  say("mouse: %s", why);
  le_drop();
  le_set(LE_FAILED, why);
  ls->hid = 1;
  hog.retry = now_ms() + 30000;
  if (is_pairing && !memcmp(pairing, ls->addr, 6)) pair_fail(why);
}
static void hog_pair(const uint8_t *a, int atype, const char *name) {
  memcpy(pairing, a, 6); is_pairing = 1; pairing_until = now_ms() + 45000;
  le_forget(a);
  dev_t_ *d = dev_find(a);
  if (d) d->used = 0;
  hog_connect(a, atype, 0);
  snprintf(hog.name, sizeof(hog.name), "%s", name);
}
static void hog_pair_request(void) {
  static const uint8_t req[7] = { 0x01, 0x03, 0x00, 0x01, 16, 0x00, 0x01 };   // no keyboard, no screen, bonding; its key
  memcpy(ls->preq, req, 7);
  ls->state = LE_PAIR; ls->until = now_ms() + 30000;
  le_smp(req, 7);
}

static void hog_read(uint16_t h) { uint8_t p[3] = { 0x0a }; put16(p + 1, h); ls->until = now_ms() + 30000; le_att(p, 3); }
static void hog_info(uint16_t from) {
  uint8_t p[5] = { 0x04 };
  put16(p + 1, from); put16(p + 3, hog.end);
  ls->until = now_ms() + 30000;
  le_att(p, 5);
}
static void hog_service(void) {
  uint8_t p[9] = { 0x06, 1, 0, 0xff, 0xff, 0x00, 0x28, 0x12, 0x18 };
  hog.step = HOG_SERVICE; ls->state = LE_SVC; ls->until = now_ms() + 30000;
  le_att(p, 9);
}

// The report map says where in a report the buttons and the wheel are.
static void hog_parse(void) {
  unsigned page = 0, size = 0, count = 0, id = 0, usage[16], nu = 0, umin = 0;
  struct { unsigned id, off; int btn_off, btn_bits, wheel_off, wheel_bits, x, x_off, x_bits, y_off, y_bits; } r[8];
  int nr = 0;
  for (int i = 0; i < hog.map_n;) {
    int b = hog.map[i++], len = (b & 3) == 3 ? 4 : b & 3, type = (b >> 2) & 3, tag = b >> 4;
    unsigned v = 0;
    if (b == 0xfe || i + len > hog.map_n) break;
    for (int k = 0; k < len; k++) v |= (unsigned)hog.map[i + k] << (8 * k);
    i += len;
    if (type == 1) { if (tag == 0) page = v; else if (tag == 7) size = v; else if (tag == 8) id = v; else if (tag == 9) count = v; }
    else if (type == 2) { if (tag == 0 && nu < 16) usage[nu++] = v & 0xffff; else if (tag == 1) umin = v & 0xffff; }
    else if (type == 0) {
      if (tag == 8 && size <= 32 && count <= 64) {   // an input field
        int k = 0;
        while (k < nr && r[k].id != id) k++;
        if (k == nr) { if (nr == 8) break; memset(&r[nr], 0, sizeof(r[0])); r[nr].id = id; r[nr].btn_off = r[nr].wheel_off = -1; nr++; }
        if (!(v & 1)) {
          if (page == 9 && r[k].btn_off < 0 && umin <= 1) { r[k].btn_off = r[k].off; r[k].btn_bits = size * count; }
          if (page == 1) for (unsigned f = 0; f < count && nu; f++) {
            unsigned u = usage[f < nu ? f : nu - 1];
            if (u == 0x30) { r[k].x = 1; r[k].x_off = r[k].off + f * size; r[k].x_bits = size; }
            if (u == 0x31) { r[k].y_off = r[k].off + f * size; r[k].y_bits = size; }
            if (u == 0x38) { r[k].wheel_off = r[k].off + f * size; r[k].wheel_bits = size; }
          }
        }
        r[k].off += size * count;
      }
      nu = 0; umin = 0;
    }
  }
  hog.btn_off = -1;
  for (int k = 0; k < nr; k++) if (r[k].btn_off >= 0 && r[k].x) {
    hog.id = r[k].id; hog.btn_off = r[k].btn_off; hog.btn_bits = r[k].btn_bits; hog.wheel_off = r[k].wheel_off; hog.wheel_bits = r[k].wheel_bits;
    hog.x_off = r[k].x_off; hog.x_bits = r[k].x_bits; hog.y_off = r[k].y_off; hog.y_bits = r[k].y_bits;
    break;
  }
}
static int hog_bits(const uint8_t *d, int n, int off, int bits) {
  unsigned v = 0;
  for (int i = 0; i < bits && i < 16; i++) if ((off + i) / 8 < n) v |= (unsigned)(d[(off + i) / 8] >> ((off + i) % 8) & 1) << i;
  return v;
}

// a movement or the wheel: a number with a sign, of any width up to 16 bits
static int hog_signed(const uint8_t *d, int n, int off, int bits) {
  if (bits <= 0) return 0;
  if (bits > 16) bits = 16;
  return (int16_t)(hog_bits(d, n, off, bits) << (16 - bits)) >> (16 - bits);
}

static void hog_ready(void) {
  dev_t_ *d = dev_find(ls->addr);
  if (!d) {
    d = dev_add(ls->addr);
    memset(d->key, 0, 16); d->kind = 'm'; d->type = ls->atype;
    snprintf(d->name, sizeof(d->name), "%s", hog.name[0] ? hog.name : "Mouse");
  }
  d->kind = 'm'; d->fail = 0; d->away = 0; d->stale = 0;
  if (is_pairing && !memcmp(pairing, ls->addr, 6)) { is_pairing = 0; note("Paired"); }
  keys_save();
  hog_on = 1;
  le_set(LE_READY, NULL);
  say("mouse: ready (report %u, wheel %s, movement %d+%d bits)", hog.id, hog.wheel_off >= 0 ? "yes" : "no", hog.x_bits, hog.y_bits);
  uint8_t p[7] = { 0x08, 1, 0, 0xff, 0xff, 0x19, 0x2a };   // its battery level, if it has the battery service
  le_att(p, 7);
}
// the next report that still needs its reference read; then the map
static void hog_next_ref(void) {
  while (hog.i < hog.n && !hog.rep[hog.i].ref) hog.i++;
  if (hog.i < hog.n) { hog_read(hog.rep[hog.i].ref); return; }
  if (!hog.map_h) { hog_fail("This device is not a mouse"); return; }
  hog.step = HOG_MAP; hog.map_n = 0;
  hog_read(hog.map_h);
}
static void hog_map_done(void) {
  hog_parse();
  if (hog.btn_off < 0) { hog_fail("Only mice work over Low Energy so far"); return; }
  for (int i = 0; i < hog.n; i++) if (hog.rep[i].id == hog.id && hog.rep[i].type <= 1 && hog.rep[i].ccc) {
    uint8_t p[5] = { 0x12 };
    hog.h_mouse = hog.rep[i].h;
    put16(p + 1, hog.rep[i].ccc); p[3] = 1; p[4] = 0;
    hog.step = HOG_SUB; ls->state = LE_SUB; ls->until = now_ms() + 30000;
    le_att(p, 5);
    return;
  }
  hog_fail("This mouse sends nothing to listen to");
}
static void hog_att(const uint8_t *d, int n) {
  switch (d[0]) {
    case 0x1b:   // a notification: buttons and wheel
      if (hog_on && n > 3 && le16(d + 1) == hog.h_mouse)
        mouse_input(hog_signed(d + 3, n - 3, hog.x_off, hog.x_bits), hog_signed(d + 3, n - 3, hog.y_off, hog.y_bits),
          hog_bits(d + 3, n - 3, hog.btn_off, hog.btn_bits) & 3, hog.wheel_off < 0 ? 0 : hog_signed(d + 3, n - 3, hog.wheel_off, hog.wheel_bits));
      break;
    case 0x02: { uint8_t p[3] = { 0x03, 23, 0 }; le_att(p, 3); break; }
    case 0x1d: { uint8_t p = 0x1e; le_att(&p, 1); break; }
    case 0x04: case 0x06: case 0x08: case 0x0a: case 0x10:   // it looks at what we offer: nothing
      if (n >= 3) { uint8_t p[5] = { 0x01, d[0], d[1], d[2], 0x0a }; le_att(p, 5); }
      break;
    case 0x03: if (n >= 3 && ls->state == LE_MTU) { uint16_t m = le16(d + 1); ls->mtu = m < 23 ? 23 : m > 247 ? 247 : m; hog_service(); } break;
    case 0x07: if (n >= 5 && hog.step == HOG_SERVICE && ls->state == LE_SVC) { hog.start = le16(d + 1); hog.end = le16(d + 3); hog.step = HOG_ATTRS; ls->state = LE_CHR; hog_info(hog.start); } break;
    case 0x05: {   // every attribute of the service, a page at a time
      if (n < 2 || hog.step != HOG_ATTRS) break;
      int w = d[1] == 1 ? 4 : 18;
      uint16_t last = hog.end;
      for (int i = 2; i + w <= n; i += w) {
        uint16_t h = le16(d + i), u = d[1] == 1 ? le16(d + i + 2) : 0;
        last = h;
        if (u == 0x2803) hog.ccc_last = 0;                                        // the next characteristic
        else if (u == 0x2a4b) hog.map_h = h;
        else if (u == 0x2a4d && hog.n < 8) { hog.rep[hog.n].h = h; hog.ccc_last = ++hog.n; }
        else if (u == 0x2902 && hog.ccc_last) hog.rep[hog.ccc_last - 1].ccc = h;
        else if (u == 0x2908 && hog.ccc_last) hog.rep[hog.ccc_last - 1].ref = h;
      }
      if (last < hog.end) hog_info(last + 1); else { hog.step = HOG_REFS; hog.i = 0; hog_next_ref(); }
      break; }
    case 0x0b:   // what we read
      if (hog.step == HOG_REFS && hog.i < hog.n) {
        if (n >= 3) { hog.rep[hog.i].id = d[1]; hog.rep[hog.i].type = d[2]; }
        hog.i++;
        hog_next_ref();
        break;
      }
      // fall through: the first piece of the map
    case 0x0d: {
      if (hog.step != HOG_MAP) break;
      int k = n - 1, room = (int)sizeof(hog.map) - hog.map_n;
      if (k > room) k = room;
      memcpy(hog.map + hog.map_n, d + 1, k);
      hog.map_n += k;
      if (n == ls->mtu && hog.map_n < (int)sizeof(hog.map)) {
        uint8_t p[5] = { 0x0c };
        put16(p + 1, hog.map_h); put16(p + 3, hog.map_n);
        ls->until = now_ms() + 30000;
        le_att(p, 5);
      } else hog_map_done();
      break; }
    case 0x13: if (hog.step == HOG_SUB && ls->state == LE_SUB) hog_ready(); break;
    case 0x09: if (hog_on && n >= 5 && d[1] == 3) bat_set(ls->addr, d[4]); break;
    case 0x01:
      if (n < 5) break;
      if (d[1] == 0x02) { if (ls->state == LE_MTU) hog_service(); }
      else if (d[1] == 0x04 && hog.step == HOG_ATTRS) { hog.step = HOG_REFS; hog.i = 0; hog_next_ref(); }
      else if (d[1] == 0x0c && hog.step == HOG_MAP) hog_map_done();   // nothing more to read
      else if (d[1] == 0x08 && hog_on) break;                          // no battery service
      else hog_fail(d[1] == 0x06 ? "This device is not a mouse" : "The mouse refused");
      break;
  }
}
