// kbt: the Kindle's Bluetooth in one program of our own: music to a speaker or headphones (A2DP source, SBC)
// and a classic Bluetooth keyboard, at the same time. No Bluetooth library: it talks HCI (H4) to the chip on
// /dev/stpbt. Amazon's Bluetooth services must be stopped. Bluetooth Low Energy is not spoken.
//
//   kbt -d DIR -a FIFO [-b bt_config.conf] [-k pairing_keys.json] [-n devices.conf]
//     DIR/keys    pairings (address, link key, type, kind, name); mode 0600
//     DIR/ctl     commands, one a line: scan | pair ADDR | connect ADDR | disconnect ADDR | remove ADDR | quit
//     DIR/state   what System > Bluetooth shows (the lines keyboard.lua writes)
//     FIFO        sound to play: 44.1 kHz, 16 bit, stereo
//     -b, -k      take over the pairings Amazon's stack and kindle-hid-passthrough made
//   BTMUSIC_GAIN: file with the volume 0-100. BTMUSIC_KEYS: file the speaker's buttons are appended to.
//   For tests: KBT_HCI = a unix socket instead of /dev/stpbt, KBT_UHID = a file instead of /dev/uhid.
// It never logs keys pressed or link keys.
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/uhid.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include "sbc.h"
#include "cvsd.h"

#define RATE 44100
#define BITPOOL 53
enum { PSM_SDP = 0x01, PSM_RFCOMM = 0x03, PSM_AVCTP = 0x17, PSM_AVDTP = 0x19, PSM_HIDC = 0x11, PSM_HIDI = 0x13, PSM_AAP = 0x1001 };
#define OUR_MTU 1017

typedef struct { int used; uint8_t addr[6], key[16]; int type; char kind, name[48]; int stale, away, fail; uint32_t fail_at; } dev_t_;   // kind: k keyboard, a audio, m Low Energy mouse (type: its address type)
typedef struct { uint8_t addr[6], cod[3]; char name[48]; int named; } found_t;
typedef struct {
  int used, up, outgoing, encrypted, authing, inflight, le, closing;   // closing: we hung up, its end not yet heard
  uint16_t handle;
  uint8_t addr[6];
  uint32_t since;
  int rx_len, rx_need;
  uint8_t rx[2100];
  int napping;   // the link is in sniff mode
} link_t;
typedef struct {
  int used, state, incoming, cfg_in, cfg_out, media;   // state: 1 wait encryption, 2 connecting, 3 config, 4 open
  link_t *l;
  uint16_t psm, scid, dcid, mtu;
  uint8_t id, use;   // use: 1 for the Xiaomi buds' own channels, 0 for everything else
} chan_t;

// Bluetooth LE: what is on the air nearby. An active scan: the chip asks each device for its scan answer (where MeshCore keeps its name)
typedef struct { uint8_t addr[6], atype, connectable; int8_t rssi; char name[32]; uint16_t company; uint8_t nus, seen_n, hid; uint32_t at;  } le_t;   // hid: 1 a HID device, 2 it says keyboard
static le_t lefound[24];
static int le_scanning;
static uint32_t le_until;

static dev_t_ devs[12];
static found_t found[16];
static int nfound, scanning, naming = -1;
#define LINKS 6
static link_t links[LINKS];   // speaker, keyboard, the Low Energy ones and one being hung up
static uint32_t le_cancelling;
static chan_t chans[20];

static int hci_fd = -1, uhid_fd = -1, audio_fd = -1, ctl_fd = -1, dirty = 1;
static const char *dir, *fifo_path;
static uint8_t adapter[6];
static int have_adapter;
static volatile sig_atomic_t stop;

static uint8_t pairing[6];
static int is_pairing;
static uint32_t pairing_until;
static char pin_shown[8], message[64];

static uint32_t now_ms(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}
static void say(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt); vprintf(fmt, ap); va_end(ap);
  putchar('\n');
  fflush(stdout);
}
static void note(const char *m) { snprintf(message, sizeof(message), "%s", m); dirty = 1; }
static uint16_t le16(const uint8_t *p) { return p[0] | p[1] << 8; }
static void put16(uint8_t *p, uint16_t v) { p[0] = v; p[1] = v >> 8; }

// addresses are kept the way HCI sends them (little end first)
static void addr_str(const uint8_t *a, char *s) { sprintf(s, "%02X:%02X:%02X:%02X:%02X:%02X", a[5], a[4], a[3], a[2], a[1], a[0]); }
static int addr_parse(const char *s, uint8_t *a) {
  unsigned v[6];
  if (sscanf(s, "%2x:%2x:%2x:%2x:%2x:%2x", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) != 6) return 0;
  for (int i = 0; i < 6; i++) a[i] = v[5 - i];
  return 1;
}
static dev_t_ *dev_find(const uint8_t *a) {
  for (int i = 0; i < 12; i++) if (devs[i].used && !memcmp(devs[i].addr, a, 6)) return &devs[i];
  return NULL;
}
static dev_t_ *dev_add(const uint8_t *a) {
  dev_t_ *d = dev_find(a);
  for (int i = 0; !d && i < 12; i++) if (!devs[i].used) d = &devs[i];
  if (!d) d = &devs[11];
  if (!d->used || memcmp(d->addr, a, 6)) { memset(d, 0, sizeof(*d)); d->used = 1; memcpy(d->addr, a, 6); d->kind = '?'; d->type = -1; }
  return d;
}

// without a search hit to go by, a new device counts as a keyboard: AirPods are one by their name anyway
static void kind_by_name(dev_t_ *d) { if (strstr(d->name, "AirPods")) d->kind = 'a'; }

static void set_name_utf8(char *to, const char *from) {   // UTF-8 in, Windows-1252 (Latin part) out
  int n = 0, max = strlen(from);
  for (int i = 0; i < max && from[i] && n < 30; i++) {
    unsigned c = (uint8_t)from[i];
    if (c >= 0xc0 && i + 1 < max) { c = c < 0xc4 ? ((c & 0x1f) << 6 | (from[i + 1] & 0x3f)) : '?'; while (i + 1 < max && (from[i + 1] & 0xc0) == 0x80) i++; }
    to[n++] = c < 32 || c == '|' ? ' ' : c;
  }
  to[n] = 0;
}

// ---- pairing data ----
static void keys_save(void) {
  char path[256], tmp[260], a[18];
  snprintf(path, sizeof(path), "%s/keys", dir);
  snprintf(tmp, sizeof(tmp), "%s.new", path);
  int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
  FILE *f = fd < 0 ? NULL : fdopen(fd, "w");
  if (!f) return;
  for (int i = 0; i < 12; i++) {
    if (!devs[i].used || devs[i].type < 0) continue;
    addr_str(devs[i].addr, a);
    fprintf(f, "%s ", a);
    for (int k = 0; k < 16; k++) fprintf(f, "%02x", devs[i].key[k]);
    fprintf(f, " %d %c %s\n", devs[i].type, devs[i].kind, devs[i].name);
  }
  fclose(f);
  rename(tmp, path);
}
static int hex16(const char *s, uint8_t *k, int reversed) {
  for (int i = 0; i < 16; i++) {
    unsigned v;
    if (!isxdigit((unsigned char)s[2 * i]) || !isxdigit((unsigned char)s[2 * i + 1]) || sscanf(s + 2 * i, "%2x", &v) != 1) return 0;
    k[reversed ? 15 - i : i] = v;
  }
  return 1;
}
static void keys_load(void) {
  char path[256], line[256], a[20], k[40], kind;
  int type;
  snprintf(path, sizeof(path), "%s/keys", dir);
  FILE *f = fopen(path, "r");
  if (!f) return;
  while (fgets(line, sizeof(line), f)) {
    int off = 0;
    uint8_t addr[6], key[16];
    if (sscanf(line, "%19s %39s %d %c %n", a, k, &type, &kind, &off) < 4 || !addr_parse(a, addr) || !hex16(k, key, 0)) continue;
    dev_t_ *d = dev_add(addr);
    memcpy(d->key, key, 16); d->type = type; d->kind = kind;
    line[strcspn(line, "\r\n")] = 0;
    snprintf(d->name, sizeof(d->name), "%s", off ? line + off : "");
    kind_by_name(d);
  }
  fclose(f);
}
// Amazon's file (Bluedroid): [address] sections; the link key is stored byte-reversed. Ours win over theirs.
static void import_amazon(const char *path) {
  char line[1024], k[40] = "", name[48] = "";
  uint8_t addr[6], key[16];
  int in_dev = 0, type = -1, audio = 0, keyboard = 0;
  FILE *f = path ? fopen(path, "r") : NULL;
  if (!f) return;
  for (;;) {
    char *s = fgets(line, sizeof(line), f);
    if (!s || line[0] == '[') {
      if (in_dev && type >= 0 && !dev_find(addr) && hex16(k, key, 1) && (audio || keyboard)) {
        dev_t_ *d = dev_add(addr);
        memcpy(d->key, key, 16); d->type = type; d->kind = audio ? 'a' : 'k';
        snprintf(d->name, sizeof(d->name), "%s", name);
      }
      if (!s) break;
      in_dev = addr_parse(line + 1, addr);
      k[0] = name[0] = 0; type = -1; audio = keyboard = 0;
      continue;
    }
    line[strcspn(line, "\r\n")] = 0;
    if (!strncmp(line, "Address = ", 10)) have_adapter = addr_parse(line + 10, adapter);
    else if (!strncmp(line, "LinkKey = ", 10)) snprintf(k, sizeof(k), "%.32s", line + 10);
    else if (!strncmp(line, "LinkKeyType = ", 14)) type = atoi(line + 14);
    else if (!strncmp(line, "Name = ", 7)) snprintf(name, sizeof(name), "%.47s", line + 7);
    else if (!strncmp(line, "DevClass = ", 11)) { unsigned long c = strtoul(line + 11, NULL, 0); keyboard |= (c & 0x1f00) == 0x500 && (c & 0x40); audio |= (c & 0x1f00) == 0x400; }
    else if (!strncmp(line, "Service = ", 10)) { audio |= strstr(line, "0000110b-") != NULL; keyboard |= strstr(line, "00001124-") != NULL; }
  }
  fclose(f);
}
// kindle-hid-passthrough: "XX:XX:XX:XX:XX:XX/P": { "link_key": { ... "value": "32 hex" }, "link_key_type": n }
static void import_khp(const char *path) {
  static char t[16384];
  FILE *f = path ? fopen(path, "r") : NULL;
  if (!f) return;
  size_t n = fread(t, 1, sizeof(t) - 1, f);
  fclose(f);
  t[n] = 0;
  for (char *p = t; (p = strchr(p, '"')) != NULL; p++) {
    uint8_t addr[6], key[16];
    if (strlen(p) < 19 || p[3] != ':' || p[6] != ':' || !addr_parse(p + 1, addr) || dev_find(addr)) continue;
    char *end = strstr(p + 19, "/P\"");   // only up to the next device
    char *v = strstr(p, "\"link_key\""), *next = NULL;
    for (char *q = p + 19; (q = strchr(q, '"')) != NULL; q++) if (strlen(q) > 18 && q[3] == ':' && q[6] == ':' && q[9] == ':') { next = q; break; }
    (void)end;
    if (!v || (next && v > next) || !(v = strstr(v, "\"value\"")) || !(v = strchr(v + 7, '"')) || !hex16(v + 1, key, 0)) continue;
    char *ty = strstr(p, "\"link_key_type\"");
    dev_t_ *d = dev_add(addr);
    memcpy(d->key, key, 16);
    d->type = ty && (!next || ty < next) && (ty = strchr(ty, ':')) ? atoi(ty + 1) : 0;
    d->kind = 'k';
  }
}

// passthrough's devices.conf: "ADDRESS PROTOCOL NAME", the names to its pairings (ours speak classic only)
static void import_names(const char *path) {
  char line[256], a[20], proto[10];
  FILE *f = path ? fopen(path, "r") : NULL;
  if (!f) return;
  while (fgets(line, sizeof(line), f)) {
    uint8_t addr[6];
    int off = 0;
    if (sscanf(line, "%19s %9s %n", a, proto, &off) < 2 || !addr_parse(a, addr)) continue;
    dev_t_ *d = dev_find(addr);
    if (!d) continue;
    if (!strcmp(proto, "ble")) { d->used = 0; say("a Low Energy keyboard is left out: not spoken here"); continue; }
    line[strcspn(line, "\r\n")] = 0;
    if (off && line[off] && !d->name[0]) set_name_utf8(d->name, line + off);
  }
  fclose(f);
}

// ---- HCI ----
static uint8_t cmdq[32][260];
static int cmdq_head, cmdq_n, cmd_busy;
static uint32_t cmd_at;
static uint8_t aclq[64][1100];
static int aclq_len[64], aclq_head, aclq_n, acl_max = 27, credits = 1;
static int le_buf_len, le_buf_n, le_credits;   // the chip's own buffers for LE links, when it has them (else they share the others)

static void hci_write(const uint8_t *p, int n) {
  for (int tries = 0; n > 0 && tries < 200; tries++) {
    int w = write(hci_fd, p, n);
    if (w > 0) { p += w; n -= w; continue; }
    if (w < 0 && errno != EAGAIN && errno != EINTR) break;
    usleep(1000);
  }
  if (n) say("chip: write failed");
}
static void cmd_pump(void) {
  if (cmd_busy && now_ms() - cmd_at > 3000) cmd_busy = 0;
  if (cmd_busy || !cmdq_n) return;
  uint8_t *c = cmdq[cmdq_head];
  if (le_cancelling && le16(c + 1) == 0x200d) return;
  hci_write(c, 4 + c[3]);
  cmdq_head = (cmdq_head + 1) % 32; cmdq_n--;
  cmd_busy = 1; cmd_at = now_ms();
}
static void cmd(uint16_t op, const void *params, int n) {
  if (cmdq_n == 32) { say("chip: too many commands waiting"); return; }
  uint8_t *c = cmdq[(cmdq_head + cmdq_n++) % 32];
  c[0] = 1; put16(c + 1, op); c[3] = n;
  if (n) memcpy(c + 4, params, n);
  cmd_pump();
}
static void cmd_addr(uint16_t op, const uint8_t *a) { cmd(op, a, 6); }
static void cmd_handle(uint16_t op, uint16_t h, int extra) {   // handle, and one more byte when extra >= 0
  uint8_t p[3] = { h, h >> 8, extra };
  cmd(op, p, extra >= 0 ? 3 : 2);
}

