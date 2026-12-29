// Bluetooth LE for kbt: connect to a node (a MeshCore or Meshtastic radio), pair with the number it shows, talk to its
// serial service (the Nordic UART service) and hand the frames to meshd through a unix socket.
//   DIR/mesh.sock   a stream: "<" length (2 bytes, little endian) frame goes to the node; the node's frames come back as ">" length frame
//   DIR/lekeys      what is kept of a pairing, for the next connection (mode 0600; never written to a log)
// The same link serves a Low Energy mouse (hog.h) when the mesh and bitchat do not use it.
// Commands on DIR/ctl: leconnect ADDR [TYPE] | lepass NUMBER | ledisconnect | leforget ADDR
// Only legacy pairing with a number typed here (the node shows it): the part of the pairing that needs AES is aes.h.
#include "aes.h"
#include <sys/un.h>

enum { LE_OFF, LE_CONNECTING, LE_PAIR, LE_PIN, LE_PAIRING, LE_ENC, LE_MTU, LE_SVC, LE_CHR, LE_CCCD, LE_SUB, LE_READY, LE_FAILED };
typedef struct {
  int probe; uint32_t at;   // a test: does the node answer a plain ATT request when it stays quiet to the pairing
  int state;
  link_t *l;
  uint8_t addr[6], atype;
  char why[48];
  uint16_t mtu, svc_s, svc_e, h_rx, h_tx, h_cccd, chr_from;
  uint8_t rx_props;
  uint8_t preq[7], pres[7], tk[16], mrand[16], sconf[16], stk[16];
  uint8_t ltk[16], rnd[8], ediv[2];
  int have_ltk;
  int hid;  // this link is to a mouse (hog.h), not to a mesh radio
  int bc;   // this link is to a bitchat phone, not to a mesh radio: no pairing, its own service
  uint32_t until;
} les_t;
// One session for each thing that can be connected at once: a mesh radio or a bitchat phone, and a mouse. "ls" is the
// one at work; whoever enters for a link or a command sets it, and puts it back when it was called in between.
enum { S_NODE, S_MOUSE, N_SESS };
static les_t sess[N_SESS], *ls = &sess[S_NODE];
static les_t *session_of(const link_t *l) {
  for (int i = 0; i < N_SESS; i++) if (l && sess[i].l == l) return &sess[i];
  return NULL;
}
static int node_connecting(void) { return sess[S_NODE].state == LE_CONNECTING; }
static uint8_t own_addr[6];
static int mesh_listen = -1, mesh_cl = -1;
static const uint8_t NUS_SVC[16] = { 0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0, 0x93, 0xf3, 0xa3, 0xb5, 0x01, 0x00, 0x40, 0x6e };
static const uint8_t BC_SVC[16] = { 0x5c, 0x4b, 0x3a, 0x2c, 0x1d, 0x8e, 0x3f, 0x9b, 0x5a, 0x4c, 0x9e, 0x4a, 0x2d, 0x5e, 0x7b, 0xf4 };
static const uint8_t BC_CHR[16] = { 0x5d, 0x4c, 0x3b, 0x2a, 0x1f, 0x0e, 0x9d, 0x8c, 0x5b, 0x4a, 0xf6, 0xe5, 0xd4, 0xc3, 0xb2, 0xa1 };
static uint8_t bc_peer[6];
static uint32_t bc_tried;
static int bc_connecting(void) { return sess[S_NODE].bc && node_connecting(); }
static void bc_rx(const uint8_t *d, int n) {   // one notification, a line of hex in DIR/bc.rx for the channel program
  char path[300];
  snprintf(path, sizeof(path), "%s/bc.rx", dir);
  FILE *f = fopen(path, "a");
  if (!f) return;
  if (ftell(f) > 600000) { fclose(f); if (!(f = fopen(path, "w"))) return; }
  for (int i = 0; i < n; i++) fprintf(f, "%02x", d[i]);
  fputc('\n', f); fclose(f);
}
#define NUS_RX 2   // the 13th byte of the UUID differs: 6e400002 is what we write, 6e400003 what we hear

