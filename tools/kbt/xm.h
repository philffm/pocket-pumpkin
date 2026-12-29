// Xiaomi and Redmi earbuds: the battery of each bud and the case. Their own channel is RFCOMM on the service 0xFD2D,
// opened by us, read once and closed again (again every five minutes). Frames: FE DC BA, flags, opcode, length, data,
// EF. The layout and the sign-in are those documented by github.com/creeperkafasi/redmi-buds-linux (MIT), the battery
// question as in github.com/muirbil/Komimi (MIT). Nothing is written to the buds' settings.
// The same code asks other headsets and speakers over Google Fast Pair's Message Stream (RFCOMM, service
// df21fe2c-2515-4fdb-8886-f12c4d67927c), when hands-free told no battery: after opening, the device sends
// group, code, length (2 bytes), data by itself; group 3 code 3 is the battery, 1 or 3 values (left, right, case),
// bit 7 charging, 127 unknown. developers.google.com/nearby/fast-pair/specifications/extensions/messagestream
// Included once, by kbt.c, after hfp.h (it uses rfc_fcs and bat_set).
#include "xiaomi_auth.h"

enum { X_OFF, X_SDP, X_MUX, X_PN, X_DLC, X_AUTH, X_AUTH2, X_BATT, X_FP };
static struct {
  int state, dlci, given, long_uuid, sn, app, fails, n, fp;   // fp: this session is Fast Pair, not the buds' own
  link_t *l;
  uint32_t until, next;
  uint8_t challenge[16], in[600];
  int level[3], charge[3];   // left, right, case; -1: not told
  uint8_t have[6];           // whose battery this is
  int known;
} xm;