static int le_logging(void);   // true while an LE link is being set up (le.h)
static void acl_pump(void) {
  while (aclq_n) {
    uint8_t *p = aclq[aclq_head];
    uint16_t h = le16(p + 1) & 0x0fff;
    int isle = 0;
    for (int i = 0; i < LINKS; i++) if (links[i].used && links[i].handle == h && links[i].le) isle = 1;
    int *pool = isle && le_buf_n ? &le_credits : &credits;
    if (*pool <= 0) break;
    if (isle && le_logging()) say("le: sending handle %04x, %d bytes, channel %u, first byte %02x", le16(p + 1), aclq_len[aclq_head], le16(p + 7), p[9]);
    hci_write(p, aclq_len[aclq_head]);
    for (int i = 0; i < LINKS; i++) if (links[i].used && links[i].handle == h) links[i].inflight++;
    aclq_head = (aclq_head + 1) % 64; aclq_n--; (*pool)--;
  }
}
// one L2CAP frame, cut into as many ACL packets as the chip wants
static void l2_send(link_t *l, uint16_t cid, const uint8_t *data, int n) {
  static uint8_t frame[1600];
  if (n + 4 > (int)sizeof(frame)) return;
  put16(frame, n); put16(frame + 2, cid);
  memcpy(frame + 4, data, n);
  int total = n + 4, max = l->le && le_buf_len ? le_buf_len : acl_max > 1090 ? 1090 : acl_max, pieces = (total + max - 1) / max;
  if (aclq_n + pieces > 64) return;   // the other side is not taking it: drop the whole frame
  for (int off = 0; off < total; off += max) {
    int len = total - off > max ? max : total - off, i = (aclq_head + aclq_n++) % 64;
    uint8_t *p = aclq[i];
    p[0] = 2;
    put16(p + 1, l->handle | (off ? 0x1000 : l->le ? 0x0000 : 0x2000));   // an LE link has no automatic flush: first piece, not flushable (as BTstack does); classic: automatically flushable
    put16(p + 3, len);
    memcpy(p + 5, frame + off, len);
    aclq_len[i] = 5 + len;
  }
  acl_pump();
}

// ---- L2CAP ----
static uint16_t next_cid = 0x40;
static uint8_t next_id = 1;
static void chan_open(chan_t *c);
static void chan_closed(chan_t *c);

static void sig(link_t *l, uint8_t code, uint8_t id, const uint8_t *data, int n) {
  uint8_t p[64];
  p[0] = code; p[1] = id; put16(p + 2, n);
  if (n) memcpy(p + 4, data, n);
  l2_send(l, 1, p, n + 4);
}
static chan_t *chan_new(link_t *l, uint16_t psm, int incoming) {
  for (int i = 0; i < 20; i++) if (!chans[i].used) {
    chan_t *c = &chans[i];
    memset(c, 0, sizeof(*c));
    c->used = 1; c->l = l; c->psm = psm; c->incoming = incoming; c->mtu = 672;
    if (next_cid >= 0x7000) next_cid = 0x40;
    c->scid = next_cid++;
    return c;
  }
  return NULL;
}
static chan_t *chan_by_scid(link_t *l, uint16_t cid) {
  for (int i = 0; i < 20; i++) if (chans[i].used && chans[i].l == l && chans[i].scid == cid) return &chans[i];
  return NULL;
}
static chan_t *chan_of(link_t *l, uint16_t psm, int media) {
  for (int i = 0; i < 20; i++) if (chans[i].used && chans[i].l == l && chans[i].psm == psm && chans[i].media == media) return &chans[i];
  return NULL;
}
static void send_conn_req(chan_t *c) {
  uint8_t p[4];
  c->state = 2; c->id = next_id++; if (!next_id) next_id = 1;
  put16(p, c->psm); put16(p + 2, c->scid);
  sig(c->l, 2, c->id, p, 4);
}
static void l2_connect(link_t *l, uint16_t psm, int media) {
  chan_t *c = chan_new(l, psm, 0);
  if (!c) return;
  c->media = media;
  send_conn_req(c);
}
static void send_config(chan_t *c) {
  uint8_t p[8];
  put16(p, c->dcid); put16(p + 2, 0); p[4] = 1; p[5] = 2; put16(p + 6, OUR_MTU);
  c->state = 3;
  sig(c->l, 4, next_id++, p, 8);
  if (!next_id) next_id = 1;
}
static void conn_rsp(chan_t *c, int result) {
  uint8_t p[8];
  put16(p, result == 0 ? c->scid : 0); put16(p + 2, c->dcid); put16(p + 4, result); put16(p + 6, 0);
  sig(c->l, 3, c->id, p, 8);
}
static void chan_maybe_open(chan_t *c) {
  if (c->state == 3 && c->cfg_in && c->cfg_out) { c->state = 4; chan_open(c); }
}

static void failed(const uint8_t *a, int why);
static void on_signal_pdu(link_t *l, uint8_t code, uint8_t id, const uint8_t *d, int n) {
  uint8_t p[64];
  chan_t *c;
  if (code == 2 && n >= 4) {   // connection request
    uint16_t psm = le16(d), dcid = le16(d + 2);
    dev_t_ *dv = dev_find(l->addr);
    int known = psm == PSM_SDP || (dv && dv->type >= 0);
    int ok = psm == PSM_SDP || psm == PSM_AVDTP || psm == PSM_AVCTP || psm == PSM_HIDC || psm == PSM_HIDI;
    if (!ok || !known || !(c = chan_new(l, psm, 1))) {
      say("refused a channel a device asked for: %u", psm);
      put16(p, 0); put16(p + 2, dcid); put16(p + 4, ok ? 3 : 2); put16(p + 6, 0);
      sig(l, 3, id, p, 8);
      return;
    }
    c->dcid = dcid; c->id = id;
    if (psm == PSM_AVDTP) c->media = chan_of(l, PSM_AVDTP, 0) != c;
    if (psm == PSM_AVDTP) { int other = 0; for (int i = 0; i < 20; i++) other |= chans[i].used && &chans[i] != c && chans[i].l == l && chans[i].psm == PSM_AVDTP; c->media = other; }
    if ((psm == PSM_HIDC || psm == PSM_HIDI) && !l->encrypted) {   // keys are only taken over an encrypted link
      c->state = 1;
      conn_rsp(c, 1);
      if (!l->authing) { l->authing = 1; cmd_handle(0x0411, l->handle, -1); }
      return;
    }
    c->state = 3;
    conn_rsp(c, 0);
    send_config(c);
  } else if (code == 3 && n >= 8) {   // connection response
    uint16_t dcid = le16(d), scid = le16(d + 2), result = le16(d + 4);
    if (!(c = chan_by_scid(l, scid)) || c->state != 2) return;
    if (result == 1) return;   // pending
    if (result) { c->used = 0; say("channel %u refused (%u)", c->psm, result); if (c->psm != PSM_AAP && !c->use) failed(c->l->addr, 5); return; }
    c->dcid = dcid;
    send_config(c);
  } else if (code == 4 && n >= 4) {   // configure request
    if (!(c = chan_by_scid(l, le16(d)))) return;
    for (int i = 4; i + 2 <= n; i += 2 + d[i + 1]) if ((d[i] & 0x7f) == 1 && d[i + 1] == 2 && i + 4 <= n) c->mtu = le16(d + i + 2);
    put16(p, c->dcid); put16(p + 2, 0); put16(p + 4, 0);
    sig(l, 5, id, p, 6);
    c->cfg_in = 1;
    chan_maybe_open(c);
  } else if (code == 5 && n >= 6) {   // configure response
    if (!(c = chan_by_scid(l, le16(d)))) return;
    if (le16(d + 4)) return;
    c->cfg_out = 1;
    chan_maybe_open(c);
  } else if (code == 6 && n >= 4) {   // disconnection request
    sig(l, 7, id, d, 4);
    if ((c = chan_by_scid(l, le16(d)))) { c->used = 0; chan_closed(c); }
  } else if (code == 8) sig(l, 9, id, NULL, 0);
  else if (code == 10 && n >= 2) {   // information request
    uint16_t type = le16(d);
    memset(p, 0, sizeof(p));
    put16(p, type);
    if (type == 2) sig(l, 11, id, p, 8);
    else if (type == 3) { p[4] = 2; sig(l, 11, id, p, 12); }
    else { put16(p + 2, 1); sig(l, 11, id, p, 4); }
  }
}

static void call_sdp_answer(chan_t *c, const uint8_t *d, int n);

// ---- SDP: what others may ask us: that we play music and take the play buttons ----
static const uint8_t rec_source[] = { 0x35, 0x35,
  0x09, 0x00, 0x00, 0x0a, 0x00, 0x01, 0x00, 0x01,
  0x09, 0x00, 0x01, 0x35, 0x03, 0x19, 0x11, 0x0a,
  0x09, 0x00, 0x04, 0x35, 0x10, 0x35, 0x06, 0x19, 0x01, 0x00, 0x09, 0x00, 0x19, 0x35, 0x06, 0x19, 0x00, 0x19, 0x09, 0x01, 0x03,
  0x09, 0x00, 0x09, 0x35, 0x08, 0x35, 0x06, 0x19, 0x11, 0x0d, 0x09, 0x01, 0x03,
  0x09, 0x03, 0x11, 0x09, 0x00, 0x01 };
static const uint8_t rec_target[] = { 0x35, 0x35,
  0x09, 0x00, 0x00, 0x0a, 0x00, 0x01, 0x00, 0x02,
  0x09, 0x00, 0x01, 0x35, 0x03, 0x19, 0x11, 0x0c,
  0x09, 0x00, 0x04, 0x35, 0x10, 0x35, 0x06, 0x19, 0x01, 0x00, 0x09, 0x00, 0x17, 0x35, 0x06, 0x19, 0x00, 0x17, 0x09, 0x01, 0x03,
  0x09, 0x00, 0x09, 0x35, 0x08, 0x35, 0x06, 0x19, 0x11, 0x0e, 0x09, 0x01, 0x04,
  0x09, 0x03, 0x11, 0x09, 0x00, 0x01 };

// that we are the phone's side of hands-free ("audio gateway"). We open that link ourselves, but a headset may read this record
// (a MAJOR V asks for it and then says nothing; whether the record is what it misses is not confirmed)
static const uint8_t rec_gateway[] = { 0x35, 0x3c,
  0x09, 0x00, 0x00, 0x0a, 0x00, 0x01, 0x00, 0x03,
  0x09, 0x00, 0x01, 0x35, 0x06, 0x19, 0x11, 0x1f, 0x19, 0x12, 0x03,
  0x09, 0x00, 0x04, 0x35, 0x0c, 0x35, 0x03, 0x19, 0x01, 0x00, 0x35, 0x05, 0x19, 0x00, 0x03, 0x08, 0x0d,
  0x09, 0x00, 0x09, 0x35, 0x08, 0x35, 0x06, 0x19, 0x11, 0x1e, 0x09, 0x01, 0x07,
  0x09, 0x03, 0x01, 0x08, 0x00,
  0x09, 0x03, 0x11, 0x09, 0x00, 0x00 };

static int has_bytes(const uint8_t *p, int n, const uint8_t *s, int m) {
  for (int i = 0; i + m <= n; i++) if (!memcmp(p + i, s, m)) return 1;
  return 0;
}
static void on_sdp(chan_t *c, const uint8_t *d, int n) {
  static uint8_t list[160], out[256];
  if (n < 5) return;
  uint8_t id = d[0];
  if (id == 0x02 || id == 0x06) for (int i = 5; i + 2 < n; i++) if (d[i] == 0x19) { say("sdp: asked for %02x%02x", d[i + 1], d[i + 2]); break; }
  int want_source = has_bytes(d + 5, n - 5, (const uint8_t *)"\x19\x11\x0a", 3) || has_bytes(d + 5, n - 5, (const uint8_t *)"\x19\x11\x0d", 3);
  int want_target = has_bytes(d + 5, n - 5, (const uint8_t *)"\x19\x11\x0c", 3) || has_bytes(d + 5, n - 5, (const uint8_t *)"\x19\x11\x0e", 3);
  if (has_bytes(d + 5, n - 5, (const uint8_t *)"\x19\x01\x00", 3) || has_bytes(d + 5, n - 5, (const uint8_t *)"\x19\x10\x02", 3)) want_source = want_target = 1;
  int want_gateway = has_bytes(d + 5, n - 5, (const uint8_t *)"\x19\x11\x1f", 3);
  int len = 0;
  if (want_source) { memcpy(list + len, rec_source, sizeof(rec_source)); len += sizeof(rec_source); }
  if (want_target) { memcpy(list + len, rec_target, sizeof(rec_target)); len += sizeof(rec_target); }
  if (want_gateway && len + sizeof(rec_gateway) <= sizeof(list)) { memcpy(list + len, rec_gateway, sizeof(rec_gateway)); len += sizeof(rec_gateway); }
  int plen;
  out[1] = d[1]; out[2] = d[2];
  if (id == 0x02) {   // service search: handles
    int count = want_source + want_target + want_gateway, k = 9;
    out[0] = 3;
    out[5] = 0; out[6] = count; out[7] = 0; out[8] = count;
    if (want_source) { memcpy(out + k, "\x00\x01\x00\x01", 4); k += 4; }
    if (want_target) { memcpy(out + k, "\x00\x01\x00\x02", 4); k += 4; }
    if (want_gateway) { memcpy(out + k, "\x00\x01\x00\x03", 4); k += 4; }
    out[k++] = 0;
    plen = k - 5;
  } else if (id == 0x06 || id == 0x04) {
    static uint8_t all[170];
    int total;
    if (id == 0x06) { all[0] = 0x35; all[1] = len; memcpy(all + 2, list, len); total = len + 2; }
    else {   // one record, asked for by handle
      const uint8_t *r = n >= 9 && d[8] == 3 ? rec_gateway : n >= 9 && d[8] == 2 ? rec_target : rec_source;
      total = r[1] + 2; memcpy(all, r, total);
    }
    int offset = 0, max = 100;
    if (d[n - 1] && d[n - 3] == 2) offset = d[n - 2] << 8 | d[n - 1];   // continuation: two bytes of ours
    if (offset > total) offset = total;
    int part = total - offset > max ? max : total - offset;
    out[0] = id + 1;
    out[5] = part >> 8; out[6] = part;
    memcpy(out + 7, all + offset, part);
    int k = 7 + part;
    if (offset + part < total) { out[k++] = 2; out[k++] = (offset + part) >> 8; out[k++] = offset + part; } else out[k++] = 0;
    plen = k - 5;
  } else return;
  out[3] = plen >> 8; out[4] = plen;
  l2_send(c->l, c->dcid, out, plen + 5);
}

