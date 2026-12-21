// meshd: talks to a LoRa mesh node over the network for the Mesh app: a Meshtastic node (TCP 4403) or a MeshCore
// companion radio (TCP 5000). The Kindle has no LoRa radio; the node does the radio. Both wire formats are written
// here by hand from their field numbers and byte layouts (no code or .proto files of either project).
//
//   meshd DIR
//     DIR/account   "net meshtastic|meshcore", "host ADDRESS[:PORT]" or (MeshCore only) "ble ADDRESS TYPE"   (written by the app)
//                   Bluetooth LE goes through kbt (its ctl and state in /var/local/kbt, or MESHD_KBT) and its mesh.sock, which
//                   speaks the same frames as the TCP port does. The app answers the number the node shows with "pin 123456".
//     DIR/request   "send CHAT text" | "reload"                        (appended by the app, taken here)
//     DIR/active    exists while the app is open; meshd ends IDLE_S after it is gone
//     DIR/status    "rev N", "state setup|connecting|pin|on|failed", "why ...", "net ...", "node NAME", "max N", "link wifi|ble"
//     DIR/channels  "c<index>|name"
//     DIR/nodes     "key|name|short|type|heard|hops|snr|battery"   (key: what a direct chat is called, d<hex>)
//     DIR/msgs      "id|chat|from|state|time|text", oldest first; state: in, wait, sent, heard, delivered, failed
//     DIR/positions "key|lat|lon" (degrees) for each node that has told its position; "me|lat|lon" for your own node
//     DIR/fix       "when got lat lon alt": your own node's latest position report (see fix_write)
// Text in these files is in Palm's character set (Windows-1252), or UTF-8 while the app has switched the Unicode plug-in on
// (it writes DIR/utf8; then emoji and other scripts come through as they are). DIR/enc says which one the files hold.
// Messages are never logged.
#include <ctype.h>
#include "emo.h"
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define MAXNODES 200
#define MAXCHAN 40
#define MAXMSG 200
#define IDLE_S 600

enum { NET_NONE, NET_TASTIC, NET_CORE };
typedef struct { int used; char key[16], name[40], shrt[8]; uint8_t pub[6]; uint32_t num, heard; int type, hops, batt; float snr; int has_snr; int32_t lat, lon; int has_pos; } node_t;
typedef struct { int used, idx; char name[34]; } chan_t_;
typedef struct { uint32_t id, time, net_id, ack; int timeout; uint32_t sent_at; char chat[16], from[40], state[10], text[260]; } msg_t;

static node_t nodes[MAXNODES];
static chan_t_ chans[MAXCHAN];
static msg_t msgs[MAXMSG];
static int nmsg, net, sock = -1, dirty = 1, dirty_msgs, max_text = 200;
static uint32_t next_id = 1, rev, my_num;
static int32_t my_lat, my_lon;   // your own node's position, 1e-7 degrees (MeshCore: its own advert or GPS)
static int my_pos;
static char dir[200], host[128], port[8], state[16] = "setup", why[96], my_name[40], bleaddr[20], bleatype, kbtdir[160] = "/var/local/kbt";
static volatile sig_atomic_t stop, paused;   // paused: the app is in Set up, leave the node alone

static void say(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt); vprintf(fmt, ap); va_end(ap);
  putchar('\n'); fflush(stdout);
}
static uint32_t now_s(void) { return (uint32_t)time(NULL); }
static uint32_t mono_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000); }
static void set_state(const char *s, const char *w) {
  if (!strcmp(state, s) && !strcmp(why, w ? w : "")) return;   // nothing new: the app redraws on every change
  snprintf(state, sizeof(state), "%s", s);
  snprintf(why, sizeof(why), "%s", w ? w : "");
  dirty = 1;
  say("state %s %s", state, why);
}