static void le_drop(void);
static void le_cancel(void);
static void hog_fail(const char *why);
static void hog_att(const uint8_t *d, int n);
static void le_set(int st, const char *why) {
  if (!ls->hid && st != LE_READY && !ls->bc && mesh_cl >= 0) { close(mesh_cl); mesh_cl = -1; }   // the app sees the link go
  if (!ls->hid && bc_link != (st == LE_READY && ls->bc)) { bc_link = !bc_link; ls->state = st; bc_write(); }
  ls->state = st; snprintf(ls->why, sizeof(ls->why), "%s", why ? why : ""); ls->until = now_ms() + 30000; dirty = 1; }
static void le_att(const uint8_t *d, int n) { if (ls->l) l2_send(ls->l, 4, d, n); }
static void le_smp(const uint8_t *d, int n) { if (ls->l) l2_send(ls->l, 6, d, n); }
static void le_fail(const char *why) {
  if (ls->hid) { hog_fail(why); return; }
  say("le: %s", why);
  le_drop();
  le_set(LE_FAILED, why);
}

// ---- what is kept of a pairing
static void le_keys_path(char *p, int n) { snprintf(p, n, "%s/lekeys", dir); }
static void hex_put(char *o, const uint8_t *b, int n) { for (int i = 0; i < n; i++) sprintf(o + 2 * i, "%02x", b[i]); }
static int hex_get(const char *s, uint8_t *b, int n) { for (int i = 0; i < n; i++) { unsigned v; if (sscanf(s + 2 * i, "%2x", &v) != 1) return 0; b[i] = v; } return 1; }
static void le_keys_load(void) {
  char path[256], line[160], a[18];
  FILE *f;
  ls->have_ltk = 0;
  le_keys_path(path, sizeof(path));
  addr_str(ls->addr, a);
  if (!(f = fopen(path, "r"))) return;
  while (fgets(line, sizeof(line), f))
    if (!strncmp(line, a, 17) && line[17] == ' ' && hex_get(line + 18, ls->ltk, 16) && line[50] == ' ' && hex_get(line + 51, ls->ediv, 2) && line[55] == ' ' && hex_get(line + 56, ls->rnd, 8)) ls->have_ltk = 1;
  fclose(f);
}
static void le_keys_edit(const char *keep_not, const char *add) {   // rewrite the file without one address, then add a line
  char path[256], tmp[260], line[160];
  FILE *f, *o;
  le_keys_path(path, sizeof(path));
  snprintf(tmp, sizeof(tmp), "%s.new", path);
  if (!(o = fopen(tmp, "w"))) return;
  chmod(tmp, 0600);
  if ((f = fopen(path, "r"))) { while (fgets(line, sizeof(line), f)) if (!keep_not || strncmp(line, keep_not, 17)) fputs(line, o); fclose(f); }
  if (add) fputs(add, o);
  fclose(o);
  rename(tmp, path);
}
static void le_keys_save(void) {
  char a[18], line[160];
  addr_str(ls->addr, a);
  snprintf(line, 19, "%s ", a);
  hex_put(line + 18, ls->ltk, 16); line[50] = ' '; hex_put(line + 51, ls->ediv, 2); line[55] = ' '; hex_put(line + 56, ls->rnd, 8); strcpy(line + 72, "\n");
  le_keys_edit(a, line);
  ls->have_ltk = 1;
}
static void le_forget(const uint8_t *a) { char s[18]; addr_str(a, s); le_keys_edit(s, NULL); }