// ---- sound: AVDTP ----
static int call_busy;   // a call has the headset: no music meanwhile
static struct {
  link_t *l;
  int state;   // 0 none, 1 setting up, 2 open (quiet), 3 starting, 4 playing, 5 stopping
  int remote_seid, nseps, sep;
  uint8_t seps[12], label, minpool, maxpool;
  uint32_t last_ms, carry, ready, quiet_ms, seq, stamp, retry_at, stuck_at;
  int frames, bytes;
  uint8_t packet[1030];
} av;
static sbc_t enc;
static int volume = 256;                  // what the sound is multiplied by, 256: as it is
static int percent = 100;                 // the volume asked for
static struct { int state, sent, label; uint32_t at; } abso;   // the speaker's own volume (AVRCP): 1 asked, 2 it takes it, -1 it does not
static void abs_reset(void) { abso.state = 0; abso.sent = -1; abso.at = 0; }
static const char *gain_path, *keys_path;

static void avdtp(chan_t *c, uint8_t label, uint8_t type, uint8_t signal, const uint8_t *d, int n) {
  uint8_t p[32];
  p[0] = label << 4 | type; p[1] = signal;
  if (n) memcpy(p + 2, d, n);
  l2_send(c->l, c->dcid, p, n + 2);
}
static void avdtp_cmd(uint8_t signal, const uint8_t *d, int n) {
  chan_t *c = chan_of(av.l, PSM_AVDTP, 0);
  if (!c) return;
  av.label = (av.label + 1) & 15;
  av.stuck_at = now_ms() + 5000;
  avdtp(c, av.label, 0, signal, d, n);
}
static void ask_capabilities(void) {
  while (av.sep < av.nseps) {
    uint8_t s = av.seps[av.sep] << 2;
    avdtp_cmd(2, &s, 1);
    return;
  }
  say("speaker: no usable sound format");
}
static void media_ready(void) {
  av.state = 2;
  say("speaker: ready");
  dirty = 1;
}
static void on_avdtp(chan_t *c, const uint8_t *d, int n) {
  if (n < 2 || (d[0] >> 2 & 3) != 0) return;   // only whole messages
  uint8_t label = d[0] >> 4, type = d[0] & 3, signal = d[1] & 0x3f;
  uint8_t r[16];
  if (type == 0) {   // the other side asks
    if (signal == 1) { r[0] = 1 << 2; r[1] = 0x00; avdtp(c, label, 2, 1, r, 2); }   // one source, audio
    else if (signal == 2 || signal == 12) {
      uint8_t cap[] = { 1, 0, 7, 6, 0, 0, 0x21, 0x15, 2, BITPOOL };
      avdtp(c, label, 2, signal, cap, sizeof(cap));
    } else if (signal == 3 && n >= 4) {
      abs_reset();
      av.l = c->l; av.remote_seid = d[3] >> 2;
      for (int i = 4; i + 8 <= n; i++) if (d[i] == 7 && d[i + 1] == 6) { av.minpool = d[i + 6]; av.maxpool = d[i + 7]; break; }
      av.state = 1;
      avdtp(c, label, 2, 3, NULL, 0);
    } else if (signal == 6) { avdtp(c, label, 2, 6, NULL, 0); }
    else if (signal == 7) { avdtp(c, label, 2, 7, NULL, 0); if (av.state >= 2) { av.state = 4; av.last_ms = now_ms(); say("audio up"); } }
    else if (signal == 9) { avdtp(c, label, 2, 9, NULL, 0); if (av.state >= 2) av.state = 2; }
    else if (signal == 8 || signal == 10) { avdtp(c, label, 2, signal, NULL, 0); av.state = 0; }
    else if (signal == 13) avdtp(c, label, 2, 13, NULL, 0);
    else { r[0] = 0x19; avdtp(c, label, 3, signal, r, 1); }
    return;
  }
  if (label != av.label) return;
  av.stuck_at = 0;
  if (type != 2) {   // refused
    say("speaker: step %u refused", signal);
    if (signal == 2) { av.sep++; ask_capabilities(); }
    else if (signal == 7 || signal == 9) av.state = 2;
    else av.state = 0;
    return;
  }
  if (signal == 1) {
    av.nseps = av.sep = 0;
    for (int i = 2; i + 1 < n && av.nseps < 12; i += 2) if (!(d[i] & 2) && (d[i + 1] >> 4) == 0 && (d[i + 1] & 8)) av.seps[av.nseps++] = d[i] >> 2;
    ask_capabilities();
  } else if (signal == 2) {
    for (int i = 2; i + 2 <= n; i += 2 + d[i + 1]) {
      if (d[i] != 7 || d[i + 1] < 6 || i + 8 > n || d[i + 3] != 0) continue;   // media codec, SBC
      if (!(d[i + 4] & 0x20) || !(d[i + 4] & 0x01) || !(d[i + 5] & 0x10) || !(d[i + 5] & 0x04) || !(d[i + 5] & 0x01)) continue;
      av.remote_seid = av.seps[av.sep];
      av.minpool = d[i + 6]; av.maxpool = d[i + 7];
      int pool = av.maxpool < BITPOOL ? av.maxpool : BITPOOL;
      uint8_t set[] = { av.remote_seid << 2, 1 << 2, 1, 0, 7, 6, 0, 0, 0x21, 0x15, av.minpool > 2 ? av.minpool : 2, pool };
      avdtp_cmd(3, set, sizeof(set));
      return;
    }
    av.sep++;
    ask_capabilities();
  } else if (signal == 3) { uint8_t s = av.remote_seid << 2; avdtp_cmd(6, &s, 1); }
  else if (signal == 6) l2_connect(av.l, PSM_AVDTP, 1);
  else if (signal == 7) {
    av.state = 4; av.last_ms = now_ms(); av.quiet_ms = 0; say("audio up");
    // while sound flows the link stays awake: a speaker that lets it nap (sniff) gets a fraction of what it needs
    if (av.l) { uint8_t q[4]; put16(q, av.l->handle); put16(q + 2, 0x0001); cmd(0x080d, q, 4); if (av.l->napping) cmd_handle(0x0804, av.l->handle, -1); }
  }
  else if (signal == 9) av.state = 2;
}

static void av_begin(link_t *l) {
  abs_reset();
  av.l = l; av.state = 1;
  l2_connect(l, PSM_AVDTP, 0);
}
// A volume just asked for on a screen: audio.sh takes it up only when it next looks, a second or more later. It is
// read here as it is written (PALM/Audio/volume.want from the dock, "volume N" in PALM/Audio/request from the apps),
// and written to the gain file, which audio.sh then writes again itself.
static void volume_asked(void) {
  static int last = -1;
  char path[512], line[64];
  const char *slash = keys_path ? strrchr(keys_path, '/') : NULL;
  int v = -1, n;
  FILE *f;
  if (!slash) return;
  if ((f = fopen(keys_path, "r"))) {
    while (fgets(line, sizeof(line), f)) if (sscanf(line, "volume %d", &n) == 1) v = n;
    fclose(f);
  }
  snprintf(path, sizeof(path), "%.*s/volume.want", (int)(slash - keys_path), keys_path);
  if ((f = fopen(path, "r"))) { if (fscanf(f, "%d", &n) == 1) v = n; fclose(f); }
  if (v < 0 || v > 100) { last = -1; return; }
  if (v == last) return;
  last = percent = v;
  if ((f = fopen(gain_path, "w"))) { fprintf(f, "%d\n", v); fclose(f); }
}
static void audio_volume(void) {
  static uint32_t next;
  if (!gain_path || (int32_t)(now_ms() - next) < 0) return;
  next = now_ms() + 100;
  volume_asked();
  FILE *f = fopen(gain_path, "r");
  int v;
  if (!f) return;
  if (fscanf(f, "%d", &v) == 1 && v >= 0 && v <= 100) percent = v;
  fclose(f);
}
// A speaker that takes our volume gets it, and the sound is turned down in a straight line beside it. Any other
// keeps its own level, often all the way up: then the sound is turned down by the square, or 10 % is still loud.
static void apply_volume(void) {
  volume = abso.state == 2 ? percent * 256 / 100 : percent * percent * 256 / 10000;
  if (percent && !volume) volume = 1;
  if (abso.state < 0 || percent == abso.sent) return;
  chan_t *c = chan_of(av.l, PSM_AVCTP, 0);
  if (!c) {   // most speakers open this themselves; one that has not after two seconds is called
    if (!abso.at) abso.at = now_ms() + 2000;
    else if (abso.at != 1 && (int32_t)(now_ms() - abso.at) > 0) { abso.at = 1; l2_connect(av.l, PSM_AVCTP, 0); }
    return;
  }
  if (c->state != 4) return;
  abso.label = (abso.label + 1) & 15; abso.sent = percent;
  if (!abso.state) abso.state = 1;
  uint8_t p[14] = { abso.label << 4, 0x11, 0x0e, 0x00, 0x48, 0x00, 0x00, 0x19, 0x58, 0x50, 0x00, 0x00, 0x01, percent * 127 / 100 };
  l2_send(c->l, c->dcid, p, sizeof(p));
}
static int audio_waiting(void) {
  struct pollfd p = { .fd = audio_fd, .events = POLLIN };
  return audio_fd >= 0 && poll(&p, 1, 0) > 0;
}
static void send_media(chan_t *c) {
  uint8_t *p = av.packet;
  p[0] = 0x80; p[1] = 0x60; p[2] = av.seq >> 8; p[3] = av.seq;
  p[4] = av.stamp >> 24; p[5] = av.stamp >> 16; p[6] = av.stamp >> 8; p[7] = av.stamp;
  p[8] = p[9] = p[10] = 0; p[11] = 1; p[12] = av.frames;
  l2_send(c->l, c->dcid, p, 13 + av.bytes);
  av.seq++; av.stamp += av.frames * SBC_SAMPLES;
  av.frames = av.bytes = 0;
}
static void audio_tick(void) {
  if (av.stuck_at && (int32_t)(now_ms() - av.stuck_at) > 0) { av.stuck_at = 0; say("speaker: no answer"); if (av.state == 3 || av.state == 5) av.state = 2; }
  if (av.state == 2 && !call_busy && audio_waiting()) {
    uint8_t s = av.remote_seid << 2;
    av.state = 3; av.ready = av.carry = 0; av.frames = av.bytes = 0;
    avdtp_cmd(7, &s, 1);
    return;
  }
  if (av.state != 4) return;
  chan_t *c = chan_of(av.l, PSM_AVDTP, 1);
  if (!c || c->state != 4) return;
  audio_volume();
  apply_volume();
  if (av.quiet_ms >= 3000) {   // nothing to play: stop the stream, keep the link
    uint8_t s = av.remote_seid << 2;
    av.state = 5; av.quiet_ms = 0;
    avdtp_cmd(9, &s, 1);
    say("quiet: stream paused");
    return;
  }
  uint32_t now = now_ms(), passed = now - av.last_ms;
  av.last_ms = now;
  {   // every five seconds, only when the sound did not keep up: how much of it got through
    static uint32_t since, sent, full;
    if (!since || now - since > 20000) { since = now; sent = av.stamp; full = 0; }
    if (aclq_n >= 24) full++;
    if (now - since >= 5000) {
      int pct = (int)((uint64_t)(av.stamp - sent) * 1000 * 100 / RATE / (now - since));
      if (pct < 90) say("sound: only %d%% of real time, queue full %u times%s", pct, full, av.l && av.l->napping ? ", link asleep" : "");
      since = now; sent = av.stamp; full = 0;
    }
  }
  av.carry += passed * RATE;
  av.ready += av.carry / 1000;
  av.carry %= 1000;
  if (av.ready > RATE / 5) av.ready = RATE / 5;
  int pool = av.maxpool && av.maxpool < BITPOOL ? av.maxpool : BITPOOL;
  if (enc.bitpool != pool) sbc_init(&enc, pool);
  int size = sbc_frame_length(pool);
  int room = (c->mtu > (int)sizeof(av.packet) ? (int)sizeof(av.packet) : c->mtu) - 13;
  while (av.ready >= SBC_SAMPLES && aclq_n < 24) {
    static uint8_t part[4];
    static int held;
    int16_t pcm[SBC_SAMPLES * 2];
    int want = sizeof(pcm), got = held;
    memset(pcm, 0, sizeof(pcm));
    memcpy(pcm, part, held); held = 0;
    while (got < want) {
      int n = read(audio_fd, (uint8_t *)pcm + got, want - got);
      if (n <= 0) break;
      got += n;
    }
    if (got < want && (got & 3)) { held = got & 3; got -= held; memcpy(part, (uint8_t *)pcm + got, held); memset((uint8_t *)pcm + got, 0, held); }
    av.quiet_ms = got ? 0 : av.quiet_ms + SBC_SAMPLES * 1000 / RATE;
    if (volume < 256) for (int i = 0; i < SBC_SAMPLES * 2; i++) pcm[i] = (int16_t)((pcm[i] * volume) >> 8);
    av.bytes += sbc_encode(&enc, pcm, av.packet + 13 + av.bytes);
    av.frames++;
    av.ready -= SBC_SAMPLES;
    if (av.frames == 15 || av.bytes + size > room) send_media(c);
  }
}