// ---- text: the network speaks UTF-8, Palm OS Windows-1252; '|' and line ends never reach the files ----
static int u8mode;   // the files hold UTF-8: the Unicode plug-in is on in the app
// emoji the plug-in has a picture for live in the files as U+E000 + picture number (the Unicode plug-in's emoji pages)
static int emo_find(unsigned cp) {
  int lo = 0, hi = NEMO - 1;
  while (lo <= hi) { int mid = (lo + hi) / 2; if (emo_cp[mid] == cp) return emo_ix[mid]; if (emo_cp[mid] < cp) lo = mid + 1; else hi = mid - 1; }
  return -1;
}
static unsigned emo_back(unsigned cp) {   // a picture code point to the emoji it stands for; others stay
  if (cp >= 0xE000 && cp < 0xE000 + 1000) for (int i = 0; i < NEMO; i++) if (emo_ix[i] == cp - 0xE000) return emo_cp[i];
  return cp;
}
static void to_palm(char *out, int room, const uint8_t *in, int n) {
  int k = 0;
  if (u8mode) {   // UTF-8 stays UTF-8: bad bytes, line ends, '|' and joiners go; everything else is kept
    for (int i = 0; i < n && in[i] && k < room - 1;) {
      unsigned c = in[i], cp = c, more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0, got = 0;
      if (c >= 0x80 && !more) { i++; continue; }   // a stray continuation byte
      i++;
      if (more) {
        cp = c & (0x3f >> more);
        while (got < more && i < n && (in[i] & 0xc0) == 0x80) { cp = cp << 6 | (in[i++] & 0x3f); got++; }
        if (got < more || cp > 0x10ffff || (cp >= 0xd800 && cp < 0xe000)) continue;
      }
      if (cp == 0xfe0f || cp == 0x200d || cp == 0x200b || cp == 0xfeff) continue;
      if (cp < 32 || cp == '|' || cp == 0x7f) { out[k++] = ' '; continue; }
      { int ix = emo_find(cp); if (ix >= 0) cp = 0xE000 + ix; else if (cp >= 0xE000 && cp < 0xF900) cp = '?'; }   // pictures only from the table
      int len = cp < 0x80 ? 1 : cp < 0x800 ? 2 : cp < 0x10000 ? 3 : 4;
      if (k + len > room - 1) break;
      if (len == 1) out[k++] = (char)cp;
      else if (len == 2) { out[k++] = 0xc0 | cp >> 6; out[k++] = 0x80 | (cp & 0x3f); }
      else if (len == 3) { out[k++] = 0xe0 | cp >> 12; out[k++] = 0x80 | (cp >> 6 & 0x3f); out[k++] = 0x80 | (cp & 0x3f); }
      else { out[k++] = 0xf0 | cp >> 18; out[k++] = 0x80 | (cp >> 12 & 0x3f); out[k++] = 0x80 | (cp >> 6 & 0x3f); out[k++] = 0x80 | (cp & 0x3f); }
    }
    out[k] = 0;
    return;
  }
  for (int i = 0; i < n && in[i] && k < room - 1;) {
    unsigned c = in[i++], cp = c, more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
    if (c >= 0x80) {
      cp = c & (0x3f >> more);
      for (unsigned m = 0; m < more && i < n && (in[i] & 0xc0) == 0x80; m++) cp = cp << 6 | (in[i++] & 0x3f);
      if (!more) cp = '?';
    }
    if (cp == 0x20ac) cp = 0x80;
    else if (cp == 0x2019 || cp == 0x2018) cp = '\'';
    else if (cp == 0x201c || cp == 0x201d || cp == 0x201e) cp = '"';
    else if (cp == 0x2013 || cp == 0x2014) cp = '-';
    else if (cp == 0xfe0f || cp == 0x200d) continue;
    else if (cp > 0xff || (cp >= 0x80 && cp < 0xa0)) cp = '?';
    out[k++] = cp < 32 || cp == '|' ? ' ' : (char)cp;
  }
  out[k] = 0;
}
static int to_utf8(uint8_t *out, int room, const char *in) {
  int k = 0;
  if (u8mode) {   // already UTF-8; the picture code points go back to the emoji they stand for
    while (*in && k < room - 5) {
      unsigned c = (uint8_t)*in;
      if (c == 0xee && (uint8_t)in[1] >= 0x80 && (uint8_t)in[1] < 0xc0 && (uint8_t)in[2] >= 0x80 && (uint8_t)in[2] < 0xc0) {
        unsigned cp = emo_back(0xE000 + (((uint8_t)in[1] & 0x3f) << 6 | ((uint8_t)in[2] & 0x3f)));
        in += 3;
        if (cp >= 0x10000) { out[k++] = 0xf0 | cp >> 18; out[k++] = 0x80 | (cp >> 12 & 0x3f); out[k++] = 0x80 | (cp >> 6 & 0x3f); out[k++] = 0x80 | (cp & 0x3f); }
        else { out[k++] = 0xe0 | cp >> 12; out[k++] = 0x80 | (cp >> 6 & 0x3f); out[k++] = 0x80 | (cp & 0x3f); }
      } else { out[k++] = *in++; }
    }
    return k;
  }
  for (; *in && k < room - 3; in++) {
    unsigned c = (uint8_t)*in;
    if (c < 0x80) out[k++] = c;
    else if (c == 0x80) { out[k++] = 0xe2; out[k++] = 0x82; out[k++] = 0xac; }
    else { out[k++] = 0xc0 | c >> 6; out[k++] = 0x80 | (c & 0x3f); }
  }
  return k;
}