// ---- the bridge to meshd
static void bridge_out(const uint8_t *d, int n) {
  uint8_t h[3] = { '>', (uint8_t)n, (uint8_t)(n >> 8) };
  if (mesh_cl < 0) return;
  if (write(mesh_cl, h, 3) != 3 || write(mesh_cl, d, n) != n) { close(mesh_cl); mesh_cl = -1; }
}
static void le_write(const uint8_t *d, int n) {
  uint8_t p[260];
  ls = &sess[S_NODE];
  if (ls->hid || ls->state != LE_READY || n < 1 || n > ls->mtu - 3 || n > 250) return;
  p[0] = ls->rx_props & 4 ? 0x52 : 0x12;
  put16(p + 1, ls->h_rx); memcpy(p + 3, d, n);
  le_att(p, n + 3);
}
static void bridge_in(void) {
  static uint8_t buf[600];
  static int have;
  int n;
  if (mesh_cl < 0) return;
  n = read(mesh_cl, buf + have, sizeof(buf) - have);
  if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) { close(mesh_cl); mesh_cl = -1; have = 0; return; }
  if (n < 0) return;
  have += n;
  while (have >= 3) {
    int len = buf[1] | buf[2] << 8;
    if (buf[0] != '<' || len > 400) { have = 0; return; }
    if (have < 3 + len) break;
    le_write(buf + 3, len);
    memmove(buf, buf + 3 + len, have - 3 - len);
    have -= 3 + len;
  }
}
static void bridge_accept(void) {
  int c = accept(mesh_listen, NULL, NULL);
  if (c < 0) return;
  if (mesh_cl >= 0) close(mesh_cl);
  fcntl(c, F_SETFL, O_NONBLOCK);
  mesh_cl = c;
}
static void bridge_open(void) {
  char path[256];
  struct sockaddr_un u = { .sun_family = AF_UNIX };
  snprintf(path, sizeof(path), "%s/mesh.sock", dir);
  unlink(path);
  snprintf(u.sun_path, sizeof(u.sun_path), "%s", path);
  if ((mesh_listen = socket(AF_UNIX, SOCK_STREAM, 0)) < 0) return;
  if (bind(mesh_listen, (struct sockaddr *)&u, sizeof(u)) || listen(mesh_listen, 1)) { close(mesh_listen); mesh_listen = -1; return; }
  chmod(path, 0600);
  fcntl(mesh_listen, F_SETFL, O_NONBLOCK);
}

#include "hog.h"
// ---- ATT: find the serial service, switch on its notifications
static void att_mtu(void) { uint8_t p[3] = { 0x02, 247, 0 }; if (ls->bc) put16(p + 1, 517); le_set(LE_MTU, NULL); le_att(p, 3); }
static void att_find_service(void) {
  uint8_t p[23] = { 0x06, 1, 0, 0xff, 0xff, 0x00, 0x28 };
  memcpy(p + 7, ls->bc ? BC_SVC : NUS_SVC, 16);
  le_set(LE_SVC, NULL);
  le_att(p, 23);
}
static void att_chars(uint16_t from) {
  uint8_t p[7] = { 0x08 };
  put16(p + 1, from); put16(p + 3, ls->svc_e); put16(p + 5, 0x2803);
  ls->chr_from = from;
  le_set(LE_CHR, NULL);
  le_att(p, 7);
}
static void att_ready_check(void) {
  if (!ls->h_rx || !ls->h_tx) { le_fail("The node has no serial service"); return; }
  uint8_t p[5] = { 0x04 };
  put16(p + 1, ls->h_tx + 1); put16(p + 3, ls->svc_e);
  le_set(LE_CCCD, NULL);
  le_att(p, 5);
}
static void att_rx(const uint8_t *d, int n) {
  if (!ls->l || n < 1) return;
  if (ls->hid) { hog_att(d, n); return; }
  switch (d[0]) {
    case 0x01:   // an error answer
      if (n < 5) break;
      if (d[1] == 0x06 || (d[1] == 0x08 && ls->state == LE_CHR && d[4] == 0x0a)) {
        if (d[1] == 0x06) le_fail("The node has no serial service");
        else att_ready_check();
      } else if (d[1] == 0x04 || d[1] == 0x12) le_fail(d[4] == 0x05 || d[4] == 0x0f || d[4] == 0x08 ? "The node wants a pairing" : "The node refused");
      break;
    case 0x02: { uint8_t p[3] = { 0x03, 23, 0 }; if (ls->bc) put16(p + 1, 517); le_att(p, 3); break; }
    case 0x04: case 0x06: case 0x08: case 0x0a: case 0x10:   // the phone looks at what we offer: nothing
      if (ls->bc && n >= 3) { uint8_t p[5] = { 0x01, d[0], d[1], d[2], 0x0a }; le_att(p, 5); }
      break;
    case 0x03: if (n >= 3 && ls->state == LE_MTU) { uint16_t m = le16(d + 1); ls->mtu = m < 23 ? 23 : m > (ls->bc ? 517 : 247) ? (ls->bc ? 517 : 247) : m; att_find_service(); } break;
    case 0x07: if (n >= 5 && ls->state == LE_SVC) { ls->svc_s = le16(d + 1); ls->svc_e = le16(d + 3); att_chars(ls->svc_s); } break;
    case 0x09:   // characteristics: length, then handle, properties, value handle, UUID
      if (n < 2 || ls->state != LE_CHR) break;
      for (int i = 2; i + d[1] <= n; i += d[1]) {
        if (!ls->bc && d[1] == 21 && !memcmp(d + i + 5, NUS_SVC, 12) && !memcmp(d + i + 18, NUS_SVC + 13, 3)) {   // the same UUID but for the 13th byte
          if (d[i + 17] == NUS_RX) { ls->h_rx = le16(d + i + 3); ls->rx_props = d[i + 2]; }
          else if (d[i + 17] == 3) ls->h_tx = le16(d + i + 3);
        }
        if (ls->bc && d[1] == 21 && !memcmp(d + i + 5, BC_CHR, 16)) ls->h_rx = ls->h_tx = le16(d + i + 3);
        ls->chr_from = le16(d + i) + 1;
      }
      if (ls->h_rx && ls->h_tx) att_ready_check(); else if (ls->chr_from <= ls->svc_e) att_chars(ls->chr_from); else att_ready_check();
      break;
    case 0x05:   // the descriptors after the notifying characteristic
      if (n < 2 || ls->state != LE_CCCD) break;
      { int w = d[1] == 1 ? 4 : 18;
        for (int i = 2; i + w <= n; i += w) if (d[1] == 1 && le16(d + i + 2) == 0x2902) ls->h_cccd = le16(d + i); }
      if (!ls->h_cccd) { le_fail("The node cannot notify"); break; }
      { uint8_t p[5] = { 0x12 }; put16(p + 1, ls->h_cccd); p[3] = 1; p[4] = 0; le_set(LE_SUB, NULL); le_att(p, 5); }
      break;
    case 0x13: if (ls->state == LE_SUB) { le_set(LE_READY, NULL); say(ls->bc ? "bitchat: connected, listening (mtu %d)" : "le: ready (mtu %d)", ls->mtu); } break;
    case 0x1b: if (n > 3 && le16(d + 1) == ls->h_tx && ls->state == LE_READY) { if (ls->bc) bc_rx(d + 3, n - 3); else bridge_out(d + 3, n - 3); } break;
    case 0x1d: { uint8_t p = 0x1e; le_att(&p, 1); break; }
  }
}