// ---- the speaker's buttons: AVCTP / AV/C pass through ----
// the other direction: a speaker that takes our volume also tells when it is changed on the speaker itself (AVRCP
// RegisterNotification, event 0x0d). One telling per registration.
static void volume_watch(chan_t *c) {
  static int label;
  label = (label + 1) & 15;
  uint8_t p[18] = { label << 4, 0x11, 0x0e, 0x03, 0x48, 0x00, 0x00, 0x19, 0x58, 0x31, 0x00, 0x00, 0x05, 0x0d, 0, 0, 0, 0 };
  l2_send(c->l, c->dcid, p, sizeof(p));
}
// taken up like a volume asked for on a screen: audio.sh keeps it, and Palm OS shows it (libkindle/osd.h)
static void volume_heard(int v) {
  char path[512], t[16];
  const char *slash = keys_path ? strrchr(keys_path, '/') : NULL;
  if (v == percent || !slash) return;
  percent = abso.sent = v;   // it has it already: not sent back
  snprintf(t, sizeof(t), "%d\n", v);
  snprintf(path, sizeof(path), "%.*s/volume.want", (int)(slash - keys_path), keys_path);
  FILE *f = fopen(path, "w");
  if (f) { fputs(t, f); fclose(f); }
  if (gain_path && (f = fopen(gain_path, "w"))) { fputs(t, f); fclose(f); }
  apply_volume();
}
static void media_key(int usage);
static void on_avctp(chan_t *c, const uint8_t *d, int n) {
  uint8_t r[32];
  if (n >= 14 && (d[0] & 2) && d[5] == 0x00 && d[9] == 0x50 && d[0] >> 4 == abso.label) {   // the answer about the volume
    int was = abso.state;
    abso.state = d[3] == 0x09 ? 2 : -1;
    if (was != abso.state) say(abso.state == 2 ? "speaker: takes the volume" : "speaker: keeps its own volume");
    if (was != abso.state && abso.state == 2) volume_watch(c);
    return;
  }
  if (n >= 15 && (d[0] & 2) && d[5] == 0x00 && d[9] == 0x31 && d[13] == 0x0d) {   // 0x0f: the volume now, 0x0d: it was changed
    if (d[3] == 0x0d) { volume_heard(((d[14] & 0x7f) * 100 + 63) / 127); volume_watch(c); }
    return;
  }
  if (n < 6 || (d[0] & 2) || n > 32) return;   // only commands
  memcpy(r, d, n);
  r[0] |= 2;
  if (d[5] == 0x7c && n >= 7) {
    r[3] = 0x09;   // accepted
    const char *line = NULL;
    switch (d[6]) {   // bit 7 set means released, which matches none of these
      case 0x44: line = "resume"; break;
      case 0x46: line = "pause"; break;
      case 0x4b: line = "next"; break;
      case 0x4c: line = "prev"; break;
      case 0x41: media_key(0x45); break;   // louder, quieter: speakers that do not take our volume send these
      case 0x42: media_key(0x44); break;
    }
    FILE *f = line && keys_path ? fopen(keys_path, "a") : NULL;
    if (f) { fprintf(f, "%s\n", line); fclose(f); }
  } else r[3] = 0x08;   // not implemented
  l2_send(c->l, c->dcid, r, n);
}

// ---- the keyboard: HID over Bluetooth, handed to the kernel through uhid ----
static const uint8_t boot_keyboard[] = {
  0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x05, 0x07, 0x19, 0xe0, 0x29, 0xe7, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
  0x95, 0x01, 0x75, 0x08, 0x81, 0x01, 0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x26, 0xff, 0x00, 0x05, 0x07, 0x19, 0x00, 0x29, 0xff,
  0x81, 0x00, 0xc0 };
static link_t *kbd_link;
static int pager_was;   // a mouse or a controller: forward held (1), back held (2)
static int hog_on;      // a Low Energy mouse is connected and listened to (hog.h)
static int mq_buttons;   // what Palm OS was last told the mouse's buttons are
static void mouse_input(int dx, int dy, int buttons, int wheel);
static void input_unused(void);   // closes the virtual keyboard when neither a keyboard nor that mouse needs it

static void uhid_write(struct uhid_event *e) {
  if (uhid_fd >= 0 && write(uhid_fd, e, sizeof(*e)) != sizeof(*e)) say("keyboard: the kernel did not take it");
}
static void input_open(const dev_t_ *d) {
  const char *test = getenv("KBT_UHID");
  if (uhid_fd >= 0) return;
  uhid_fd = test ? open(test, O_WRONLY | O_CREAT | O_APPEND, 0600) : open("/dev/uhid", O_RDWR | O_NONBLOCK);
  if (uhid_fd < 0) { say("keyboard: no uhid"); return; }
  static struct uhid_event e;
  memset(&e, 0, sizeof(e));
  e.type = UHID_CREATE2;
  snprintf((char *)e.u.create2.name, sizeof(e.u.create2.name), "%s", d && d->name[0] ? d->name : "Bluetooth Keyboard");
  e.u.create2.rd_size = sizeof(boot_keyboard);
  memcpy(e.u.create2.rd_data, boot_keyboard, sizeof(boot_keyboard));
  e.u.create2.bus = 5;   // BUS_BLUETOOTH
  e.u.create2.vendor = d && strstr(d->name, "Apple") ? 0x05ac : 0x1d6b;
  e.u.create2.product = 0x0001;
  uhid_write(&e);
  dirty = 1;
}
static void kbd_open(link_t *l) {
  if (kbd_link) return;
  kbd_link = l;
  input_open(dev_find(l->addr));
  say("keyboard: connected");
  dirty = 1;
}
// The media keys as Apple prints them on F7 to F12 (a PC keyboard sends the same codes for F7 to F12, which
// Palm OS has no other use for): told to the Audio app through its files, beside BTMUSIC_KEYS.
static void audio_file(const char *name, char *out, int n) {   // the first line of DIR/name, or ""
  char path[300];
  const char *slash = keys_path ? strrchr(keys_path, '/') : NULL;
  out[0] = 0;
  if (!slash) return;
  snprintf(path, sizeof(path), "%.*s/%s", (int)(slash - keys_path), keys_path, name);
  FILE *f = fopen(path, "r");
  if (!f) return;
  if (!fgets(out, n, f)) out[0] = 0;
  fclose(f);
}
static void audio_line(const char *name, const char *line) {   // NULL name: the request file
  char path[300];
  const char *slash = keys_path ? strrchr(keys_path, '/') : NULL;
  if (!slash) return;
  if (name) snprintf(path, sizeof(path), "%.*s/%s", (int)(slash - keys_path), keys_path, name);
  else snprintf(path, sizeof(path), "%s", keys_path);
  FILE *f = fopen(path, name ? "w" : "a");
  if (f) { fprintf(f, "%s\n", line); fclose(f); }
}
static void media_key(int usage) {
  char t[32];
  if (usage == 0x40) audio_line(NULL, "prev");                       // F7
  else if (usage == 0x42) audio_line(NULL, "next");                  // F9
  else if (usage == 0x41) audio_line(NULL, "toggle");                // F8
  else if (usage >= 0x43 && usage <= 0x45) {                       // F10 mute, F11 quieter, F12 louder
    static int before;
    audio_file("volume.want", t, sizeof(t));                         // a change not taken up yet counts
    if (!t[0]) audio_file("volume", t, sizeof(t));
    int v = t[0] ? atoi(t) : 60;
    if (usage == 0x43) { if (v) { before = v; v = 0; } else v = before ? before : 30; }
    else v += usage == 0x44 ? -10 : 10;
    v = v < 0 ? 0 : v > 100 ? 100 : v;
    snprintf(t, sizeof(t), "%d", v);
    audio_line("volume.want", t);
  }
}
static void kbd_keys(const uint8_t *report) {
  static uint8_t was[6];
  static struct uhid_event e;
  uint8_t keys[8];
  memcpy(keys, report, 8);
  for (int i = 2; i < 8; i++) {
    if (keys[i] < 0x40 || keys[i] > 0x45) continue;
    if (!memchr(was, keys[i], 6)) media_key(keys[i]);   // once per press
    keys[i] = 0;
  }
  memcpy(was, report + 2, 6);
  memset(&e, 0, sizeof(e));
  e.type = UHID_INPUT2;
  e.u.input2.size = 8;
  memcpy(e.u.input2.data, keys, 8);
  uhid_write(&e);
}
static void kbd_close(void) {
  static const uint8_t none[8];
  if (!kbd_link) return;
  kbd_link = NULL;
  if (mq_buttons) mouse_input(0, 0, 0, 0);   // a mouse that goes lets go
  pager_was = 0;
  if (uhid_fd >= 0) kbd_keys(none);
  input_unused();
  say("keyboard: gone");
  dirty = 1;
}
static void input_unused(void) {
  static struct uhid_event e;
  if (!kbd_link && uhid_fd >= 0) {   // a mouse alone needs no keyboard: with one, the keys on screen stay away
    memset(&e, 0, sizeof(e));
    e.type = UHID_DESTROY;
    uhid_write(&e);
    close(uhid_fd);
    uhid_fd = -1;
  }
}
// Is a slow key ours or the radio's? Times only, never which key: how long kbt held a report, how long the loop was
// busy at most, and how many reports came in a clump (a clump means the radio held them back).
static uint32_t rx_at, lat_since, lat_last, busy_max;
static int lat_n, lat_burst;
static uint32_t lat_hold;
static void lat_note(void) {
  uint32_t now = now_ms();
  lat_n++;
  if (lat_last && now - lat_last < 4) lat_burst++;
  lat_last = now;
  if (now - rx_at > lat_hold) lat_hold = now - rx_at;
}
static void lat_report(void) {
  uint32_t now = now_ms();
  if (!lat_since) lat_since = now;
  if (now - lat_since < 30000) return;
  if (lat_n) say("keys: %d reports in %us, %d came in a clump, kbt held one for %ums at most, loop busy %ums at most", lat_n, (now - lat_since) / 1000, lat_burst, lat_hold, busy_max);
  lat_since = now; lat_n = lat_burst = 0; lat_hold = busy_max = 0;
}
// A mouse and a Switch controller turn pages: their buttons become the page keys of the same virtual keyboard, so
// every app that knows the Palm's up and down buttons knows them too.
static void pager(int now) {
  int hit = now & ~pager_was;
  pager_was = now;
  if (!hit) return;   // only the press itself: mice report while moving, controllers repeat their state
  uint8_t r[8] = { 0 };
  r[2] = hit & 1 ? 0x4e : 0x4b;   // Page Down, Page Up
  kbd_keys(r);
  r[2] = 0;
  kbd_keys(r);   // let go at once, or the key would repeat
}
// A mouse's movements go to Palm OS (libkindle draws the pointer), one message "dx dy buttons wheel". While Palm OS does
// not listen there, the mouse turns pages through the virtual keyboard. Movement is added up and sent every 20 ms at
// most, a button or the wheel at once; what the socket does not take is kept and tried again, so no click is lost.
static struct { int dx, dy, buttons, wheel; } mq[8];
static int mq_n, mq_fd = -1;
static uint32_t mq_at;
static int mouse_to_screen(int dx, int dy, int buttons, int wheel) {
  struct sockaddr_un a;
  const char *path = getenv("KBT_MOUSE") ? getenv("KBT_MOUSE") : "/tmp/pumpkin-mouse";
  char m[48];
  if (mq_fd < 0) { mq_fd = socket(AF_UNIX, SOCK_DGRAM, 0); fcntl(mq_fd, F_SETFL, O_NONBLOCK); fcntl(mq_fd, F_SETFD, FD_CLOEXEC); }
  memset(&a, 0, sizeof(a));
  a.sun_family = AF_UNIX;
  snprintf(a.sun_path, sizeof(a.sun_path), "%s", path);
  int n = snprintf(m, sizeof(m), "%d %d %d %d", dx, dy, buttons, wheel);
  if (sendto(mq_fd, m, n, 0, (struct sockaddr *)&a, sizeof(a)) == n) return 1;
  return errno == EAGAIN || errno == ENOBUFS ? 0 : -1;   // 0: full, later; -1: nobody there
}
static void mouse_flush(void) {
  while (mq_n) {
    if (mq_n == 1 && !mq[0].wheel && mq[0].buttons == mq_buttons && now_ms() - mq_at < 20) return;   // movement alone waits
    int r = mouse_to_screen(mq[0].dx, mq[0].dy, mq[0].buttons, mq[0].wheel);
    if (!r) return;
    if (r < 0) {   // no Palm OS: a page turner
      int b = mq[0].buttons, w = mq[0].wheel;
      if (uhid_fd < 0 && (b || w)) input_open(NULL);
      pager(b);
      if (w) { pager((w < 0 ? 1 : 2) | pager_was); pager_was &= b; }   // every notch is a press of its own
    }
    if (r > 0) input_unused();   // Palm OS listens: the stand-in keyboard of before it did can go
    mq_buttons = mq[0].buttons;
    mq_at = now_ms();
    memmove(mq, mq + 1, --mq_n * sizeof(mq[0]));
  }
}
static void mouse_input(int dx, int dy, int buttons, int wheel) {
  if (mq_n && !wheel && !mq[mq_n - 1].wheel && mq[mq_n - 1].buttons == buttons) { mq[mq_n - 1].dx += dx; mq[mq_n - 1].dy += dy; }
  else {
    if (mq_n == 8) memmove(mq, mq + 1, --mq_n * sizeof(mq[0]));
    mq[mq_n].dx = dx; mq[mq_n].dy = dy; mq[mq_n].buttons = buttons; mq[mq_n].wheel = wheel; mq_n++;
  }
  mouse_flush();
}
static void on_hid(chan_t *c, const uint8_t *d, int n) {
  if (c->psm != PSM_HIDI || c->l != kbd_link || n < 2 || d[0] != 0xa1 || !c->l->encrypted) return;
  if (n >= 5 && n <= 7 && d[1] == 0x02) {   // a mouse (boot report): left button on, right button back
    mouse_input((int8_t)d[3], (int8_t)d[4], d[2] & 3, n >= 6 ? (int8_t)d[5] : 0);   // many mice add the wheel
  }
  else if (n >= 5 && d[1] == 0x3f) {   // Switch controller, simple report: two bytes of buttons, then the d-pad
    int hat = d[4];
    int on = (d[2] & 0x23) || (d[3] & 0xc0) || hat == 2 || hat == 4;      // bottom and right face button, SR, L/R, ZL/ZR
    int back = (d[2] & 0x1c) || (d[3] & 0x01) || hat == 0 || hat == 6;    // top and left face button, SL, minus
    pager((on ? 1 : 0) | (back ? 2 : 0));
  }
  else if (n >= 10 && d[1] == 0x01) { kbd_keys(d + 2); lat_note(); }   // report 1: the keys
  else if (n == 9) { kbd_keys(d + 1); lat_note(); }               // a plain boot report
}