// a text kept in one encoding, in the other (the app switched the plug-in on or off)
static void recode(char *s, int room, int from_u8) {
  char tmp[600];
  if (from_u8) { int was = u8mode; u8mode = 0; to_palm(tmp, sizeof(tmp), (const uint8_t *)s, strlen(s)); u8mode = was; }
  else { int was = u8mode; u8mode = 0; int n = to_utf8((uint8_t *)tmp, sizeof(tmp), s); u8mode = was; tmp[n] = 0; }
  snprintf(s, room, "%s", tmp);
}
// ---- the files ----
static FILE *open_new(const char *name, char *path, char *tmp) {
  snprintf(path, 256, "%s/%s", dir, name);
  snprintf(tmp, 260, "%s.new", path);
  int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
  return fd < 0 ? NULL : fdopen(fd, "w");
}
// a position in 1e-7 degrees; 0/0 is "none"
static void pos_set(int32_t *lat, int32_t *lon, int *has, int32_t la, int32_t lo) {
  int h = la || lo;
  if (h == *has && (!h || (la == *lat && lo == *lon))) return;
  *lat = la; *lon = lo; *has = h;
  dirty = 1;
}
static void deg(char *out, int32_t v) { snprintf(out, 16, "%s%d.%05d", v < 0 ? "-" : "", abs(v / 10000000), abs(v % 10000000) / 100); }
// DIR/fix "WHEN GOT LAT LON ALT": your own node's position, written anew each time the node reports one (also the same one
// again). WHEN: the fix's own time when the node gives it (Meshtastic), else GOT; GOT: when meshd got it (both unix UTC);
// LAT LON in degrees, ALT whole metres or "-". Offgrid's track recording reads it (pumpkinos-kindle/offgrid.sh). Never logged.
static void fix_write(uint32_t when, int32_t la, int32_t lo, int has_alt, int32_t alt) {
  char p[256], t[260], al[16];
  FILE *f;
  if (!la && !lo) return;
  snprintf(p, sizeof(p), "%s/fix", dir);
  snprintf(t, sizeof(t), "%s.new", p);
  if (has_alt) snprintf(al, sizeof(al), "%d", (int)alt); else snprintf(al, sizeof(al), "-");
  if (!(f = fopen(t, "w"))) return;
  fprintf(f, "%u %u %s%d.%06d %s%d.%06d %s\n", when, now_s(), la < 0 ? "-" : "", abs(la / 10000000), abs(la % 10000000) / 10,
          lo < 0 ? "-" : "", abs(lo / 10000000), abs(lo % 10000000) / 10, al);
  fclose(f); rename(t, p);
}
static void files_write(void) {
  char path[256], tmp[260];
  FILE *f;
  if (dirty_msgs && (f = open_new("msgs", path, tmp))) {
    for (int i = 0; i < nmsg; i++) fprintf(f, "%u|%s|%s|%s|%u|%s\n", msgs[i].id, msgs[i].chat, msgs[i].from, msgs[i].state, msgs[i].time, msgs[i].text);
    fclose(f); rename(tmp, path);
    dirty_msgs = 0; dirty = 1;
  }
  if (!dirty) return;
  if ((f = open_new("enc", path, tmp))) { fprintf(f, "%s\n", u8mode ? "utf8" : "1252"); fclose(f); rename(tmp, path); }
  if ((f = open_new("channels", path, tmp))) {
    for (int i = 0; i < MAXCHAN; i++) if (chans[i].used) fprintf(f, "c%d|%s\n", chans[i].idx, chans[i].name);
    fclose(f); rename(tmp, path);
  }
  if ((f = open_new("nodes", path, tmp))) {
    for (int i = 0; i < MAXNODES; i++) {
      node_t *n = &nodes[i];
      if (!n->used || (net == NET_TASTIC && n->num == my_num)) continue;
      char snr[12] = "", hops[8] = "", batt[8] = "";
      if (n->has_snr) snprintf(snr, sizeof(snr), "%.0f", n->snr);
      if (n->hops >= 0) snprintf(hops, sizeof(hops), "%d", n->hops);
      if (n->batt >= 0) snprintf(batt, sizeof(batt), "%d", n->batt);
      fprintf(f, "%s|%s|%s|%d|%u|%s|%s|%s\n", n->key, n->name, n->shrt, n->type, n->heard, hops, snr, batt);
    }
    fclose(f); rename(tmp, path);
  }
  if ((f = open_new("positions", path, tmp))) {
    char a[16], b[16];
    int32_t mla = my_lat, mlo = my_lon;
    int mh = my_pos;
    for (int i = 0; net == NET_TASTIC && my_num && i < MAXNODES; i++)   // Meshtastic: your node is one of the nodes
      if (nodes[i].used && nodes[i].num == my_num) { mla = nodes[i].lat; mlo = nodes[i].lon; mh = nodes[i].has_pos; }
    if (mh) { deg(a, mla); deg(b, mlo); fprintf(f, "me|%s|%s\n", a, b); }
    for (int i = 0; i < MAXNODES; i++) {
      node_t *n = &nodes[i];
      if (!n->used || !n->has_pos || (net == NET_TASTIC && n->num == my_num)) continue;
      deg(a, n->lat); deg(b, n->lon);
      fprintf(f, "%s|%s|%s\n", n->key, a, b);
    }
    fclose(f); rename(tmp, path);
  }
  if ((f = open_new("status", path, tmp))) {
    fprintf(f, "rev %u\nstate %s\nwhy %s\nnet %s\nnode %s\nmax %d\nlink %s\n", ++rev, state, why,
            net == NET_TASTIC ? "meshtastic" : net == NET_CORE ? "meshcore" : "", my_name, max_text, bleaddr[0] ? "ble" : "wifi");
    fclose(f); rename(tmp, path);
  }
  dirty = 0;
}
// New messages while the app is closed (stay connected in the background): DIR/unread holds how many, and DIR/ping appears when
// DIR/sound is there, for mesh.sh to play a sound. The app being open clears the count. No text is ever put in either.
static int loaded, unread;
static void note_new(void) {
  char p[256], t[260];
  FILE *f;
  unread++;
  snprintf(p, sizeof(p), "%s/unread", dir);
  snprintf(t, sizeof(t), "%s.new", p);
  if ((f = fopen(t, "w"))) { fprintf(f, "%d\n", unread); fclose(f); rename(t, p); }
  snprintf(p, sizeof(p), "%s/sound", dir);
  if (!access(p, F_OK)) { snprintf(p, sizeof(p), "%s/ping", dir); if ((f = fopen(p, "w"))) fclose(f); }
}
static msg_t *msg_add(const char *chat, const char *from, const char *st, uint32_t when, const char *text) {
  if (nmsg == MAXMSG) { memmove(msgs, msgs + 1, (MAXMSG - 1) * sizeof(msg_t)); nmsg--; }
  msg_t *m = &msgs[nmsg++];
  memset(m, 0, sizeof(*m));
  m->id = next_id++;
  m->time = when;
  snprintf(m->chat, sizeof(m->chat), "%s", chat);
  snprintf(m->from, sizeof(m->from), "%s", from);
  snprintf(m->state, sizeof(m->state), "%s", st);
  snprintf(m->text, sizeof(m->text), "%s", text);
  dirty_msgs = 1;
  if (loaded && !strcmp(st, "in")) { char a[256]; snprintf(a, sizeof(a), "%s/active", dir); if (access(a, F_OK)) note_new(); }
  return m;
}
static void recode_all(int from_u8) {
  for (int i = 0; i < nmsg; i++) { recode(msgs[i].text, sizeof(msgs[i].text), from_u8); recode(msgs[i].from, sizeof(msgs[i].from), from_u8); }
  for (int i = 0; i < MAXCHAN; i++) if (chans[i].used) recode(chans[i].name, sizeof(chans[i].name), from_u8);
  for (int i = 0; i < MAXNODES; i++) if (nodes[i].used) { recode(nodes[i].name, sizeof(nodes[i].name), from_u8); recode(nodes[i].shrt, sizeof(nodes[i].shrt), from_u8); }
  recode(my_name, sizeof(my_name), from_u8);
}
static void check_mode(void) {   // the app writes DIR/utf8 while the Unicode plug-in is on
  char p[256];
  snprintf(p, sizeof(p), "%s/utf8", dir);
  int want = !access(p, F_OK);
  if (want == u8mode) return;
  recode_all(u8mode);
  u8mode = want; dirty = 1; dirty_msgs = 1;
}
static void msg_state(msg_t *m, const char *st) { if (strcmp(m->state, st)) { snprintf(m->state, sizeof(m->state), "%s", st); dirty_msgs = 1; } }
static void msgs_load(void) {
  char path[256], line[420];
  snprintf(path, sizeof(path), "%s/msgs", dir);
  FILE *f = fopen(path, "r");
  if (!f) return;
  while (fgets(line, sizeof(line), f)) {
    char *part[6], *s = line;
    line[strcspn(line, "\n")] = 0;
    int k = 0;
    for (; k < 5; k++) { part[k] = s; if (!(s = strchr(s, '|'))) break; *s++ = 0; }
    if (k < 5) continue;
    part[5] = s;
    uint32_t id = strtoul(part[0], NULL, 10);
    msg_t *m = msg_add(part[1], part[2], !strcmp(part[3], "wait") ? "failed" : part[3], strtoul(part[4], NULL, 10), part[5]);
    m->id = id;
    if (id >= next_id) next_id = id + 1;
  }
  fclose(f);
}

