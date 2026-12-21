// Meshtastic over TCP: frames 94 C3 len(2, big end first) and a protobuf ToRadio / FromRadio. Included by meshd.c.
typedef struct { const uint8_t *p, *end; } pb_t;
typedef struct { int num, wire; uint64_t v; const uint8_t *d; int n; } pbf_t;

static int pb_varint(pb_t *b, uint64_t *v) {
  *v = 0;
  for (int s = 0; b->p < b->end && s < 64; s += 7) { uint8_t c = *b->p++; *v |= (uint64_t)(c & 0x7f) << s; if (!(c & 0x80)) return 1; }
  return 0;
}
static int pb_next(pb_t *b, pbf_t *f) {   // the next field; unknown ones are simply not looked at
  uint64_t key, len;
  if (b->p >= b->end || !pb_varint(b, &key)) return 0;
  f->num = key >> 3; f->wire = key & 7; f->v = 0; f->d = NULL; f->n = 0;
  if (f->wire == 0) return pb_varint(b, &f->v);
  if (f->wire == 2) { if (!pb_varint(b, &len) || len > (uint64_t)(b->end - b->p)) return 0; f->d = b->p; f->n = len; b->p += len; return 1; }
  int size = f->wire == 5 ? 4 : f->wire == 1 ? 8 : 0;
  if (!size || size > b->end - b->p) return 0;
  for (int i = 0; i < size; i++) f->v |= (uint64_t)b->p[i] << (8 * i);
  b->p += size;
  return 1;
}
static float pb_float(uint64_t v) { uint32_t u = v; float x; memcpy(&x, &u, 4); return x; }
static uint8_t *pb_put_varint(uint8_t *p, uint64_t v) { while (v >= 0x80) { *p++ = v | 0x80; v >>= 7; } *p++ = v; return p; }
static uint8_t *pb_put_u(uint8_t *p, int num, uint64_t v) { p = pb_put_varint(p, num << 3); return pb_put_varint(p, v); }
static uint8_t *pb_put_f32(uint8_t *p, int num, uint32_t v) { p = pb_put_varint(p, num << 3 | 5); for (int i = 0; i < 4; i++) *p++ = v >> (8 * i); return p; }
static uint8_t *pb_put_bytes(uint8_t *p, int num, const void *d, int n) { p = pb_put_varint(p, num << 3 | 2); p = pb_put_varint(p, n); memcpy(p, d, n); return p + n; }

static struct { uint8_t rx[4096]; int have, hop_limit, preset; uint32_t want, ping_at, hello_at, send_at; } mt;