#include "aap.h"
static void xm_open(chan_t *c);
static void xm_closed(chan_t *c);
static void xm_data(chan_t *c, const uint8_t *d, int n);
static void xm_close(void);
static void xm_link_gone(link_t *l);

// ---- what a channel is for ----
static void call_sdp_ask(chan_t *c);
static void call_chan_open(chan_t *c);
static void chan_open(chan_t *c) {
  link_t *l = c->l;
  if (c->use) { xm_open(c); return; }
  if ((c->psm == PSM_SDP && !c->incoming) || c->psm == PSM_RFCOMM) { call_chan_open(c); return; }
  if (c->psm == PSM_AVDTP && !c->media) { if (!c->incoming && av.l == l) avdtp_cmd(1, NULL, 0); else av.l = l; }
  else if (c->psm == PSM_AVDTP) media_ready();
  else if (c->psm == PSM_HIDC) {
    uint8_t boot = 0x70;   // SET_PROTOCOL: boot
    l2_send(l, c->dcid, &boot, 1);
    if (!c->incoming && !chan_of(l, PSM_HIDI, 0)) l2_connect(l, PSM_HIDI, 0);
  } else if (c->psm == PSM_HIDI) kbd_open(l);
  else if (c->psm == PSM_AAP) aap_open(c);
}
static void chan_closed(chan_t *c) {
  if (c->use) { xm_closed(c); return; }
  if (c->psm == PSM_HIDI && c->l == kbd_link) kbd_close();
  if (c->psm == PSM_AAP) aap_closed(c);
  if (c->psm == PSM_AVDTP && c->l == av.l) { av.state = 0; dirty = 1; abs_reset(); }
}

// ---- links ----
static link_t *link_by_handle(uint16_t h) {
  for (int i = 0; i < LINKS; i++) if (links[i].used && links[i].up && links[i].handle == h) return &links[i];
  return NULL;
}
static link_t *link_by_addr(const uint8_t *a) {
  for (int i = 0; i < LINKS; i++) if (links[i].used && !links[i].closing && !memcmp(links[i].addr, a, 6)) return &links[i];
  return NULL;
}
static link_t *link_new(const uint8_t *a, int outgoing) {
  for (int i = 0; i < LINKS; i++) if (!links[i].used) {
    memset(&links[i], 0, sizeof(links[i]));
    links[i].used = 1; links[i].outgoing = outgoing; links[i].since = now_ms();
    memcpy(links[i].addr, a, 6);
    return &links[i];
  }
  return NULL;
}
// why the last try did not work, shown for twenty seconds: 3 not reachable, 4 the key was refused, 5 refused otherwise
static void failed(const uint8_t *a, int why) {
  dev_t_ *d = dev_find(a);
  if (d) { d->fail = why; d->fail_at = now_ms(); dirty = 1; }
}
static void connect_to(const uint8_t *a) {
  dev_t_ *x = dev_find(a);
  if (x) x->fail = 0;
  if (link_by_addr(a) || !link_new(a, 1)) return;
  dirty = 1;
  uint8_t p[13] = { 0 };
  memcpy(p, a, 6);
  put16(p + 6, 0xcc18); p[8] = 1; p[12] = 1;
  cmd(0x0405, p, 13);
}
static void link_ready(link_t *l) {   // authenticated and encrypted
  dev_t_ *d = dev_find(l->addr);
  l->encrypted = 1;
  if (d) { d->stale = 0; d->away = 0; d->fail = 0; }
  for (int i = 0; i < 20; i++) if (chans[i].used && chans[i].l == l && chans[i].state == 1) { chans[i].state = 3; conn_rsp(&chans[i], 0); send_config(&chans[i]); }
  if (!d) return;
  if (is_pairing && !memcmp(l->addr, pairing, 6)) { is_pairing = 0; pin_shown[0] = 0; note("Paired"); keys_save(); }
  // AirPods call us themselves as often as we call them
  if (d->kind == 'a' && strstr(d->name, "AirPods") && !chan_of(l, PSM_AAP, 0)) l2_connect(l, PSM_AAP, 0);
  if (!l->outgoing) return;
  if (d->kind == 'k' && !chan_of(l, PSM_HIDC, 0)) l2_connect(l, PSM_HIDC, 0);
  else if (d->kind == 'a' && !chan_of(l, PSM_AVDTP, 0)) av_begin(l);
}
static void call_link_gone(link_t *l);
static void le_gone(link_t *l);
static void link_gone(link_t *l) {
  for (int i = 0; i < 20; i++) if (chans[i].used && chans[i].l == l) { chans[i].used = 0; chan_closed(&chans[i]); }
  // its packets still waiting are dropped; the chip gives back the ones it held
  int n = aclq_n, w = aclq_head;
  for (int i = 0; i < n; i++) {
    int from = (aclq_head + i) % 64;
    if ((le16(aclq[from] + 1) & 0x0fff) == l->handle) { aclq_n--; continue; }
    if (from != w) { memcpy(aclq[w], aclq[from], aclq_len[from]); aclq_len[w] = aclq_len[from]; }
    w = (w + 1) % 64;
  }
  if (l->le && le_buf_n) le_credits += l->inflight; else credits += l->inflight;
  le_gone(l);
  if (av.l == l) { av.l = NULL; av.state = 0; }
  call_link_gone(l);
  xm_link_gone(l);
  l->used = 0;
  dirty = 1;
}

#include "hfp.h"
#include "xm.h"
static void call_chan_open(chan_t *c) {
  if (c->psm == PSM_SDP) call_sdp_ask(c);
  else if (call.state == C_MUX && c->l == call.l) rfc_send(0, 0x3f, 0, NULL, 0);
}
static void call_link_gone(link_t *l) { bat_forget(l->addr); if (call.l == l && call.state != C_OFF) { call.sco = 0; call_end("the headset went away"); } }

// ---- events from the chip ----
static void le_scan(int on);
static void name_next(void) {
  for (naming = naming < 0 ? 0 : naming + 1; naming < nfound; naming++) if (!found[naming].named) {
    uint8_t p[10] = { 0 };
    memcpy(p, found[naming].addr, 6); p[6] = 1;
    cmd(0x0419, p, 10);
    return;
  }
  naming = -1; scanning = 2; dirty = 1;
  le_scan(1); le_until = now_ms() + 8000;   // then 8 s for Low Energy mice
}
static int pairing_keyless;
static uint8_t others[32][6];   // heard while searching, and not something we could pair: only counted
static int nothers;
static void on_found(const uint8_t *a, const uint8_t *cod) {
  int major = cod[1] & 0x1f;
  if (!(major == 4 || (major == 5 && (cod[0] & 0xcc)))) {   // neither audio nor keyboard, mouse or controller
    for (int i = 0; i < nothers; i++) if (!memcmp(others[i], a, 6)) return;
    if (nothers < 32) { memcpy(others[nothers++], a, 6); dirty = 1; }
    return;
  }
  for (int i = 0; i < nfound; i++) if (!memcmp(found[i].addr, a, 6)) return;
  if (nfound == 16) return;
  found_t *f = &found[nfound++];
  memset(f, 0, sizeof(*f));
  memcpy(f->addr, a, 6); memcpy(f->cod, cod, 3);
  dirty = 1;
}
// Most devices put their name into the answer to a search (extended inquiry response): no need to wait for the search to
// end and ask each one. A shortened name is shown too, and the whole one is still asked for afterwards.
static void on_eir(const uint8_t *a, const uint8_t *eir, int n) {
  for (int k = 0; k + 1 < n && eir[k]; k += eir[k] + 1) {
    int len = eir[k] - 1, type = eir[k + 1];
    if ((type != 0x08 && type != 0x09) || len <= 0 || k + 2 + len > n) continue;
    for (int i = 0; i < nfound; i++) if (!memcmp(found[i].addr, a, 6) && !found[i].named) {
      char raw[249] = { 0 };
      memcpy(raw, eir + k + 2, len < 248 ? len : 248);
      set_name_utf8(found[i].name, raw);
      found[i].named = type == 0x09;
      dirty = 1;
    }
  }
}
static void pair_fail(const char *why) {
  dev_t_ *d = dev_find(pairing);
  if (d && d->type < 0) d->used = 0;
  is_pairing = 0; pin_shown[0] = 0;
  note(why);
}