static node_t *node_by_key(const char *key) {
  for (int i = 0; i < MAXNODES; i++) if (nodes[i].used && !strcmp(nodes[i].key, key)) return &nodes[i];
  return NULL;
}
static node_t *node_get(const char *key) {   // the one with this key, a new one, or the one not heard longest
  node_t *n = node_by_key(key), *old = &nodes[0];
  if (n) return n;
  for (int i = 0; i < MAXNODES; i++) {
    if (!nodes[i].used) { old = &nodes[i]; break; }
    if (nodes[i].heard < old->heard) old = &nodes[i];
  }
  memset(old, 0, sizeof(*old));
  old->used = 1; old->hops = old->batt = -1;
  snprintf(old->key, sizeof(old->key), "%s", key);
  return old;
}
static void chan_set(int idx, const char *name) {
  int at = -1;
  for (int i = 0; i < MAXCHAN; i++) if (chans[i].used && chans[i].idx == idx) at = i;
  if (!name) { if (at >= 0) { chans[at].used = 0; dirty = 1; } return; }
  for (int i = 0; at < 0 && i < MAXCHAN; i++) if (!chans[i].used) at = i;
  if (at < 0) return;
  chans[at].used = 1; chans[at].idx = idx;
  snprintf(chans[at].name, sizeof(chans[at].name), "%s", name);
  dirty = 1;
}