static int xm_is_buds(const char *name) { return strstr(name, "REDMI Buds") || strstr(name, "Redmi Buds") || strstr(name, "Xiaomi Buds"); }
static chan_t *xm_chan(uint16_t psm) {
  for (int i = 0; i < 20; i++) if (chans[i].used && chans[i].l == xm.l && chans[i].psm == psm && chans[i].use) return &chans[i];
  return NULL;
}
static void xm_connect(uint16_t psm) {
  chan_t *c = chan_new(xm.l, psm, 0);
  if (!c) return;
  c->use = 1;
  send_conn_req(c);
}
static void xm_drop(chan_t *c) {
  uint8_t bye[4];
  if (c->state == 4) { put16(bye, c->dcid); put16(bye + 2, c->scid); sig(c->l, 6, next_id++, bye, 4); }
  c->used = 0;
}
static void xm_rfc(int dlci, uint8_t control, int credits, const void *data, int n) {
  chan_t *c = xm_chan(PSM_RFCOMM);
  uint8_t p[136];
  int k = 3;
  if (!c || n > 127) return;
  p[0] = dlci << 2 | 3; p[1] = control; p[2] = n << 1 | 1;
  if (control == 0xff) p[k++] = credits;
  if (n) { memcpy(p + k, data, n); k += n; }
  p[k] = rfc_fcs(p, (control & 0xef) == 0xef ? 2 : 3);
  l2_send(xm.l, c->dcid, p, k + 1);
}
static void xm_close(void) {   // everything but what was read
  chan_t *c;
  if (xm.state == X_OFF) return;
  if ((c = xm_chan(PSM_RFCOMM))) { if (c->state == 4 && xm.state >= X_PN) { xm_rfc(xm.dlci, 0x53, 0, NULL, 0); xm_rfc(0, 0x53, 0, NULL, 0); } xm_drop(c); }
  if ((c = xm_chan(PSM_SDP))) xm_drop(c);
  xm.state = X_OFF;
}
static void xm_end(const char *why) {
  if (why) { say("%s: %s", xm.fp ? "fast pair" : "buds", why); xm.fails++; }
  xm_close();
  xm.next = now_ms() + (xm.fails > 2 ? 3600000 : xm.fails ? 60000 : 300000);
}
static void xm_frame(int flags, int opcode, const uint8_t *d, int n) {
  uint8_t p[64] = { 0xfe, 0xdc, 0xba, flags, opcode, 0, n };
  memcpy(p + 7, d, n);
  p[7 + n] = 0xef;
  xm_rfc(xm.dlci, 0xef, 0, p, n + 8);
}
static void xm_ask_battery(void) {
  uint8_t d[5] = { ++xm.sn, 0xff, 0xff, 0xff, 0xff };
  xm.state = X_BATT; xm.until = now_ms() + 3000;
  xm_frame(0xc0 | xm.app, 0x02, d, 5);
}
static void xm_sign_in(void) {
  uint8_t d[18] = { ++xm.sn, 1 };
  FILE *r = fopen("/dev/urandom", "r");
  if (!r || fread(xm.challenge, 1, 16, r) != 16) for (int i = 0; i < 16; i++) xm.challenge[i] = rand() >> 7;
  if (r) fclose(r);
  memcpy(d + 2, xm.challenge, 16);
  xm.state = X_AUTH; xm.until = now_ms() + 2000;
  xm_frame(0xc1, 0x50, d, 18);
}
// one whole frame from the buds; what is logged: opcodes, status and attribute types, never addresses
static void xm_got(int flags, int opcode, const uint8_t *d, int n) {
  if (flags & 0x80) {   // they ask
    say("buds: they sent %02x", opcode);
    if (opcode == 0x50 && n >= 18) {
      uint8_t a[19] = { 0, d[0], 1 };
      xm_auth(d + 2, a + 3);
      xm_frame(flags & 7, 0x50, a, 19);
    } else if (opcode == 0x51 && n >= 1) {
      uint8_t a[2] = { 0, d[0] };
      xm_frame(flags & 7, 0x51, a, 2);
    }
    return;
  }
  say("buds: answer to %02x, status %d", opcode, n ? d[0] : -1);
  if (opcode == 0x50 && xm.state == X_AUTH) {
    uint8_t want[16], ok[3] = { ++xm.sn, 1, 0 };
    xm_auth(xm.challenge, want);
    say("buds: their sign-in %s", n >= 19 && !d[0] && !memcmp(d + 3, want, 16) ? "matches ours" : "does not match ours");
    xm.state = X_AUTH2; xm.until = now_ms() + 2000;
    xm_frame(0xc1, 0x51, ok, 3);
  } else if (opcode == 0x51 && xm.state == X_AUTH2) xm_ask_battery();
  else if (opcode == 0x02 && xm.state == X_BATT) {
    if (n && d[0] && !xm.app) { xm.app = 4; xm_ask_battery(); return; }
    int told = 0;
    for (int i = 2; n && !d[0] && i + 2 <= n && d[i]; i += 1 + d[i]) {
      int len = d[i], type = d[i + 1];
      if (i + 1 + len > n) break;
      if (type == 7 && len >= 4) {
        for (int k = 0; k < 3; k++) {
          int v = d[i + 2 + k];
          xm.level[k] = v == 0xff || (v & 0x7f) > 100 ? -1 : v & 0x7f;
          xm.charge[k] = v != 0xff && (v & 0x80) != 0;
        }
        told = 1;
        say("buds: battery %d %d %d", xm.level[0], xm.level[1], xm.level[2]);
      } else say("buds: attribute %d, %d bytes", type, len - 1);
    }
    if (!told) { xm_end("no battery in the answer"); return; }
    xm.known = 1; xm.fails = 0; dirty = 1;
    memcpy(xm.have, xm.l->addr, 6);
    xm_end(NULL);
  }
}
static void xm_stream(const uint8_t *d, int n) {   // a frame may come in pieces, or several at once
  if (xm.n + n > (int)sizeof(xm.in)) xm.n = 0;
  if (n > (int)sizeof(xm.in)) return;
  memcpy(xm.in + xm.n, d, n);
  xm.n += n;
  int at = 0;
  while (xm.state != X_OFF && xm.n - at >= 8) {
    const uint8_t *p = xm.in + at;
    if (p[0] != 0xfe || p[1] != 0xdc || p[2] != 0xba) { at++; continue; }
    int len = p[5] << 8 | p[6];
    if (len > (int)sizeof(xm.in) - 8) { at++; continue; }
    if (xm.n - at < len + 8) break;
    if (p[7 + len] == 0xef) { at += len + 8; xm_got(p[3], p[4], p + 7, len); } else at++;
  }
  memmove(xm.in, xm.in + at, xm.n - at);
  xm.n -= at;
}
static void fp_stream(const uint8_t *d, int n) {   // Fast Pair messages, whole, split or several at once
  if (xm.n + n > (int)sizeof(xm.in)) { xm.n = 0; if (n > (int)sizeof(xm.in)) return; }
  memcpy(xm.in + xm.n, d, n);
  xm.n += n;
  int at = 0;
  while (xm.state == X_FP && xm.n - at >= 4) {
    const uint8_t *p = xm.in + at;
    int len = p[2] << 8 | p[3], level = -1;
    if (len > (int)sizeof(xm.in) - 4) { at = xm.n; break; }   // nothing we know is this long
    if (xm.n - at < len + 4) break;
    at += len + 4;
    if (p[0] != 3 || p[1] != 3) { say("fast pair: message %d/%d, %d bytes", p[0], p[1], len); continue; }
    for (int k = 0; k < len && k < (len >= 3 ? 2 : 1); k++) {   // the headset, or the lower of the two buds; never the case
      int v = p[4 + k] & 0x7f;
      if (v <= 100 && (level < 0 || v < level)) level = v;
    }
    if (level < 0) { say("fast pair: battery unknown"); continue; }
    bat_set(xm.l->addr, level);
    xm.fails = 0;
    xm_end(NULL);
  }
  memmove(xm.in, xm.in + at, xm.n - at);
  xm.n -= at;
}
static void xm_rfc_data(const uint8_t *d, int n) {
  if (n < 4) return;
  int dlci = d[0] >> 2, control = d[1], len = d[2] >> 1, k = 3;
  if (!(d[2] & 1)) { len |= d[3] << 7; k = 4; }
  if (control == 0x73) {   // open, as we asked
    if (dlci == 0 && xm.state == X_MUX) {
      uint8_t pn[10] = { 0x83, 8 << 1 | 1, xm.dlci, 0xf0, 0, 0, 127, 0, 0, 7 };
      xm.state = X_PN; xm_rfc(0, 0xef, 0, pn, 10);
    } else if (dlci == xm.dlci && xm.state == X_DLC) {
      uint8_t msc[4] = { 0xe3, 2 << 1 | 1, xm.dlci << 2 | 3, 0x8d };
      xm_rfc(0, 0xef, 0, msc, 4);
      if (xm.fp) { xm_rfc(xm.dlci, 0xff, 24, NULL, 0); xm.state = X_FP; xm.until = now_ms() + 8000; }
      else xm_sign_in();
    }
    return;
  }
  if (control == 0x1f || control == 0x0f) { if (dlci == xm.dlci || !dlci) xm_end("they refused the channel"); return; }
  if ((control & 0xef) != 0xef) return;
  if (control & 0x10) k++;   // credits for us: we send less than we were given at the start
  if (k + len > n) return;
  const uint8_t *p = d + k;
  if (!dlci) {
    if (len < 2) return;
    int type = p[0], m = p[1] >> 1;
    if (m + 2 > len) return;
    if (type == 0x81 && xm.state == X_PN) { xm.state = X_DLC; xm_rfc(xm.dlci, 0x3f, 0, NULL, 0); }
    else if (type == 0xe3 && m >= 2 && m <= 3) { uint8_t r[5] = { 0xe1, m << 1 | 1 }; memcpy(r + 2, p + 2, m); xm_rfc(0, 0xef, 0, r, m + 2); }
    return;
  }
  if (dlci != xm.dlci || !len) return;
  if (++xm.given >= 3) { xm_rfc(xm.dlci, 0xff, xm.given, NULL, 0); xm.given = 0; }
  if (xm.fp) fp_stream(p, len); else xm_stream(p, len);
}
static void xm_sdp_ask(chan_t *c) {   // where does service 0xFD2D listen? asked short first, then as the whole UUID
  static const uint8_t brief[] = { 0x06, 0x00, 0x02, 0x00, 0x0d, 0x35, 0x03, 0x19, 0xfd, 0x2d, 0x03, 0xf0, 0x35, 0x03, 0x09, 0x00, 0x04, 0x00 };
  static const uint8_t whole[] = { 0x06, 0x00, 0x03, 0x00, 0x1b, 0x35, 0x11, 0x1c, 0x00, 0x00, 0xfd, 0x2d, 0x00, 0x00, 0x10, 0x00,
    0x80, 0x00, 0x00, 0x80, 0x5f, 0x9b, 0x34, 0xfb, 0x03, 0xf0, 0x35, 0x03, 0x09, 0x00, 0x04, 0x00 };
  static const uint8_t pair[] = { 0x06, 0x00, 0x04, 0x00, 0x1b, 0x35, 0x11, 0x1c, 0xdf, 0x21, 0xfe, 0x2c, 0x25, 0x15, 0x4f, 0xdb,
    0x88, 0x86, 0xf1, 0x2c, 0x4d, 0x67, 0x92, 0x7c, 0x03, 0xf0, 0x35, 0x03, 0x09, 0x00, 0x04, 0x00 };
  if (xm.fp) l2_send(c->l, c->dcid, pair, sizeof(pair));
  else l2_send(c->l, c->dcid, xm.long_uuid ? whole : brief, xm.long_uuid ? sizeof(whole) : sizeof(brief));
}
static void xm_sdp_answer(chan_t *c, const uint8_t *d, int n) {
  int channel = 0;
  if (xm.state != X_SDP || n < 8 || d[0] != 0x07) return;
  for (int i = 5; i + 4 < n; i++) if (d[i] == 0x19 && d[i + 1] == 0x00 && d[i + 2] == 0x03 && d[i + 3] == 0x08) { channel = d[i + 4]; break; }
  if (!channel && !xm.fp && !xm.long_uuid) { xm.long_uuid = 1; xm_sdp_ask(c); return; }
  xm_drop(c);
  if (!channel) { xm_end(xm.fp ? "not offered" : "they do not name the channel"); if (xm.fp) { xm.fails = 3; xm.next = now_ms() + 3600000; } return; }
  say("%s: service on channel %d", xm.fp ? "fast pair" : "buds", channel);
  xm.dlci = channel << 1;
  xm.state = X_MUX; xm.until = now_ms() + 6000;
  xm_connect(PSM_RFCOMM);
}
static void xm_open(chan_t *c) {
  if (c->psm == PSM_SDP) xm_sdp_ask(c);
  else if (xm.state == X_MUX) xm_rfc(0, 0x3f, 0, NULL, 0);
}
static void xm_data(chan_t *c, const uint8_t *d, int n) {
  if (c->psm == PSM_SDP) xm_sdp_answer(c, d, n);
  else xm_rfc_data(d, n);
}
static void xm_closed(chan_t *c) { if (xm.state != X_OFF && c->psm == PSM_RFCOMM && c->l == xm.l) xm_end("they closed the channel"); }
static void xm_link_gone(link_t *l) {
  if (xm.l != l) return;
  xm.state = X_OFF; xm.l = NULL; xm.known = 0; xm.fails = 0; xm.app = 0; xm.long_uuid = 0; xm.fp = 0;
  dirty = 1;
}
static uint32_t fp_after_ms(void) {   // how long hands-free has the first word (shorter in the test)
  const char *e = getenv("KBT_FP_AFTER");
  return e ? (uint32_t)atoi(e) : 20000;
}
static void xm_tick(int busy) {   // busy: a call has the headset
  uint32_t now = now_ms();
  if (xm.state != X_OFF) {
    if ((int32_t)(now - xm.until) <= 0) return;
    if (xm.state == X_AUTH || xm.state == X_AUTH2) xm_ask_battery();   // some answer without signing in
    else xm_end("no answer");
    return;
  }
  if (busy) return;
  for (int i = 0; i < LINKS; i++) {
    link_t *l = &links[i];
    if (!l->used || !l->up || l->le || !l->encrypted || now - l->since < 4000) continue;
    dev_t_ *d = dev_find(l->addr);
    if (!d || d->kind != 'a') continue;
    int fp = !xm_is_buds(d->name);
    if (fp) {
      // only when hands-free told nothing: its link is given up first, one RFCOMM session at a time
      if (strstr(d->name, "AirPods") || now - l->since < fp_after_ms()) continue;
      if (bat_known(l->addr) && !(xm.l == l && xm.fp)) continue;
      if (xm.l == l && xm.fp && (int32_t)(now - xm.next) < 0) continue;   // asked not long ago
      if (call.state == C_BATT && call.l == l) { call_end("no level told, trying Fast Pair"); return; }
      if (call.state != C_OFF || chan_of(l, PSM_RFCOMM, 0)) return;
    }
    if (xm.l != l || xm.fp != fp) { xm.l = l; xm.next = now; xm.fails = 0; xm.fp = fp; }
    if ((int32_t)(now - xm.next) < 0) return;
    xm.state = X_SDP; xm.until = now + 6000; xm.sn = xm.given = xm.n = 0;
    say("%s: asking %s", fp ? "fast pair" : "buds", d->name);
    xm_connect(PSM_SDP);
    return;
  }
}
static void xm_state_write(FILE *f) {   // xb|address|left|charging|right|charging|case|charging
  char a[18];
  if (!xm.known) return;
  addr_str(xm.have, a);
  fprintf(f, "xb|%s|%d|%d|%d|%d|%d|%d\n", a, xm.level[0], xm.charge[0], xm.level[1], xm.charge[1], xm.level[2], xm.charge[2]);
}