// bitchat over Bluetooth, stage 1: only listening. "bc on" scans ten seconds out of every thirty, logs who newly
// advertises bitchat's service (its release or test UUID) and writes to DIR/bc how many were heard in the last 90 s.
// It ends by itself three minutes after the last "bc on". Nothing is sent but what an active scan asks for.
#define BCN 32
static int bc_on, bc_link;   // bc_link: connected to a phone and listening, so packets can be sent
static uint32_t bc_next, bc_until;
static struct { uint8_t addr[6]; uint32_t at; } bc_dev[BCN];
static void bc_write(void) {
  char path[300], tmp[310];
  int n = 0;
  snprintf(path, sizeof(path), "%s/bc", dir); snprintf(tmp, sizeof(tmp), "%s.tmp", path);
  if (!bc_on) { unlink(path); return; }
  for (int i = 0; i < BCN; i++) if (bc_dev[i].at && now_ms() - bc_dev[i].at < 90000) n++;
  FILE *f = fopen(tmp, "w");
  if (f) { fprintf(f, "%d %d\n", n, bc_link); fclose(f); rename(tmp, path); }
}
static uint8_t bc_own[6];   // a random address for this: the Kindle's own is not shown to strangers
static void bc_connect(const uint8_t *addr, int atype);
static void bc_send(const char *hex);
static void bc_drop(void);
static void bc_hear(const uint8_t *addr, int test, int rssi, int atype, int connectable) {
  int old = 0;
  for (int i = 0; i < BCN; i++) {
    if (bc_dev[i].at && !memcmp(bc_dev[i].addr, addr, 6)) { int fresh = now_ms() - bc_dev[i].at >= 90000; bc_dev[i].at = now_ms() | 1; if (fresh) bc_write(); if (connectable) bc_connect(addr, atype); return; }
    if ((int32_t)(bc_dev[i].at - bc_dev[old].at) < 0 || !bc_dev[i].at) old = i;
  }
  memcpy(bc_dev[old].addr, addr, 6); bc_dev[old].at = now_ms() | 1;
  say("bitchat: a device heard, rssi %d%s", rssi, test ? " (test build)" : "");
  bc_write();
  if (connectable) bc_connect(addr, atype);
}
static int bc_connecting(void);
static void le_report(const uint8_t *a, uint8_t atype, uint8_t evt, const uint8_t *data, int dn, int8_t rssi) {
  le_t *x = NULL;
  for (int i = 0; i < 24 && !x; i++) if (lefound[i].at && !memcmp(lefound[i].addr, a, 6)) x = &lefound[i];
  for (int i = 0; i < 24 && !x; i++) if (!lefound[i].at) x = &lefound[i];
  if (!x) { x = &lefound[0]; for (int i = 1; i < 24; i++) if ((int32_t)(lefound[i].at - x->at) < 0) x = &lefound[i]; }
  if (!x->at || memcmp(x->addr, a, 6)) { memset(x, 0, sizeof(*x)); memcpy(x->addr, a, 6); }
  if (bc_on) for (int i = 0; i + 1 < dn && data[i]; i += data[i] + 1) {
    if (i + 1 + data[i] > dn) break;
    if (data[i + 1] != 0x06 && data[i + 1] != 0x07) continue;
    for (int k = 0; k + 16 <= data[i] - 1; k += 16) {
      const uint8_t *v = data + i + 2 + k;
      if (!memcmp(v + 1, "\x4b\x3a\x2c\x1d\x8e\x3f\x9b\x5a\x4c\x9e\x4a\x2d\x5e\x7b\xf4", 15) && (v[0] == 0x5c || v[0] == 0x5a)) bc_hear(a, v[0] == 0x5a, rssi, atype, evt == 0 || evt == 1);
    }
  }
  x->atype = atype; x->rssi = rssi; x->at = now_ms() | 1;
  if (evt == 0 || evt == 1) x->connectable = 1;
  for (int i = 0; i + 1 < dn && data[i]; i += data[i] + 1) {   // the advertising data: length, type, value
    int len = data[i] - 1;
    const uint8_t *v = data + i + 2;
    if (i + 1 + data[i] > dn) break;
    switch (data[i + 1]) {
      case 0x08: case 0x09: { char raw[32]; int k = len < 31 ? len : 31; memcpy(raw, v, k); raw[k] = 0; set_name_utf8(x->name, raw); break; }
      case 0xff: if (len >= 2) x->company = le16(v); break;
      case 0x02: case 0x03: for (int k = 0; k + 2 <= len; k += 2) if (le16(v + k) == 0x1812 && !x->hid) x->hid = 1; break;
      case 0x19: if (len >= 2 && le16(v) >> 6 == 15) x->hid = le16(v) == 0x03c1 ? 2 : 1; break;   // appearance: HID
      case 0x06: case 0x07:   // 128 bit service list: the Nordic UART one (MeshCore, Meshtastic serial) has these bytes at its end
        for (int k = 0; k + 16 <= len; k += 16) if (!memcmp(v + k, "\x9e\xca\xdc\x24\x0e\xe5\xa9\xe0\x93\xf3\xa3\xb5\x01\x00\x40\x6e", 16)) x->nus = 1;
        break;
    }
  }
  dirty = 1;
}
static void le_connected(const uint8_t *p, int enhanced);
static void le_meta(const uint8_t *p, int n) {
  if ((p[0] == 0x01 || p[0] == 0x0a) && n >= 12) { le_connected(p + 1, p[0] == 0x0a); return; }
  if (p[0] == 0x02 && n >= 2) {   // advertising reports: a table per field, not one block per device
    int k = p[1];
    if (k < 1 || k > 8) return;
    const uint8_t *et = p + 2, *at = et + k, *ad = at + k, *ln = ad + 6 * k, *dt = ln + k;
    int off = 0, sum = 0;
    if (dt - p > n) return;
    for (int j = 0; j < k; j++) sum += ln[j];
    const uint8_t *rs = dt + sum;
    if (rs + k > p + n) return;
    for (int i = 0; i < k; i++) {
      le_report(ad + 6 * i, at[i], et[i], dt + off, ln[i], (int8_t)rs[i]);
      off += ln[i];
    }
  }
}
#include "findmy.h"
// Find My: one advertisement, paused whenever the radio scans or starts a connection (the chip has one random
// address, and it may not change then). fm_tick() takes it up again.
static struct { int have, on, sending; uint32_t idx; long long paired, since; uint8_t master[28], skn0[32], sk[32], key[28]; uint32_t keyed, hold; } fm;
static void fm_pause(void) {
  uint8_t off = 0;
  if (fm.sending) { cmd(0x200a, &off, 1); fm.sending = 0; dirty = 1; }
}
static int fm_hex(const char *s, uint8_t *out, int n) {
  if ((int)strlen(s) != 2 * n) return 0;
  for (int i = 0; i < n; i++) { unsigned v; if (!isxdigit((unsigned char)s[2*i]) || !isxdigit((unsigned char)s[2*i+1]) || sscanf(s + 2 * i, "%2x", &v) != 1) return 0; out[i] = v; }
  return 1;
}
static void fm_load(void) {
  char path[300], mk[80] = "", sk[80] = "";
  fm_pause();
  memset(&fm, 0, sizeof(fm));
  snprintf(path, sizeof(path), "%s/findmy.seed", dir);
  FILE *f = fopen(path, "r");
  if (f) {
    fm.have = fscanf(f, "%lld %79s %79s", &fm.paired, mk, sk) == 3 && fm_hex(mk, fm.master, 28) && fm_hex(sk, fm.skn0, 32);
    fclose(f);
    if (!fm.have) say("find my: the key file is not one");
  }
  memcpy(fm.sk, fm.skn0, 32);
  snprintf(path, sizeof(path), "%s/findmy.on", dir);
  fm.on = access(path, F_OK) == 0;
  dirty = 1;
}
static void fm_switch(int on) {
  char path[300];
  snprintf(path, sizeof(path), "%s/findmy.on", dir);
  if (on) { FILE *f = fopen(path, "w"); if (f) fclose(f); } else unlink(path);
  fm.on = on;
  if (!on) fm_pause();
  dirty = 1;
}

static void hog_unwait(void);
static void le_scan(int on) {
  uint8_t prm[7] = { 1, 0x60, 0, 0x12, 0, 0, 0 }, en[2] = { (uint8_t)on, 0 };
  if (on) hog_unwait();
  if (on && !le_scanning) { fm_pause(); if (bc_on) { cmd(0x2005, bc_own, 6); prm[5] = 1; } cmd(0x200b, prm, 7); cmd(0x200c, en, 2); le_scanning = 1; le_until = now_ms() + 30000; }
  else if (!on && le_scanning) { cmd(0x200c, en, 2); le_scanning = 0; }
  dirty = 1;
}
#include "le.h"
static void le_refused(int why) {   // the chip would not even try to connect
  for (int i = 0; i < N_SESS; i++) if (sess[i].state == LE_CONNECTING && sess[i].l && !sess[i].l->up) {
    ls = &sess[i];
    say("le: connect refused (%02x)", why);
    ls->l->used = 0; ls->l = NULL;
    if (ls->hid && hog.waiting) { hog.waiting = 0; ls->state = LE_OFF; hog.retry = now_ms() + 10000; }
    else if (ls->hid) le_fail("Could not connect");
    else node_failed("Could not connect");
  }
}
static void on_event(const uint8_t *e, int n) {
  const uint8_t *p = e + 2;
  link_t *l;
  dev_t_ *d;
  uint8_t r[32];
  (void)n;
  if (le_logging() && e[0] != 0x3e) say("le: event %02x, %d bytes", e[0], e[1]);
  switch (e[0]) {
    case 0x0e:   // command complete
      cmd_busy = 0;
      if (le16(p + 1) == 0x200e && p[3]) le_cancelling = 0;   // nothing was pending
      { uint16_t op = le16(p + 1); if (p[3] && (op == 0x0c6d || op == 0x200b || op == 0x200c || op == 0x2005 || op == 0x2006 || op == 0x2008 || op == 0x200a)) say("chip: LE command %04x refused (%02x)", op, p[3]);
        if (p[3] && fm.sending && (op == 0x2005 || op == 0x2006 || op == 0x2008 || op == 0x200a)) {
          fm_pause();   // no sending under a half-set address
          fm.hold = (now_ms() + 60000) | 1;
        } }
      if (le16(p + 1) == 0x1405) say("le: the chip knows this link: status %02x, signal %d dBm", p[3], p[3] ? 0 : (int8_t)p[6]);
      if (le16(p + 1) == 0x2015) say("le: channel map asked: status %02x", p[3]);
      if (le16(p + 1) == 0x201c && !p[3]) say("chip: LE states %02x %02x %02x %02x %02x %02x %02x %02x", p[4], p[5], p[6], p[7], p[8], p[9], p[10], p[11]);
      if (le16(p + 1) == 0x2002 && !p[3] && le16(p + 4) && p[6]) { le_buf_len = le16(p + 4); le_buf_n = le_credits = p[6]; say("chip: LE buffers %d of %d bytes", le_buf_n, le_buf_len); }
      if (le16(p + 1) == 0x1009 && !p[3]) memcpy(own_addr, p + 4, 6);
      if (le16(p + 1) == 0x1005 && !p[3]) { acl_max = le16(p + 4); credits = le16(p + 7); if (acl_max < 27) acl_max = 27; }
      break;
    case 0x0f:   // command status
      cmd_busy = 0;
      if (p[0] && le16(p + 2) == 0x0428 && call.state == C_SCO) call_sco_failed(p[0]);
      if (p[0] && le16(p + 2) == 0x200d) le_refused(p[0]);
      if (p[0] && le16(p + 2) == 0x0405) {
        for (int i = 0; i < LINKS; i++) if (links[i].used && !links[i].up && links[i].outgoing && !links[i].le) links[i].used = 0;
        if (is_pairing) pair_fail("Pairing failed");
      }
      break;
    case 0x13:   // packets the chip has sent
      for (int i = 0; i < p[0]; i++) {
        uint16_t h = le16(p + 1 + 4 * i), c = le16(p + 3 + 4 * i);
        if (le_logging()) say("le: the chip sent %u packet(s) on handle %03x", c, h);
        if ((l = link_by_handle(h))) { if (l->le && le_buf_n) le_credits += c; else credits += c; l->inflight -= c > l->inflight ? l->inflight : c; }
      }
      break;
    case 0x04: {   // somebody calls
      d = dev_find(p);
      int wanted = (d && d->type >= 0) || (is_pairing && !memcmp(p, pairing, 6));
      memcpy(r, p, 6); r[6] = wanted ? 0 : 0x0f;   // be the central
      if (wanted && (link_by_addr(p) || link_new(p, 0))) cmd(0x0409, r, 7);
      else { r[6] = 0x0f; cmd(0x040a, r, 7); }
      break;
    }
    case 0x03:   // connection complete
      if (!(l = link_by_addr(p + 3))) break;
      if (p[0]) {
        l->used = 0;
        failed(l->addr, 3);
        if (is_pairing && !memcmp(p + 3, pairing, 6)) pair_fail("Not reachable");
        break;
      }
      l->up = 1; l->handle = le16(p + 1) & 0x0fff;
      { uint8_t q[4]; put16(q, l->handle); put16(q + 2, 0x0005); cmd(0x080d, q, 4); }   // role switch and sniff
      if (l->outgoing) { l->authing = 1; cmd_handle(0x0411, l->handle, -1); }
      if ((d = dev_find(l->addr)) && !d->name[0]) { uint8_t q[10] = { 0 }; memcpy(q, l->addr, 6); q[6] = 1; cmd(0x0419, q, 10); }   // a pairing taken over without one
      dirty = 1;
      break;
    case 0x05:   // disconnected
      if (!p[0] && call.sco && le16(p + 1) == call.sco) { call.sco = 0; call_end("the voice link closed"); break; }
      if (p[0] || !(l = link_by_handle(le16(p + 1)))) break;
      if (l->le) say("le: link closed, reason 0x%02x", p[3]);
      if (is_pairing && !memcmp(l->addr, pairing, 6)) pair_fail("Pairing failed");
      if (!l->le) { dev_t_ *x = dev_find(l->addr); if (x && x->kind == 'a') say("speaker: gone, reason 0x%02x", p[3]); }
      link_gone(l);
      break;
    case 0x06:   // authentication complete
      if (!(l = link_by_handle(le16(p + 1)))) break;
      l->authing = 0;
      if (p[0]) {
        say("authentication failed (%u)", p[0]);
        failed(l->addr, 4);
        if ((d = dev_find(l->addr)) && d->kind == 'k' && d->type >= 0 && !is_pairing) {   // its key no longer fits: it needs pairing again
          char m[64];
          d->stale = 1;
          snprintf(m, sizeof(m), "Pair again: %.40s", d->name[0] ? d->name : "keyboard");
          note(m);
        }
        if (is_pairing && !memcmp(l->addr, pairing, 6)) pair_fail("Pairing failed");
        cmd_handle(0x0406, l->handle, 0x13);
      } else cmd_handle(0x0413, l->handle, 1);
      break;
    case 0x08:   // encryption changed
      if ((l = link_by_handle(le16(p + 1))) && l->le) { le_enc_event(l, p[0], p[3]); break; }
      if (!p[0] && p[3] && l) link_ready(l);
      break;
    case 0x14:   // mode change: awake, or asleep between slots (sniff)
      if (p[0] || !(l = link_by_handle(le16(p + 1)))) break;
      l->napping = p[3] == 2;
      if (l == av.l) say("speaker: link %s, interval %u", l->napping ? "asleep (sniff)" : "awake", le16(p + 4));
      if (l == av.l && l->napping && av.state == 4) cmd_handle(0x0804, l->handle, -1);
      break;
    case 0x17:   // link key wanted
      d = dev_find(p);
      if (d && d->type >= 0 && !(is_pairing && !memcmp(p, pairing, 6))) { memcpy(r, p, 6); memcpy(r + 6, d->key, 16); cmd(0x040b, r, 22); }
      else cmd_addr(0x040c, p);
      break;
    case 0x18:   // a new link key
      if (is_pairing && !memcmp(p, pairing, 6)) {
        d = dev_add(p); memcpy(d->key, p + 6, 16); d->type = p[22];
      } else if ((d = dev_find(p)) && d->type >= 0) { memcpy(d->key, p + 6, 16); d->type = p[22]; keys_save(); }
      break;
    case 0x16:   // old style pairing: a PIN
      if (!is_pairing || memcmp(p, pairing, 6)) { cmd_addr(0x040e, p); break; }
      d = dev_add(p);
      if (d->kind == 'k' && !pairing_keyless) {
        unsigned v = 0;
        FILE *f = fopen("/dev/urandom", "r");
        if (f) { if (fread(&v, sizeof(v), 1, f) != 1) v = now_ms(); fclose(f); }
        snprintf(pin_shown, sizeof(pin_shown), "%04u", v % 10000);
      } else strcpy(pin_shown, "0000");
      memset(r, 0, 23); memcpy(r, p, 6); r[6] = 4; memcpy(r + 7, pin_shown, 4);
      cmd(0x040d, r, 23);
      if (d->kind != 'k' || pairing_keyless) pin_shown[0] = 0;
      dirty = 1;
      break;
    case 0x31:   // which kind of pairing: only when we asked for it
      memcpy(r, p, 6);
      if (!is_pairing || memcmp(p, pairing, 6)) { r[6] = 0x18; cmd(0x0434, r, 7); break; }
      d = dev_find(p);
      r[6] = 1; r[7] = 0; r[8] = d && d->kind == 'k' && !pairing_keyless ? 0x05 : 0x04;
      cmd(0x042b, r, 9);
      break;
    case 0x33:   // "is this the same number?": yes, for the device the owner chose
      cmd_addr(is_pairing && !memcmp(p, pairing, 6) ? 0x042c : 0x042d, p);
      break;
    case 0x3b:   // the number to type on the keyboard
      if (is_pairing && !memcmp(p, pairing, 6)) { snprintf(pin_shown, sizeof(pin_shown), "%06u", (unsigned)(le16(p + 6) | (unsigned)le16(p + 8) << 16) % 1000000); dirty = 1; }
      break;
    case 0x02: case 0x22: case 0x2f:   // inquiry results
      if (p[0] == 1) on_found(p + 1, p + (e[0] == 0x02 ? 10 : 9));
      if (e[0] == 0x2f && p[0] == 1 && e[1] > 15) on_eir(p + 1, p + 15, e[1] - 15);
      break;
    case 0x2c: call_sco_complete(p); break;
    case 0x3e:
      if (le_logging() && p[0] != 0x02 && p[0] != 0x01 && p[0] != 0x0a) say("le: meta event %02x, %d bytes", p[0], e[1]); le_meta(p, e[1]); break;
    case 0x01: name_next(); break;   // inquiry over: ask for the names
    case 0x07:   // a name
      if (!p[0] && (d = dev_find(p + 1)) && !d->name[0]) { char raw[249]; memcpy(raw, p + 7, 248); raw[248] = 0; set_name_utf8(d->name, raw); kind_by_name(d); keys_save(); }
      for (int i = 0; i < nfound; i++) if (!memcmp(found[i].addr, p + 1, 6)) { found[i].named = 1; if (!p[0]) { char raw[249]; memcpy(raw, p + 7, 248); raw[248] = 0; set_name_utf8(found[i].name, raw); }; }
      dirty = 1;
      if (naming >= 0) name_next();
      break;
  }
}