static int sock_write(const uint8_t *p, int n) {
  while (n > 0) {
    int w = send(sock, p, n, MSG_NOSIGNAL);
    if (w > 0) { p += w; n -= w; continue; }
    if (w < 0 && errno == EINTR) continue;
    if (w < 0 && errno == EAGAIN) { struct pollfd q = { .fd = sock, .events = POLLOUT }; if (poll(&q, 1, 3000) > 0) continue; }
    return -1;
  }
  return 0;
}

static uint32_t retry_at;
static int retry_s = 5;
static void drop(const char *reason);

#include "tastic.h"
#include "core.h"

// ---- the connection ----
static void drop(const char *reason) {
  if (sock >= 0) close(sock);
  sock = -1;
  for (int i = 0; i < nmsg; i++) if (!strcmp(msgs[i].state, "wait")) msg_state(&msgs[i], "failed");
  set_state("failed", reason);
  retry_at = mono_ms() + retry_s * 1000;
  retry_s = retry_s < 60 ? retry_s * 2 : 60;   // one client at a time: don't fight over the node
}
static void account_load(void) {
  char path[256], line[200], h[128] = "", nw[16] = "", b[20] = "";
  int bt = 1;
  snprintf(path, sizeof(path), "%s/account", dir);
  FILE *f = fopen(path, "r");
  if (f) {
    while (fgets(line, sizeof(line), f)) { sscanf(line, "net %15s", nw); sscanf(line, "host %127s", h); sscanf(line, "ble %19s %d", b, &bt); }
    fclose(f);
  }
  int n = !strcmp(nw, "meshtastic") ? NET_TASTIC : !strcmp(nw, "meshcore") ? NET_CORE : NET_NONE;
  if (n != net) { memset(nodes, 0, sizeof(nodes)); memset(chans, 0, sizeof(chans)); my_name[0] = 0; my_num = 0; my_pos = 0; }
  net = n;
  snprintf(bleaddr, sizeof(bleaddr), "%s", n == NET_CORE ? b : "");
  bleatype = bt == 0 ? 0 : 1;   // 0 public, 1 random: what the scan saw
  if (bleaddr[0]) snprintf(h, sizeof(h), "%s", "ble");
  char *colon = strrchr(h, ':');
  if (colon) *colon++ = 0;
  snprintf(host, sizeof(host), "%s", h);
  snprintf(port, sizeof(port), "%.7s", colon ? colon : net == NET_CORE ? "5000" : "4403");
}
// ---- Bluetooth LE through kbt
static int ble_ctl(const char *line) {
  char path[240], buf[80];
  snprintf(path, sizeof(path), "%s/ctl", kbtdir);
  int fd = open(path, O_WRONLY | O_NONBLOCK);
  if (fd < 0) return -1;
  snprintf(buf, sizeof(buf), "%s\n", line);
  int ok = write(fd, buf, strlen(buf)) == (ssize_t)strlen(buf);
  close(fd);
  return ok ? 0 : -1;
}
static void ble_state(char *st, char *addr, char *w) {   // the "lec|state|address|why" line in kbt's state
  char path[240], line[160];
  st[0] = addr[0] = w[0] = 0;
  snprintf(path, sizeof(path), "%s/state", kbtdir);
  FILE *f = fopen(path, "r");
  if (!f) return;
  while (fgets(line, sizeof(line), f)) if (!strncmp(line, "lec|", 4)) {
    char *p = line + 4, *q;
    line[strcspn(line, "\r\n")] = 0;
    if ((q = strchr(p, '|'))) { *q++ = 0; snprintf(st, 16, "%s", p); p = q; }
    if ((q = strchr(p, '|'))) { *q++ = 0; snprintf(addr, 20, "%s", p); snprintf(w, 64, "%s", q); }
  }
  fclose(f);
}
static void ble_dial(void) {
  static int reported;
  char st[16], a[20], w[64];
  ble_state(st, a, w);
  int mine = !strcmp(a, bleaddr);
  if (mine && !strcmp(st, "ready")) {
    struct sockaddr_un u = { .sun_family = AF_UNIX };
    snprintf(u.sun_path, sizeof(u.sun_path), "%s/mesh.sock", kbtdir);
    sock = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sock >= 0 && !connect(sock, (struct sockaddr *)&u, sizeof(u))) { fcntl(sock, F_SETFL, O_NONBLOCK); reported = 0; if (net == NET_TASTIC) tastic_start(); else core_start(); return; }
    drop("Bluetooth does not hand over the node"); return;
  }
  if (mine && !strcmp(st, "pin")) { if (strcmp(state, "pin")) { set_state("pin", ""); files_write(); } retry_at = mono_ms() + 1000; return; }
  if (mine && (!strcmp(st, "connecting") || !strcmp(st, "pairing") || !strcmp(st, "finding"))) { if (strcmp(state, "connecting")) { set_state("connecting", ""); files_write(); } retry_at = mono_ms() + 1000; return; }
  if (mine && !strcmp(st, "failed") && !reported) { reported = 1; drop(w[0] ? w : "Bluetooth connection failed"); return; }
  reported = 0;
  char line[48];
  snprintf(line, sizeof(line), "leconnect %s %d", bleaddr, bleatype);
  if (ble_ctl(line)) { drop("Bluetooth is off"); return; }
  set_state("connecting", ""); files_write();
  retry_at = mono_ms() + 1500;
}
static void dial(void) {
  if (bleaddr[0]) { ble_dial(); return; }
  struct addrinfo hint = { .ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM }, *res = NULL;
  set_state("connecting", "");
  files_write();
  if (getaddrinfo(host, port, &hint, &res) || !res) { drop("that address was not found"); return; }
  sock = socket(res->ai_family, res->ai_socktype, 0);
  if (sock >= 0) fcntl(sock, F_SETFL, O_NONBLOCK);
  int ok = sock >= 0 && (!connect(sock, res->ai_addr, res->ai_addrlen) || errno == EINPROGRESS);
  freeaddrinfo(res);
  if (ok) {
    struct pollfd p = { .fd = sock, .events = POLLOUT };
    int err = 0; socklen_t len = sizeof(err);
    ok = poll(&p, 1, 6000) == 1 && !getsockopt(sock, SOL_SOCKET, SO_ERROR, &err, &len) && !err;
  }
  if (!ok) { drop("the node does not answer there"); return; }
  if (net == NET_TASTIC) tastic_start(); else core_start();
}