// ---- SMP, legacy pairing, we type the number the node shows
static void le_random(uint8_t *o, int n) { FILE *f = fopen("/dev/urandom", "r"); if (!f || fread(o, 1, n, f) != (size_t)n) for (int i = 0; i < n; i++) o[i] = rand() ^ now_ms(); if (f) fclose(f); }
static void le_confirm(const uint8_t *r, uint8_t *out) { smp_c1(ls->tk, r, ls->preq, ls->pres, 0, own_addr, ls->atype, ls->addr, out); }
static void le_start_enc(const uint8_t *ltk, const uint8_t *rnd, const uint8_t *ediv) {
  uint8_t p[28];
  put16(p, ls->l->handle); memcpy(p + 2, rnd, 8); memcpy(p + 10, ediv, 2); memcpy(p + 12, ltk, 16);
  if (ls->hid) { ls->state = LE_ENC; ls->until = now_ms() + 30000; } else le_set(LE_ENC, NULL);
  cmd(0x2019, p, 28);
}
static void le_pair_request(void) {
  static const uint8_t req[7] = { 0x01, 0x02, 0x00, 0x05, 16, 0x00, 0x01 };   // keyboard only, bonding and a number, we give no keys, we want its key
  memcpy(ls->preq, req, 7);
  le_set(LE_PAIR, NULL);
  le_smp(req, 7);
  ls->at = now_ms(); ls->probe = 0;
  say("le: asked to pair (credits %d, buffer %d)", le_credits, le_buf_len);
}
static void le_pass(const char *s) {
  uint8_t c[17] = { 0x03 };
  unsigned v;
  if (ls->state != LE_PIN || strlen(s) != 6 || sscanf(s, "%u", &v) != 1) return;
  memset(ls->tk, 0, 16);
  ls->tk[0] = v; ls->tk[1] = v >> 8; ls->tk[2] = v >> 16; ls->tk[3] = v >> 24;
  le_random(ls->mrand, 16);
  le_confirm(ls->mrand, c + 1);
  if (ls->hid) { ls->state = LE_PAIRING; ls->until = now_ms() + 30000; } else le_set(LE_PAIRING, NULL);
  le_smp(c, 17);
}
static void smp_rx(const uint8_t *d, int n) {
  if (!ls->l || n < 1) return;
  say("le: pairing message %02x, %d bytes, state %d", d[0], n, ls->state);
  switch (d[0]) {
    case 0x02:   // its answer: who types what
      if (n < 7 || ls->state != LE_PAIR) break;
      memcpy(ls->pres, d, 7);
      if (ls->hid || d[1] == 0x03) { ls->state = LE_PIN; le_pass("000000"); }   // no keys, no screen: just works
      else if (d[1] == 0x02) le_fail("The node wants a number typed in on both sides");
      else { le_set(LE_PIN, NULL); say("le: waiting for the number"); }
      break;
    case 0x03:   // its confirm value: now our random value
      if (n < 17 || ls->state != LE_PAIRING) break;
      memcpy(ls->sconf, d + 1, 16);
      { uint8_t p[17] = { 0x04 }; memcpy(p + 1, ls->mrand, 16); le_smp(p, 17); }
      break;
    case 0x04: {   // its random value: check the number, then the short term key
      uint8_t want[16];
      if (n < 17 || ls->state != LE_PAIRING) break;
      le_confirm(d + 1, want);
      if (memcmp(want, ls->sconf, 16)) { le_fail("Wrong number"); break; }
      smp_s1(ls->tk, d + 1, ls->mrand, ls->stk);
      { uint8_t zero8[8] = { 0 }, zero2[2] = { 0 }; le_start_enc(ls->stk, zero8, zero2); }
      break; }
    case 0x05: { char m[48]; snprintf(m, sizeof(m), d[1] == 0x04 || d[1] == 0x01 ? "Wrong number" : "Pairing refused (%u)", n > 1 ? d[1] : 0); le_fail(m); break; }
    case 0x06: if (n >= 17) memcpy(ls->ltk, d + 1, 16); break;             // its long term key
    case 0x07: if (n >= 11) { memcpy(ls->ediv, d + 1, 2); memcpy(ls->rnd, d + 3, 8); le_keys_save(); } break;   // and what goes with it
  }
}