static void on_acl(const uint8_t *p, int n) {
  uint16_t hf = le16(p);
  link_t *l = link_by_handle(hf & 0x0fff);
  int len = le16(p + 2);
  p += 4; n -= 4;
  if (le_logging()) say("le: data in, handle %03x, %d bytes, %s", hf & 0x0fff, len, l ? "known" : "unknown link");
  if (!l || len > n) return;
  if (((hf >> 12) & 3) != 1) {   // the first piece
    if (len < 4) return;
    l->rx_need = le16(p) + 4; l->rx_len = 0;
  }
  if (!l->rx_need || l->rx_len + len > (int)sizeof(l->rx) || l->rx_need > (int)sizeof(l->rx)) { l->rx_need = 0; return; }
  memcpy(l->rx + l->rx_len, p, len);
  l->rx_len += len;
  if (l->rx_len < l->rx_need) return;
  uint16_t cid = le16(l->rx + 2);
  const uint8_t *d = l->rx + 4;
  int dn = l->rx_need - 4;
  l->rx_need = 0;
  if (l->le) { le_cid(l, cid, d, dn); return; }
  if (cid == 1) {
    for (int i = 0; i + 4 <= dn; i += 4 + le16(d + i + 2)) {
      int sn = le16(d + i + 2);
      if (i + 4 + sn > dn) break;
      on_signal_pdu(l, d[i], d[i + 1], d + i + 4, sn);
    }
    return;
  }
  chan_t *c = chan_by_scid(l, cid);
  if (!c || c->state != 4) return;
  if (c->use) xm_data(c, d, dn);
  else if (c->psm == PSM_SDP && !c->incoming) call_sdp_answer(c, d, dn);
  else if (c->psm == PSM_SDP) on_sdp(c, d, dn);
  else if (c->psm == PSM_RFCOMM) rfc_data(d, dn);
  else if (c->psm == PSM_AVDTP && !c->media) on_avdtp(c, d, dn);
  else if (c->psm == PSM_AVCTP) on_avctp(c, d, dn);
  else if (c->psm == PSM_AAP) on_aap(c, d, dn);
  else if (c->psm == PSM_HIDC || c->psm == PSM_HIDI) on_hid(c, d, dn);
}

static void hci_read(void) {
  static uint8_t rx[8192];
  static int have;
  int n = read(hci_fd, rx + have, sizeof(rx) - have);
  if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) { say("chip: lost"); exit(1); }
  if (n < 0) return;
  rx_at = now_ms();
  have += n;
  for (;;) {
    int len = 0;
    if (have < 1) break;
    if (rx[0] == 4) { if (have >= 3) len = 3 + rx[2]; }
    else if (rx[0] == 2) { if (have >= 5) len = 5 + le16(rx + 3); }
    else if (rx[0] == 3) { if (have >= 4) len = 4 + rx[3]; }
    else { say("chip: unexpected byte, %d dropped", have); have = 0; break; }
    if (len > 4096) { have = 0; break; }
    if (!len || have < len) break;
    if (rx[0] == 4) on_event(rx + 1, len - 1);
    else if (rx[0] == 2) on_acl(rx + 1, len - 1);
    memmove(rx, rx + len, have - len);
    have -= len;
  }
}

// ---- control and state ----
static void state_write(void) {
  char path[256], tmp[260], a[18];
  snprintf(path, sizeof(path), "%s/state", dir);
  snprintf(tmp, sizeof(tmp), "%s.new", path);
  FILE *f = fopen(tmp, "w");
  if (!f) return;
  fprintf(f, "tool|1\non|1\nstack|kbt\nscan|%d\npair|%d\n", scanning != 0, is_pairing);   // stack: one list for sound and keyboards
  if (nothers) fprintf(f, "other|%d\n", nothers);
  if (pin_shown[0]) fprintf(f, "pin|%s\n", pin_shown);
  if (message[0]) fprintf(f, "msg|%s\n", message);
  for (int i = 0; i < 12; i++) {
    dev_t_ *d = &devs[i];
    if (!d->used || d->type < 0) continue;
    link_t *l = link_by_addr(d->addr);
    int on = d->kind == 'm' ? hog_on && !memcmp(sess[S_MOUSE].addr, d->addr, 6) : l && (d->kind == 'k' ? kbd_link == l : av.l == l && av.state >= 2);
    addr_str(d->addr, a);
    // the last field: 0 not connected, 1 connected, 2 connecting, 3 to 5 why it just did not work
    int st = on ? 1 : l && !(d->kind == 'm' && hog.waiting) && now_ms() - l->since < 20000 ? 2 : d->fail;
    fprintf(f, "%c|%s|%s|%s|%d\n", d->kind == 'a' ? 'a' : 'p', a, d->kind == 'm' ? "le" : "classic", d->name[0] ? d->name : a, st);
  }
  for (int i = 0; i < 24; i++) {   // l|address|signal dBm|name|company|nus|seconds ago|connectable|address type
    le_t *x = &lefound[i];
    if (!x->at || now_ms() - x->at > 90000) continue;
    addr_str(x->addr, a);
    fprintf(f, "l|%s|%d|%s|%u|%d|%u|%d|%d\n", a, x->rssi, x->name, x->company, x->nus, (now_ms() - x->at) / 1000, x->connectable, x->atype);
  }
  for (int i = 0; i < 24; i++) {   // Low Energy mice the search heard
    le_t *x = &lefound[i];
    dev_t_ *d = x->at ? dev_find(x->addr) : NULL;
    if (!x->at || x->hid != 1 || now_ms() - x->at > 90000 || (d && d->type >= 0)) continue;
    addr_str(x->addr, a);
    fprintf(f, "f|%s|le|%s|m\n", a, x->name[0] ? x->name : a);
  }
  aap_state_write(f);
  xm_state_write(f);
  bat_state_write(f);
  fprintf(f, "le|%d\n", le_scanning);
  fprintf(f, "fm|%d|%d|%d|%lld\n", fm.have, fm.on, fm.sending, fm.since);   // key there, switched on, sending, since when
  le_state_write(f);
  for (int i = 0; i < nfound; i++) {
    dev_t_ *d = dev_find(found[i].addr);
    if (d && d->type >= 0) continue;
    addr_str(found[i].addr, a);
    fprintf(f, "f|%s|classic|%s|%c\n", a, found[i].name[0] ? found[i].name : a, (found[i].cod[1] & 0x1f) == 4 ? 'a' : 'k');
  }
  fclose(f);
  rename(tmp, path);
  dirty = 0;
}
static void command(char *line) {
  uint8_t a[6];
  char *arg = strchr(line, ' ');
  if (arg) *arg++ = 0;
  note("");
  if (!strcmp(line, "quit")) stop = 1;
  else if (!strcmp(line, "aap") && arg) aap_command(arg);
  else if (!strcmp(line, "hangup")) call_end(NULL);
  else if (!strcmp(line, "lescan")) { le_scan(1); le_until = now_ms() + 30000; }   // the list is kept: entries not heard for a while drop out of the state
  else if (!strcmp(line, "lestop")) le_scan(0);
  else if (!strcmp(line, "findmy") && arg) { if (!strcmp(arg, "reload")) fm_load(); else if (!strcmp(arg, "on") || !strcmp(arg, "off")) fm_switch(arg[1] == 'n'); }
  else if (!strcmp(line, "bcsend") && arg) bc_send(arg);
  else if (!strcmp(line, "bc") && arg) {
    int on = !strcmp(arg, "on");
    bc_until = now_ms() + 180000;
    if (on != bc_on) { if (!on) bc_drop(); bc_on = on; bc_next = now_ms(); memset(bc_dev, 0, sizeof(bc_dev)); if (!on) le_scan(0); else { for (int i = 0; i < 6; i++) bc_own[i] = rand() >> 7; { FILE *r = fopen("/dev/urandom", "r"); if (r) { if (fread(bc_own, 1, 6, r) != 6) {} fclose(r); } } bc_own[5] |= 0xc0; } bc_write(); say("bitchat: listening %s", on ? "on" : "off"); }
  }
  else if (!strcmp(line, "leconnect") && arg) {
    char *ty = strchr(arg, ' ');
    if (ty) *ty++ = 0;
    if (addr_parse(arg, a)) le_connect(a, ty ? atoi(ty) : 0);
  }
  else if (!strcmp(line, "lepass") && arg) { ls = &sess[S_NODE]; le_pass(arg); }
  else if (!strcmp(line, "ledisconnect")) { ls = &sess[S_NODE]; if (ls->l) { le_drop(); le_set(LE_OFF, NULL); } }
  else if (!strcmp(line, "leforget") && arg && addr_parse(arg, a)) le_forget(a);
  else if (!strcmp(line, "call") && arg) {
    char *spk = strchr(arg, ' ');
    char *heard = spk ? strchr(spk + 1, ' ') : NULL;
    if (spk) *spk++ = 0;
    if (heard) *heard++ = 0;
    if (spk) call_start(arg, spk, heard);
  }
  else if (!strcmp(line, "scan") && !scanning) {
    static const uint8_t inq[5] = { 0x33, 0x8b, 0x9e, 8, 0 };
    nfound = 0; nothers = 0; naming = -1; scanning = 1;
    cmd(0x0401, inq, 5);
  } else if (arg && addr_parse(arg, a)) {
    le_t *lm = NULL;
    for (int i = 0; i < 24; i++) if (lefound[i].at && lefound[i].hid == 1 && !memcmp(lefound[i].addr, a, 6)) lm = &lefound[i];
    dev_t_ *m = dev_find(a);
    if (m && m->kind != 'm') m = NULL;
    if (!strcmp(line, "pair") && lm) {
      if (scanning == 1) cmd(0x0402, NULL, 0);
      scanning = 0; naming = -1;
      hog_pair(a, lm->atype, lm->name);
    } else if (m && m->type >= 0) {
      ls = &sess[S_MOUSE];
      int mine = !memcmp(ls->addr, a, 6);
      if (!strcmp(line, "connect")) { m->away = m->stale = 0; hog_connect(a, m->type & 1, 1); }
      else if (!strcmp(line, "disconnect")) { m->away = 1; if (mine) { le_drop(); le_set(LE_OFF, NULL); } }
      else if (!strcmp(line, "remove")) { if (mine) { le_drop(); le_set(LE_OFF, NULL); } m->used = 0; le_forget(a); keys_save(); }
    } else if (!strcmp(line, "pair")) {
      if (scanning) { if (scanning == 1) cmd(0x0402, NULL, 0); scanning = 0; naming = -1; le_scan(0); }
      dev_t_ *d = dev_add(a);
      for (int i = 0; i < nfound; i++) if (!memcmp(found[i].addr, a, 6)) {
        d->kind = (found[i].cod[1] & 0x1f) == 4 ? 'a' : 'k';
        snprintf(d->name, sizeof(d->name), "%s", found[i].name);
      }
      if (d->kind == '?') d->kind = 'k';
      pairing_keyless = 0;   // a mouse or a controller: nothing to type a number on
      for (int i = 0; i < nfound; i++) if (!memcmp(found[i].addr, a, 6)) pairing_keyless = (found[i].cod[1] & 0x1f) == 5 && !(found[i].cod[0] & 0x40);
      kind_by_name(d);
      memcpy(pairing, a, 6); is_pairing = 1; pairing_until = now_ms() + 90000;
      link_t *l = link_by_addr(a);
      if (l && l->up) cmd_handle(0x0406, l->handle, 0x13);
      connect_to(a);
    } else if (!strcmp(line, "connect")) {
      dev_t_ *d = dev_find(a);
      if (d && d->kind == 'a' && av.l && memcmp(av.l->addr, a, 6)) cmd_handle(0x0406, av.l->handle, 0x13);   // one speaker at a time
      if (d && d->kind == 'k') { d->away = 0; if (kbd_link && kbd_link->up && memcmp(kbd_link->addr, a, 6)) { dev_t_ *o = dev_find(kbd_link->addr); if (o) o->away = 1; cmd_handle(0x0406, kbd_link->handle, 0x13); } }   // one keyboard at a time
      connect_to(a);
    } else if (!strcmp(line, "disconnect")) {
      link_t *l = link_by_addr(a);
      dev_t_ *d = dev_find(a);
      if (d && d->kind == 'k') d->away = 1;   // the owner let it go: it is not looked for again, until Connect or a key on it
      if (l && l->up) cmd_handle(0x0406, l->handle, 0x13);
    }
    else if (!strcmp(line, "remove")) {
      link_t *l = link_by_addr(a);
      dev_t_ *d = dev_find(a);
      if (l && l->up) cmd_handle(0x0406, l->handle, 0x13);
      if (d) d->used = 0;
      keys_save();
    }
  }
  dirty = 1;
}
static void ctl_read(void) {
  static char buf[1400];
  static int have;
  int n = read(ctl_fd, buf + have, sizeof(buf) - 1 - have);
  if (n <= 0) return;
  have += n;
  buf[have] = 0;
  char *s = buf, *nl;
  while ((nl = strchr(s, '\n'))) { *nl = 0; command(s); s = nl + 1; }
  have = strlen(s);
  memmove(buf, s, have);
  if (have >= (int)sizeof(buf) - 1) have = 0;
}