static void requests(void) {
  char path[256], run[260], line[600];
  snprintf(path, sizeof(path), "%s/request", dir);
  snprintf(run, sizeof(run), "%s.run", path);
  if (rename(path, run)) return;
  FILE *f = fopen(run, "r");
  if (!f) return;
  while (fgets(line, sizeof(line), f)) {
    line[strcspn(line, "\r\n")] = 0;
    if (!strcmp(line, "idle")) {
      if (bleaddr[0]) ble_ctl("ledisconnect");
      if (sock >= 0) close(sock);
      sock = -1; paused = 1;
      set_state("setup", ""); dirty = 1;
    } else if (!strcmp(line, "reload")) {
      paused = 0;
      if (bleaddr[0]) ble_ctl("ledisconnect");   // the node we had, or a pairing that was cancelled
      if (sock >= 0) close(sock);
      sock = -1; retry_s = 5; retry_at = mono_ms();
      account_load();
      if (!net || !host[0]) set_state("setup", "");
    } else if (!strncmp(line, "sense ", 6)) {   // the Sensors page is open (on) or gone (off): ask the node about itself
      if (net == NET_CORE) core_sense(!strcmp(line + 6, "on"));
    } else if (!strncmp(line, "gps ", 4)) {    // switch the node's own GPS
      if (net == NET_CORE && sock >= 0) core_gps(!strcmp(line + 4, "on"));
    } else if (!strncmp(line, "clear ", 6)) {   // "clear all" or "clear CHAT": forget the messages kept here
      int keep = 0;
      for (int i = 0; i < nmsg; i++) if (strcmp(line + 6, "all") && strcmp(msgs[i].chat, line + 6)) msgs[keep++] = msgs[i];
      nmsg = keep; dirty_msgs = 1; dirty = 1;
    } else if (!strncmp(line, "pin ", 4) && bleaddr[0]) {
      char c[24]; snprintf(c, sizeof(c), "lepass %.6s", line + 4); ble_ctl(c);
    } else if (!strcmp(line, "forget") && bleaddr[0]) {
      char c[48]; snprintf(c, sizeof(c), "leforget %s", bleaddr); ble_ctl(c);
    } else if (!strncmp(line, "send ", 5)) {
      char *chat = line + 5, *text = strchr(chat, ' ');
      if (!text) continue;
      *text++ = 0;
      if (!*text) continue;
      msg_t *m = msg_add(chat, "", "wait", now_s(), text);
      if (sock < 0 || strcmp(state, "on")) msg_state(m, "failed");
      else if (net == NET_TASTIC) tastic_send(m);
      else core_send(m);
    }
  }
  fclose(f);
  unlink(run);
}