static void tastic_put(const uint8_t *d, int n) {
  uint8_t f[520] = { 0x94, 0xc3, n >> 8, n };
  if (n > 512) return;
  memcpy(f + 4, d, n);
  if (sock_write(f, n + 4)) say("write failed");
}
static void tastic_want(void) {
  uint8_t b[16], *p;
  mt.want = (now_s() & 0x3fffff) + 100000;
  p = pb_put_u(b, 3, mt.want);
  tastic_put(b, p - b);
}
static void tastic_start(void) {
  mt.have = 0; mt.hop_limit = 3; mt.preset = 0;
  mt.hello_at = mono_ms(); mt.ping_at = mono_ms() + 300000;
  memset(chans, 0, sizeof(chans));
  max_text = 200;
  tastic_want();
}
static void tastic_stop(void) { uint8_t b[4], *p = pb_put_u(b, 4, 1); tastic_put(b, p - b); }
static void node_key(char *out, uint32_t num) { snprintf(out, 16, "d%08x", num); }
static node_t *tastic_node(uint32_t num) {
  char key[16];
  node_key(key, num);
  node_t *n = node_get(key);
  n->num = num;
  if (!n->name[0]) { snprintf(n->name, sizeof(n->name), "!%08x", num); snprintf(n->shrt, sizeof(n->shrt), "%04x", num & 0xffff); }
  return n;
}
static void tastic_user(node_t *n, const uint8_t *d, int len) {
  pb_t b = { d, d + len };
  pbf_t f;
  while (pb_next(&b, &f)) {
    if (f.num == 2 && f.wire == 2 && f.n) to_palm(n->name, sizeof(n->name), f.d, f.n);
    if (f.num == 3 && f.wire == 2 && f.n) to_palm(n->shrt, sizeof(n->shrt), f.d, f.n);
  }
  if (my_num && n->num == my_num) snprintf(my_name, sizeof(my_name), "%s", n->name);
}
static void tastic_metrics(node_t *n, const uint8_t *d, int len) {
  pb_t b = { d, d + len };
  pbf_t f;
  while (pb_next(&b, &f)) if (f.num == 1 && f.wire == 0) n->batt = f.v > 100 ? 101 : f.v;
}
// Position: latitude_i 1, longitude_i 2 (sfixed32, 1e-7 degrees), altitude 3 (int32, metres), time 4 (fixed32, unix: the fix's).
// got: when it came in a packet (0: from the node list, which may be old). Your own node's goes to DIR/fix as well.
static void tastic_position(node_t *n, const uint8_t *d, int len, uint32_t got) {
  pb_t b = { d, d + len };
  pbf_t f;
  int32_t la = 0, lo = 0, alt = 0;
  int has_alt = 0;
  uint32_t when = 0;
  while (pb_next(&b, &f)) {
    if (f.num == 1 && f.wire == 5) la = (int32_t)(uint32_t)f.v;
    if (f.num == 2 && f.wire == 5) lo = (int32_t)(uint32_t)f.v;
    if (f.num == 3 && f.wire == 0) { alt = (int32_t)(uint32_t)f.v; has_alt = 1; }
    if (f.num == 4 && f.wire == 5) when = (uint32_t)f.v;
  }
  if (la || lo) pos_set(&n->lat, &n->lon, &n->has_pos, la, lo);   // a position without the two (kept private) is no news
  if ((la || lo) && my_num && n->num == my_num && (when || got)) fix_write(when ? when : got, la, lo, has_alt, alt);
}
static void tastic_nodeinfo(const uint8_t *d, int len) {
  pb_t b = { d, d + len };
  pbf_t f, all[24];
  int k = 0;
  uint32_t num = 0;
  while (k < 24 && pb_next(&b, &f)) { if (f.num == 1) num = f.v; all[k++] = f; }
  if (!num) return;
  node_t *n = tastic_node(num);
  n->hops = -1;
  for (int i = 0; i < k; i++) {
    if (all[i].num == 2 && all[i].wire == 2) tastic_user(n, all[i].d, all[i].n);
    if (all[i].num == 3 && all[i].wire == 2) tastic_position(n, all[i].d, all[i].n, 0);
    if (all[i].num == 4 && all[i].wire == 5) { n->snr = pb_float(all[i].v); n->has_snr = 1; }
    if (all[i].num == 5 && all[i].wire == 5) n->heard = all[i].v;
    if (all[i].num == 6 && all[i].wire == 2) tastic_metrics(n, all[i].d, all[i].n);
    if (all[i].num == 9 && all[i].wire == 0) n->hops = all[i].v;
  }
  dirty = 1;
}
static void tastic_packet(const uint8_t *d, int len) {
  pb_t b = { d, d + len };
  pbf_t f;
  uint32_t from = 0, to = 0, channel = 0, rx_time = 0, hop_limit = 0, hop_start = 0, id = 0;
  float snr = 0;
  int has_snr = 0, dn = 0;
  const uint8_t *data = NULL;
  while (pb_next(&b, &f)) {
    if (f.num == 1) from = f.v; else if (f.num == 2) to = f.v; else if (f.num == 3) channel = f.v;
    else if (f.num == 4 && f.wire == 2) { data = f.d; dn = f.n; }
    else if (f.num == 6) id = f.v; else if (f.num == 7) rx_time = f.v;
    else if (f.num == 8 && f.wire == 5) { snr = pb_float(f.v); has_snr = 1; }
    else if (f.num == 9) hop_limit = f.v; else if (f.num == 15) hop_start = f.v;
  }
  if (!data) return;   // encrypted: not for us
  int portnum = 0, pn = 0;
  uint32_t request = 0;
  const uint8_t *payload = NULL;
  pb_t c = { data, data + dn };
  while (pb_next(&c, &f)) {
    if (f.num == 1 && f.wire == 0) portnum = f.v; else if (f.num == 2 && f.wire == 2) { payload = f.d; pn = f.n; } else if (f.num == 6 && f.wire == 5) request = f.v;
  }
  if (portnum == 5) {   // routing: what became of something we sent
    uint64_t err = 0;
    pb_t r = { payload, payload + pn };
    while (payload && pb_next(&r, &f)) if (f.num == 3 && f.wire == 0) err = f.v;
    for (int i = nmsg - 1; i >= 0; i--) if (msgs[i].net_id == request && request) {
      if (err) msg_state(&msgs[i], "failed");
      else if (msgs[i].chat[0] == 'd' && from != my_num) msg_state(&msgs[i], "delivered");
      else if (strcmp(msgs[i].state, "delivered")) msg_state(&msgs[i], "heard");
      break;
    }
    return;
  }
  if (from && from == my_num) {   // your own node: only its position (what it sends out about itself), for DIR/fix
    if (portnum == 3 && payload) tastic_position(tastic_node(from), payload, pn, rx_time ? rx_time : now_s());
    return;
  }
  if (!from) return;
  node_t *n = tastic_node(from);
  n->heard = rx_time ? rx_time : now_s();
  if (has_snr) { n->snr = snr; n->has_snr = 1; }
  if (hop_start && hop_start >= hop_limit) n->hops = hop_start - hop_limit;
  dirty = 1;
  if (!payload) return;
  if (portnum == 4) tastic_user(n, payload, pn);
  else if (portnum == 3) tastic_position(n, payload, pn, rx_time ? rx_time : now_s());
  else if (portnum == 67) {
    pb_t t = { payload, payload + pn };
    while (pb_next(&t, &f)) if (f.num == 2 && f.wire == 2) tastic_metrics(n, f.d, f.n);
  } else if (portnum == 1) {
    char chat[16], text[260];
    if (to == 0xffffffffu) snprintf(chat, sizeof(chat), "c%u", channel);
    else if (to == my_num) snprintf(chat, sizeof(chat), "%s", n->key);
    else return;
    to_palm(text, sizeof(text), payload, pn);
    // the node may hand the same packet over again after a reconnect
    for (int i = 0; i < nmsg; i++) if (id && msgs[i].net_id == id && !strcmp(msgs[i].chat, chat) && !strcmp(msgs[i].state, "in")) return;
    msg_add(chat, n->name, "in", rx_time ? rx_time : now_s(), text)->net_id = id;
  }
}
static void tastic_frame(const uint8_t *d, int len) {
  static const char *preset[] = { "LongFast", "LongSlow", "VeryLongSlow", "MediumSlow", "MediumFast", "ShortSlow", "ShortFast", "LongModerate", "ShortTurbo" };
  pb_t b = { d, d + len };
  pbf_t f, g;
  while (pb_next(&b, &f)) {
    pb_t s = { f.d, f.d + f.n };
    if (f.num == 2 && f.wire == 2) tastic_packet(f.d, f.n);
    else if (f.num == 3 && f.wire == 2) { while (pb_next(&s, &g)) if (g.num == 1) my_num = g.v; }
    else if (f.num == 4 && f.wire == 2) tastic_nodeinfo(f.d, f.n);
    else if (f.num == 5 && f.wire == 2) {   // Config: lora
      while (pb_next(&s, &g)) if (g.num == 6 && g.wire == 2) {
        pb_t l = { g.d, g.d + g.n };
        pbf_t h;
        while (pb_next(&l, &h)) { if (h.num == 2) mt.preset = h.v; if (h.num == 8 && h.v) mt.hop_limit = h.v; }
      }
    } else if (f.num == 10 && f.wire == 2) {   // Channel
      int idx = 0, role = 0;
      char name[34] = "";
      while (pb_next(&s, &g)) {
        if (g.num == 1) idx = g.v;
        else if (g.num == 3 && g.wire == 0) role = g.v;
        else if (g.num == 2 && g.wire == 2) { pb_t l = { g.d, g.d + g.n }; pbf_t h; while (pb_next(&l, &h)) if (h.num == 3 && h.wire == 2) to_palm(name, sizeof(name), h.d, h.n); }
      }
      chan_set(idx, role ? name : NULL);
    } else if (f.num == 7 && f.wire == 0 && f.v == mt.want) {   // everything has been said
      for (int i = 0; i < MAXCHAN; i++) if (chans[i].used && !chans[i].name[0]) snprintf(chans[i].name, sizeof(chans[i].name), "%s", mt.preset >= 0 && mt.preset < 9 ? preset[mt.preset] : "Primary");
      mt.hello_at = 0; retry_s = 5;
      set_state("on", "");
    } else if (f.num == 8 && f.wire == 0 && f.v) tastic_want();   // the node restarted
    else if (f.num == 11 && f.wire == 2) {   // the node's own queue refused one
      uint64_t res = 0, pid = 0;
      while (pb_next(&s, &g)) { if (g.num == 1) res = g.v; if (g.num == 4) pid = g.v; }
      if (res && pid) for (int i = 0; i < nmsg; i++) if (msgs[i].net_id == pid) msg_state(&msgs[i], "failed");
    }
  }
}
static void tastic_bytes(const uint8_t *d, int n) {
  while (n > 0) {
    int take = n < (int)sizeof(mt.rx) - mt.have ? n : (int)sizeof(mt.rx) - mt.have;
    memcpy(mt.rx + mt.have, d, take);
    mt.have += take; d += take; n -= take;
    int at = 0;
    while (mt.have - at >= 4) {
      if (mt.rx[at] != 0x94 || mt.rx[at + 1] != 0xc3) { at++; continue; }   // debug text, or out of step
      int len = mt.rx[at + 2] << 8 | mt.rx[at + 3];
      if (len > 512) { at++; continue; }
      if (mt.have - at < 4 + len) break;
      tastic_frame(mt.rx + at + 4, len);
      at += 4 + len;
    }
    memmove(mt.rx, mt.rx + at, mt.have - at);
    mt.have -= at;
  }
}
static void tastic_send(msg_t *m) {
  uint8_t data[300], pkt[340], to_radio[360], text[240], *p;
  int n = to_utf8(text, sizeof(text), m->text);
  uint32_t to = 0xffffffffu, channel = 0;
  if (n > max_text) { msg_state(m, "failed"); return; }
  if (m->chat[0] == 'c') channel = atoi(m->chat + 1); else to = strtoul(m->chat + 1, NULL, 16);
  do m->net_id = (uint32_t)(now_s() * 2654435761u + m->id * 40503u + mono_ms()); while (!m->net_id);
  p = pb_put_u(data, 1, 1);
  p = pb_put_bytes(p, 2, text, n);
  int dn = p - data;
  p = pb_put_f32(pkt, 2, to);
  if (channel) p = pb_put_u(p, 3, channel);
  p = pb_put_bytes(p, 4, data, dn);
  p = pb_put_f32(p, 6, m->net_id);
  p = pb_put_u(p, 9, mt.hop_limit);
  p = pb_put_u(p, 10, 1);
  int pn = p - pkt;
  p = pb_put_bytes(to_radio, 1, pkt, pn);
  tastic_put(to_radio, p - to_radio);
  m->sent_at = mono_ms();
  msg_state(m, "sent");
}
static void tastic_tick(void) {
  if (mt.hello_at && mono_ms() - mt.hello_at > 30000) { drop("no answer from a Meshtastic node there"); return; }
  if ((int32_t)(mono_ms() - mt.ping_at) >= 0) {   // it closes a silent connection after 15 minutes
    static const uint8_t beat[] = { 0x3a, 0x00 };
    tastic_put(beat, 2);
    mt.ping_at = mono_ms() + 300000;
  }
}