// with no speaker to be had, what is played is thrown away at its own pace, so that nobody waits on the pipe
static void drain_tick(void) {
  static uint8_t waste[17640];   // a tenth of a second
  if (av.state || call_busy || !audio_waiting()) return;
  for (int i = 0; i < LINKS; i++) {
    dev_t_ *d = links[i].used ? dev_find(links[i].addr) : NULL;
    if (d && d->kind == 'a') return;   // one is on its way
  }
  if (read(audio_fd, waste, sizeof(waste)) < 0) return;
}

static uint8_t fm_battery(void) {   // two bits of the status byte: full, medium, low, critical
  static const char *at[] = { "/sys/class/power_supply/bd71827_bat/capacity", "/sys/class/power_supply/battery/capacity" };
  for (int i = 0; i < 2; i++) {
    FILE *f = fopen(at[i], "r");
    int pc = -1;
    if (!f) continue;
    if (fscanf(f, "%d", &pc) != 1) pc = -1;
    fclose(f);
    if (pc >= 0) return pc >= 60 ? 0x00 : pc >= 30 ? 0x40 : pc >= 10 ? 0x80 : 0xc0;
  }
  return 0;
}
static void fm_tick(void) {
  if (!fm.have || !fm.on) { fm_pause(); return; }
  if (fm.hold && (int32_t)(now_ms() - fm.hold) < 0) return;   // the chip said no: not again at once
  fm.hold = 0;
  if (le_scanning || node_connecting() || (sess[S_MOUSE].state == LE_CONNECTING && !hog.waiting)) return;
  long long t = time(NULL);
  uint32_t step = t > fm.paired ? (uint32_t)((t - fm.paired) / 900) : 0;
  if (step > 200000) return;   // five years: a clock that is far off
  if (!fm.keyed || step != fm.idx) {
    fm_pause();
    if (step < fm.idx || !fm.keyed) { memcpy(fm.sk, fm.skn0, 32); fm.idx = 0; }
    for (; fm.idx < step; fm.idx++) { uint8_t next[32]; fm_kdf(fm.sk, "update", next, 32); memcpy(fm.sk, next, 32); }
    fm_key(fm.master, fm.sk, fm.key);
    fm.keyed = 1;
  }
  if (fm.sending) return;
  uint8_t addr[6] = { fm.key[5], fm.key[4], fm.key[3], fm.key[2], fm.key[1], (uint8_t)(fm.key[0] | 0xc0) };
  uint8_t prm[15] = { 0x40, 0x06, 0x40, 0x06, 3, 1, 0, 0, 0, 0, 0, 0, 0, 7, 0 };   // once a second, not connectable
  uint8_t data[32] = { 31, 30, 0xff, 0x4c, 0x00, 0x12, 0x19, 0 };
  uint8_t on = 1;
  data[7] = fm_battery();
  memcpy(data + 8, fm.key + 6, 22);
  data[30] = fm.key[0] >> 6; data[31] = 0;
  hog_unwait();   // the address cannot be changed while a connect is pending
  cmd(0x2005, addr, 6); cmd(0x2006, prm, 15); cmd(0x2008, data, 32); cmd(0x200a, &on, 1);
  fm.sending = 1;
  if (!fm.since) fm.since = t;
  dirty = 1;
}

// speakers: connect when there is something to play; keyboards call by themselves
static void idle_tick(void) {
  uint32_t now = now_ms();
  if (is_pairing && (int32_t)(now - pairing_until) > 0) pair_fail("Pairing took too long");
  if (le_scanning && (int32_t)(now - le_until) > 0) { le_scan(0); if (bc_on) bc_write(); }
  if (scanning == 2 && !le_scanning) { scanning = 0; dirty = 1; }
  if (bc_on && (int32_t)(now - bc_until) > 0) { bc_drop(); bc_on = 0; le_scan(0); bc_write(); say("bitchat: listening off (nobody asked for a while)"); }
  if (bc_on && !le_scanning && !bc_connecting() && (int32_t)(now - bc_next) >= 0) { bc_next = now + 30000; le_scan(1); le_until = now + 10000; }
  le_tick();
  hog_tick();
  fm_tick();
  // a reason shown goes away by itself, and "connecting" must not stay for ever
  { static uint32_t st;
    if (now - st > 1000) {
      st = now;
      for (int i = 0; i < 12; i++) if (devs[i].fail && now - devs[i].fail_at > 20000) { devs[i].fail = 0; dirty = 1; }
      for (int i = 0; i < LINKS; i++) if (links[i].used && !links[i].le && now - links[i].since < 25000) dirty = 1;
    } }
  { static uint32_t lt; if (le_scanning && now - lt > 1000) { lt = now; dirty = 1; } }
  for (int i = 0; i < LINKS; i++) {
    link_t *l = &links[i];
    if (!l->used) continue;
    if (!l->up && !l->le && now - l->since > 20000) l->used = 0;
    dev_t_ *d = dev_find(l->addr);
    // a speaker that called us and then waits for us to set up the sound
    if (l->up && !l->outgoing && l->encrypted && d && d->kind == 'a' && now - l->since > 3000 && !chan_of(l, PSM_AVDTP, 0) && !av.state) av_begin(l);
  }
  if (!av.state && (!av.l || !av.l->used) && audio_waiting() && (int32_t)(now - av.retry_at) > 0) {
    static int turn;
    av.retry_at = now + 10000;
    for (int k = 0; k < 12; k++) {
      dev_t_ *d = &devs[(turn + k) % 12];
      if (!d->used || d->kind != 'a' || d->type < 0 || link_by_addr(d->addr)) continue;
      turn = (turn + k + 1) % 12;
      connect_to(d->addr);
      break;
    }
  }
}

// A keyboard that is paired but not connected is called every 30 s for ten minutes after start (it may have been off or
// away); after that it calls by itself when a key is pressed. One whose key no longer fits is not called again.
static uint32_t kbd_retry_at, kbd_retry_until;
static void keyboard_tick(void) {
  uint32_t now = now_ms();
  if (!kbd_retry_until || (int32_t)(now - kbd_retry_until) > 0 || (int32_t)(now - kbd_retry_at) < 0 || is_pairing) return;
  kbd_retry_at = now + 30000;
  for (int i = 0; i < 12; i++) {
    dev_t_ *d = &devs[i];
    if (d->used && d->kind == 'k' && d->type >= 0 && !d->stale && !d->away && !link_by_addr(d->addr)) { connect_to(d->addr); break; }
  }
}
static void on_term(int s) { (void)s; stop = 1; }

static void hci_open(void) {
  const char *test = getenv("KBT_HCI");
  if (test) {
    struct sockaddr_un u = { .sun_family = AF_UNIX };
    snprintf(u.sun_path, sizeof(u.sun_path), "%s", test);
    hci_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (hci_fd < 0 || connect(hci_fd, (struct sockaddr *)&u, sizeof(u))) { say("test chip: %s", strerror(errno)); exit(1); }
    fcntl(hci_fd, F_SETFL, O_NONBLOCK);
  } else if ((hci_fd = open("/dev/stpbt", O_RDWR | O_NONBLOCK)) < 0) { say("open /dev/stpbt: %s", strerror(errno)); exit(1); }
}

static void setup_chip(void) {
  static const uint8_t mask[8] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x3f };
  static const uint8_t cod[3] = { 0x0c, 0x01, 0x1a }, one = 1, page_scan = 2, with_names = 2;
  static const uint8_t mtk1[] = { 0x07, 0x80, 0x00, 0x06, 0x05, 0x07, 0x00, 0x01 }, mtk2[] = { 0xff, 0xff, 0xff }, mtk3[] = { 0x03, 0x04, 0, 0, 0, 0, 0 };
  static uint8_t name[248] = "Kindle";
  uint8_t policy[2] = { 0x05, 0x00 };
  cmd(0x0c03, NULL, 0);
  if (have_adapter) cmd(0xfc1a, adapter, 6);   // the address the other devices are paired with
  cmd(0xfc79, mtk1, sizeof(mtk1));
  cmd(0xfc93, mtk2, sizeof(mtk2));
  cmd(0xfc7a, mtk3, sizeof(mtk3));
  cmd(0x1005, NULL, 0);
  cmd(0x0c01, mask, 8);
  cmd(0x0c56, &one, 1);
  cmd(0x0c45, &with_names, 1);   // search answers come with the signal strength and the name
  cmd(0x0c24, cod, 3);
  cmd(0x0c26, "\x60\x00", 2);   // voice: 16 bit linear in, CVSD on air
  cmd(0x0c13, name, 248);
  cmd(0x1009, NULL, 0);   // our own address, for the LE pairing
  cmd(0x2002, NULL, 0);   // the chip's LE buffers
  cmd(0x201c, NULL, 0);   // which LE states it can be in at once
  cmd(0x0c6d, "\x01\x01", 2);   // LE supported by this host
  cmd(0x080f, policy, 2);
  cmd(0x0c1a, &page_scan, 1);
}

int main(int argc, char **argv) {
  const char *amazon = NULL, *khp = NULL, *names = NULL;
  int o;
  setvbuf(stdout, NULL, _IOLBF, 0);
  while ((o = getopt(argc, argv, "d:a:b:k:n:")) != -1) {
    if (o == 'd') dir = optarg; else if (o == 'a') fifo_path = optarg; else if (o == 'b') amazon = optarg; else if (o == 'k') khp = optarg; else if (o == 'n') names = optarg;
  }
  if (!dir || !fifo_path) { fprintf(stderr, "usage: kbt -d DIR -a FIFO [-b bt_config.conf] [-k pairing_keys.json] [-n devices.conf]\n"); return 2; }
  mkdir(dir, 0700);
  keys_load();
  fm_load();
  import_amazon(amazon);
  import_khp(khp);
  import_names(names);
  keys_save();
  gain_path = getenv("BTMUSIC_GAIN");
  keys_path = getenv("BTMUSIC_KEYS");
  signal(SIGTERM, on_term);
  signal(SIGINT, on_term);
  signal(SIGPIPE, SIG_IGN);
  hci_open();
  char path[256];
  snprintf(path, sizeof(path), "%s/ctl", dir);
  unlink(path);
  if (mkfifo(path, 0600) || (ctl_fd = open(path, O_RDWR | O_NONBLOCK)) < 0) { say("control: %s", strerror(errno)); return 1; }
  bridge_open();
  mkfifo(fifo_path, 0600);
  if ((audio_fd = open(fifo_path, O_RDWR | O_NONBLOCK)) < 0) { say("sound: %s", strerror(errno)); return 1; }
  setup_chip();
  { int n = 0; for (int i = 0; i < 12; i++) n += devs[i].used; say("kbt up, %d paired", n); }
  int called = 0;
  uint32_t idle_at = 0;
  while (!stop) {
    struct pollfd p[5] = { { .fd = hci_fd, .events = POLLIN }, { .fd = ctl_fd, .events = POLLIN }, { .fd = call.state == C_UP ? call.voice_fd : -1, .events = POLLIN }, { .fd = mesh_listen, .events = POLLIN }, { .fd = mesh_cl, .events = POLLIN } };
    poll(p, 5, mq_n || av.state == 4 || (call.state && call.state != C_BATT) ? 5 : 100);
    mouse_flush();
    uint32_t loop_from = now_ms();
    if (p[0].revents) hci_read();
    if (p[1].revents) ctl_read();
    if (p[2].revents) call_voice();
    if (p[3].revents) bridge_accept();
    if (p[4].revents) bridge_in();
    call_tick();
    if (xm.state == X_OFF) batt_tick();   // one RFCOMM session at a time
    xm_tick(call.state != C_OFF && call.state != C_BATT);
    call_busy = call.state != C_OFF && !call.batt_only;
    cmd_pump();
    audio_tick();
    acl_pump();
    if ((int32_t)(now_ms() - idle_at) >= 0) {
      idle_at = now_ms() + 100;
      idle_tick();
      drain_tick();
      if (!called && !cmdq_n && !cmd_busy) {   // once the chip is set up: call the keyboard
        called = 1;
        kbd_retry_until = now_ms() + 600000; kbd_retry_at = now_ms();
      }
      keyboard_tick();
      if (dirty) state_write();
    }
    { uint32_t took = now_ms() - loop_from; if (took > busy_max) busy_max = took; }
    lat_report();
  }
  call_end(NULL);
  fm_pause();
  for (int i = 0; i < N_SESS; i++) { ls = &sess[i]; le_drop(); }   // and the connect left waiting for the mouse
  for (int i = 0; i < LINKS; i++) if (links[i].used && links[i].up) cmd_handle(0x0406, links[i].handle, 0x13);
  for (int t = 0; t < 30; t++) {
    struct pollfd p = { .fd = hci_fd, .events = POLLIN };
    if (poll(&p, 1, 20) > 0) hci_read();
    cmd_pump();
  }
  kbd_close();
  say("kbt stopped");
  return 0;
}