static void on_term(int s) { (void)s; stop = 1; }

int main(int argc, char **argv) {
  if (argc < 2) { fprintf(stderr, "usage: meshd DIR\n"); return 2; }
  snprintf(dir, sizeof(dir), "%s", argv[1]);
  signal(SIGTERM, on_term);
  signal(SIGINT, on_term);
  signal(SIGPIPE, SIG_IGN);
  if (getenv("MESHD_KBT")) snprintf(kbtdir, sizeof(kbtdir), "%s", getenv("MESHD_KBT"));
  { char p[256], l[16] = ""; FILE *e; snprintf(p, sizeof(p), "%s/enc", dir); if ((e = fopen(p, "r"))) { if (fgets(l, sizeof(l), e)) u8mode = !strncmp(l, "utf8", 4); fclose(e); } }   // what the files hold now
  msgs_load();
  loaded = 1;
  { char p[256]; snprintf(p, sizeof(p), "%s/unread", dir); remove(p); }   // a count from before is old
  check_mode();   // and what the app wants
  account_load();
  if (!net || !host[0]) set_state("setup", ""); else retry_at = mono_ms();
  uint32_t seen = mono_ms();
  char active[256];
  snprintf(active, sizeof(active), "%s/active", dir);
  while (!stop) {
    struct pollfd p = { .fd = sock, .events = POLLIN };
    poll(&p, 1, 300);
    if (sock >= 0 && p.revents) {
      uint8_t buf[2048];
      int n = recv(sock, buf, sizeof(buf), 0);
      if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) drop("the node closed the connection");
      else if (n > 0) { if (net == NET_TASTIC) tastic_bytes(buf, n); else core_bytes(buf, n); }
    }
    if (sock >= 0) { if (net == NET_TASTIC) tastic_tick(); else core_tick(); }
    else if (net && host[0] && !paused && (int32_t)(mono_ms() - retry_at) >= 0) dial();
    check_mode();
    requests();
    files_write();
    if (!access(active, F_OK)) {
      seen = mono_ms();
      if (unread) { char p[256]; snprintf(p, sizeof(p), "%s/unread", dir); remove(p); unread = 0; }   // the app is open: they are read
    } else {
      char keep[256], use[256]; snprintf(keep, sizeof(keep), "%s/keep", dir);   // DIR/keep: stay connected with the app closed
      snprintf(use, sizeof(use), "%s/use", dir);   // DIR/use: the Offgrid app is open and wants the position
      if (!access(keep, F_OK) || !access(use, F_OK)) seen = mono_ms();
      else if (mono_ms() - seen > (getenv("MESHD_IDLE") ? (uint32_t)atoi(getenv("MESHD_IDLE")) : IDLE_S) * 1000) break;
    }
  }
  if (bleaddr[0]) ble_ctl("ledisconnect");
  if (sock >= 0 && net == NET_TASTIC) tastic_stop();
  if (sock >= 0) close(sock);
  set_state(net && host[0] ? "off" : "setup", "");
  files_write();
  return 0;
}