// ---- the link
static void le_cancel(void) { cmd(0x200e, NULL, 0); le_cancelling = now_ms() | 1; }   // no new connect until it is done
static void le_cid(link_t *l, uint16_t cid, const uint8_t *d, int n) {
  if (!bc_link && !(ls->hid && ls->state == LE_READY)) say("le: channel %u, %d bytes", cid, n);
  if (!(ls = session_of(l))) { ls = &sess[S_NODE]; return; }
  if (cid == 4) att_rx(d, n);
  else if (cid == 6) smp_rx(d, n);
  else if (cid == 5 && ls->hid && n >= 12 && d[0] == 0x12) {   // a mouse asks to sleep between reports: yes
    uint8_t p[6] = { 0x13, d[1], 2, 0, 0, 0 }, u[14] = { 0 };
    l2_send(l, 5, p, 6);
    put16(u, l->handle); memcpy(u + 2, d + 4, 8);
    cmd(0x2013, u, 14);
  }
  else if (cid == 5 && n >= 4 && d[0] == 0x12) {   // it asks to change the connection: no
    uint8_t p[6] = { 0x13, d[1], 2, 0, 1, 0 };
    l2_send(l, 5, p, 6);
  }
}
static void le_enc_event(link_t *l, uint8_t status, uint8_t on) {
  les_t *x = session_of(l);
  if (!x) return;
  ls = x;
  if (status || !on) {
    if (ls->hid && ls->have_ltk) {
      dev_t_ *x = dev_find(ls->addr);
      if (x) { char m[64]; x->stale = 1; snprintf(m, sizeof(m), "Pair again: %.40s", x->name); note(m); }
      hog_fail("The mouse no longer knows this Kindle");
      return;
    }
    if (ls->have_ltk && ls->state == LE_ENC) { le_forget(ls->addr); ls->have_ltk = 0; say("le: the key no longer fits, pairing again"); le_pair_request(); return; }
    le_fail("Encryption failed");
    return;
  }
  ls->l->encrypted = 1;
  att_mtu();
}
static uint32_t node_again;   // when to try the node once more, after the mouse made way
static int node_retried;
static void le_drop(void);
static void node_failed(const char *why) {
  les_t *m = &sess[S_MOUSE];
  uint8_t a[6], atype = ls->atype, bc = ls->bc;
  memcpy(a, ls->addr, 6);
  le_fail(why);
  if (node_retried || !m->l || !m->l->up) return;
  say("le: perhaps no room beside the mouse: it makes way");
  ls = m; le_drop(); le_set(LE_OFF, NULL); hog.retry = now_ms() + 20000;
  ls = &sess[S_NODE];
  memcpy(ls->addr, a, 6); ls->atype = atype; ls->bc = bc;
  node_retried = 1; node_again = (now_ms() + 700) | 1;
}
static void le_connect(const uint8_t *a, int atype) {
  uint8_t p[25] = { 0 };
  node_again = 0;
  hog_unwait();
  ls = &sess[S_MOUSE];
  if (ls->state == LE_CONNECTING) hog_fail("The mesh connected at the same time");
  ls = &sess[S_NODE];
  le_drop();
  memset(ls, 0, sizeof(*ls));
  memcpy(ls->addr, a, 6); ls->atype = atype;
  le_scan(0);
  if (!(ls->l = link_new(a, 1))) return;
  ls->l->le = 1;
  le_keys_load();
  put16(p, 0x60); put16(p + 2, 0x30); p[4] = 0; p[5] = atype; memcpy(p + 6, a, 6); p[12] = 0;
  put16(p + 13, 0x18); put16(p + 15, 0x28); put16(p + 17, 0); put16(p + 19, 0xc8);
  fm_pause();
  cmd(0x200d, p, 25);
  le_set(LE_CONNECTING, NULL);
}
static void le_connected(const uint8_t *p, int enhanced) {   // LE Connection Complete
  link_t *l = link_by_addr(p + 5);
  les_t *x = session_of(l);
  if (p[0] == 0x02) { le_cancelling = 0; return; }   // a connect we cancelled
  if (p[0])   // an error's other fields may be empty: it belongs to the connect being made
    for (int i = 0; i < N_SESS; i++) if (sess[i].state == LE_CONNECTING && sess[i].l && !sess[i].l->up) { x = &sess[i]; l = x->l; }
  if (!x) {   // it came through just as we gave up: nobody would ever close it
    l = link_by_handle(le16(p + 1) & 0x0fff);
    if (!p[0] && !l) cmd_handle(0x0406, le16(p + 1) & 0x0fff, 0x13);
    return;
  }
  ls = x;
  if (p[0]) { l->used = 0; ls->l = NULL; if (ls->hid) { hog.waiting = 0; le_fail("Could not connect"); } else node_failed("Could not connect"); return; }
  if (l->up && l->handle == (le16(p + 1) & 0x0fff)) return;   // the chip tells twice: connection complete and enhanced
  l->up = 1; l->handle = le16(p + 1) & 0x0fff;
  (void)enhanced;
  int o = enhanced ? 23 : 11;
  if (ls->hid && hog.waiting) { hog.waiting = 0; ls->until = now_ms() + 30000; }
  cmd_handle(0x1405, l->handle, -1);   // does the chip know the link, and how loud is the node
  cmd_handle(0x2015, l->handle, -1);
  say("le: connected, handle %03x, role %u, interval %u, latency %u, timeout %u", l->handle, p[3], le16(p + o), le16(p + o + 2), le16(p + o + 4));
  if (ls->bc) att_mtu(); else if (ls->have_ltk) le_start_enc(ls->ltk, ls->rnd, ls->ediv); else if (!ls->hid) le_pair_request(); else if (is_pairing) hog_pair_request(); else hog_fail("Pair the mouse again");
}
static void bc_connect(const uint8_t *a, int atype) {   // one phone is enough: it passes on what the others say
  uint8_t p[25] = { 0 };
  if (sess[S_MOUSE].state == LE_CONNECTING && !hog.waiting) return;
  hog_unwait();
  ls = &sess[S_NODE];
  if (ls->state != LE_OFF && ls->state != LE_FAILED) return;
  if (!memcmp(bc_peer, a, 6) && now_ms() - bc_tried < 8000) return;   // a first attempt often fails (reason 3e)
  memcpy(bc_peer, a, 6); bc_tried = now_ms();
  le_drop();
  memset(ls, 0, sizeof(*ls));
  memcpy(ls->addr, a, 6); ls->atype = atype; ls->bc = 1;
  le_scan(0);
  if (!(ls->l = link_new(a, 1))) return;
  ls->l->le = 1;
  put16(p, 0x60); put16(p + 2, 0x30); p[4] = 0; p[5] = atype; memcpy(p + 6, a, 6); p[12] = 1;
  put16(p + 13, 0x18); put16(p + 15, 0x28); put16(p + 17, 0); put16(p + 19, 0xc8);
  fm_pause();
  cmd(0x2005, bc_own, 6);
  cmd(0x200d, p, 25);
  le_set(LE_CONNECTING, NULL);
}
static void bc_send(const char *hex) {   // one packet of the channel program, as a write without a response
  ls = &sess[S_NODE];
  uint8_t p[520] = { 0x52 };
  int n = 3;
  unsigned v;
  if (!ls->bc || ls->state != LE_READY) return;
  while (n < (int)sizeof(p) && n < ls->mtu && sscanf(hex, "%2x", &v) == 1) { p[n++] = v; hex += 2; }
  if (*hex || n <= 3) return;
  put16(p + 1, ls->h_rx);
  le_att(p, n);
}
static void bc_drop(void) {
  ls = &sess[S_NODE];
  if (!ls->bc) return;
  le_drop();
  le_set(LE_OFF, NULL);
}
static void le_gone(link_t *l) {
  les_t *x = session_of(l);
  if (!x) return;
  ls = x;
  if (!ls->hid && bc_link) { bc_link = 0; bc_write(); }
  ls->l = NULL;
  if (ls->hid && hog_on) { mouse_input(0, 0, 0, 0); hog_on = 0; input_unused(); bat_forget(ls->addr); }
  if (ls->hid) { if (is_pairing && !memcmp(pairing, ls->addr, 6)) pair_fail("Pairing failed"); hog.retry = now_ms() + 2000; }
  if (ls->state != LE_FAILED) le_set(LE_OFF, NULL);
}
static void session_tick(void);
static void le_tick(void) {
  les_t *n = &sess[S_NODE];
  if (node_again && (int32_t)(now_ms() - node_again) > 0) {
    uint8_t a[6], atype = n->atype;
    memcpy(a, n->addr, 6); node_again = 0;
    if (n->bc) { bc_tried = 0; n->state = LE_OFF; bc_connect(a, atype); } else le_connect(a, atype);
  }
  if (n->state == LE_READY) node_retried = 0;
  if (le_cancelling && (int32_t)(now_ms() - le_cancelling) > 1000) le_cancelling = 0;
  for (int i = 0; i < N_SESS; i++) { ls = &sess[i]; if (!(ls->hid && hog.waiting)) session_tick(); }
}
static void session_tick(void) {
  if (bc_connecting() && (int32_t)(now_ms() - ls->until + 20000) > 0) { say("bitchat: the phone did not answer"); bc_drop(); return; }
  if (ls->state == LE_PAIR && ls->l && !ls->hid && !ls->probe && (int32_t)(now_ms() - ls->at) > 2500) { uint8_t m[3] = { 0x02, 247, 0 }; ls->probe = 1; say("le: no answer yet, trying a plain ATT request"); le_att(m, 3); }
  if (ls->state && ls->state != LE_FAILED && ls->state != LE_PIN && ls->state != LE_READY && (int32_t)(now_ms() - ls->until) > 0) le_fail("The node did not answer");
  if (ls->state == LE_PIN && (int32_t)(now_ms() - ls->until) > 120000) le_fail("No number typed");
}
static void le_state_write(FILE *f) {
  ls = &sess[S_NODE];
  static const char *name[] = { "off", "connecting", "pairing", "pin", "pairing", "pairing", "finding", "finding", "finding", "finding", "finding", "ready", "failed" };
  char a[18];
  if (!ls->state || ls->bc || ls->hid) return;
  addr_str(ls->addr, a);
  fprintf(f, "lec|%s|%s|%s\n", name[ls->state], a, ls->why);
}
