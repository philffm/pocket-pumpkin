// MeshCore's companion radio over TCP: '<' len(2, little end first) to the radio, '>' len to us; the first byte of a
// frame is the command or answer. One command at a time; codes from 0x80 come by themselves. Included by meshd.c.
#define CQ 64
static struct {
  uint8_t rx[2048];
  int have, q_n, q_head, busy, channels, next_chan;
  struct { uint8_t d[200]; int n; uint32_t msg; } q[CQ];
  uint32_t busy_at, poll_at, contacts_at, since, cur_msg;
  uint8_t cur;
} mc;

static void core_queue(const uint8_t *d, int n, uint32_t msg) {
  if (mc.q_n == CQ || n > (int)sizeof(mc.q[0].d)) return;
  int i = (mc.q_head + mc.q_n++) % CQ;
  memcpy(mc.q[i].d, d, n); mc.q[i].n = n; mc.q[i].msg = msg;
}
static void core_cmd(uint8_t code) { core_queue(&code, 1, 0); }
static void core_pump(void) {
  if (mc.busy || !mc.q_n) return;
  uint8_t f[210] = { '<' };
  int n = mc.q[mc.q_head].n;
  f[1] = n; f[2] = n >> 8;
  memcpy(f + 3, mc.q[mc.q_head].d, n);
  mc.cur = f[3]; mc.cur_msg = mc.q[mc.q_head].msg;
  mc.q_head = (mc.q_head + 1) % CQ; mc.q_n--;
  mc.busy = 1; mc.busy_at = mono_ms();
  if (sock_write(f, n + 3)) say("write failed");
}
static void core_contacts(void) {
  uint8_t c[5] = { 0x04 };
  for (int i = 0; i < 4; i++) c[1 + i] = mc.since >> (8 * i);
  core_queue(c, mc.since ? 5 : 1, 0);
}
static void core_start(void) {
  uint8_t query[2] = { 0x16, 3 }, hello[24] = { 0x01 };
  memset(&mc, 0, sizeof(mc));
  memset(chans, 0, sizeof(chans));
  memcpy(hello + 8, "PocketPumpkin", 13);
  core_queue(query, 2, 0);
  core_queue(hello, 21, 0);
  uint8_t t[5] = { 0x06 };
  uint32_t now = now_s();
  for (int i = 0; i < 4; i++) t[1 + i] = now >> (8 * i);
  core_queue(t, 5, 0);
  core_contacts();
  mc.poll_at = mono_ms() + 30000; mc.contacts_at = mono_ms() + 300000;
  max_text = 160;
}
// ---- the node's own sensors: what a MeshCore node with GPS and sensors reports about itself (CayenneLPP in a telemetry push) ----
// DIR/sensors: "t|unix", "g|lat|lon|alt" (when the node has a fix), "m|channel|name|value" for each reading, "v|gps|on" or "off".
// Asked for by the app ("sense on" while its Sensors page is open), every 5 seconds; "gps on|off" switches the node's GPS.
static struct { int on, gps; uint32_t at, vars_at; char buf[1400]; } sn = { .gps = -1 };
static void sense_write(void) {
  char p[256], t[260];
  snprintf(p, sizeof(p), "%s/sensors", dir);
  snprintf(t, sizeof(t), "%s.new", p);
  FILE *f = fopen(t, "w");
  if (!f) return;
  fprintf(f, "t|%u\n%s", now_s(), sn.buf);
  if (sn.gps >= 0) fprintf(f, "v|gps|%s\n", sn.gps ? "on" : "off");
  fclose(f); rename(t, p);
}
static void sense_parse(const uint8_t *d, int n) {
  static const char *names[] = { [2] = "analog", [101] = "light", [103] = "temperature", [104] = "humidity", [115] = "pressure", [116] = "voltage",
    [117] = "current", [120] = "percent", [121] = "altitude", [125] = "concentration", [128] = "power", [132] = "direction" };
  static const uint8_t size[] = { [0] = 1, [1] = 1, [2] = 2, [3] = 2, [100] = 4, [101] = 2, [102] = 1, [103] = 2, [104] = 1, [113] = 6, [115] = 2, [116] = 2, [117] = 2,
    [118] = 4, [120] = 1, [121] = 2, [122] = 2, [125] = 2, [128] = 2, [130] = 4, [131] = 4, [132] = 2, [133] = 4, [134] = 6, [135] = 3, [136] = 9 };
  char *o = sn.buf, *end = sn.buf + sizeof(sn.buf) - 80;
  sn.buf[0] = 0;
  for (int i = 0; i + 2 <= n && o < end;) {
    int ch = d[i], ty = d[i + 1], sz = ty < (int)sizeof(size) ? size[ty] : 0;
    if (!sz || i + 2 + sz > n) break;
    const uint8_t *v = d + i + 2;
    int s16 = (int16_t)(v[0] << 8 | v[1]);
    if (ty == 136) {   // GPS: latitude, longitude (0.0001 degrees) and altitude (0.01 m), 3 bytes each, signed
      int lat = v[0] << 16 | v[1] << 8 | v[2], lon = v[3] << 16 | v[4] << 8 | v[5], alt = v[6] << 16 | v[7] << 8 | v[8];
      if (lat & 0x800000) lat -= 0x1000000;
      if (lon & 0x800000) lon -= 0x1000000;
      if (alt & 0x800000) alt -= 0x1000000;
      if (lat || lon) { o += snprintf(o, 80, "g|%.4f|%.4f|%.0f\n", lat / 10000.0, lon / 10000.0, alt / 100.0); pos_set(&my_lat, &my_lon, &my_pos, lat * 1000, lon * 1000);
                      fix_write(now_s(), lat * 1000, lon * 1000, 1, alt / 100); }   // a live report: its time is now
    } else if (ty == 103) o += snprintf(o, 80, "m|%d|temperature|%.1f\n", ch, s16 / 10.0);
    else if (ty == 104) o += snprintf(o, 80, "m|%d|humidity|%.1f\n", ch, v[0] / 2.0);
    else if (ty == 115) o += snprintf(o, 80, "m|%d|pressure|%.1f\n", ch, (uint16_t)s16 / 10.0);
    else if (ty == 116) o += snprintf(o, 80, "m|%d|voltage|%.2f\n", ch, (uint16_t)s16 / 100.0);
    else if (ty == 117) o += snprintf(o, 80, "m|%d|current|%.3f\n", ch, s16 / 1000.0);
    else if (ty == 121 || ty == 101 || ty == 125 || ty == 128 || ty == 132) o += snprintf(o, 80, "m|%d|%s|%d\n", ch, names[ty], (uint16_t)s16);
    else if (ty == 120) o += snprintf(o, 80, "m|%d|percent|%d\n", ch, v[0]);
    else if (ty == 2) o += snprintf(o, 80, "m|%d|analog|%.2f\n", ch, s16 / 100.0);
    i += 2 + sz;
  }
  sense_write();
}
static void core_sense(int on) { sn.on = on; sn.at = mono_ms(); sn.vars_at = mono_ms(); }
static void core_gps(int on) {
  uint8_t c[8] = { 0x29, 'g', 'p', 's', ':', on ? '1' : '0' };
  core_queue(c, 6, 0);
  sn.vars_at = mono_ms() + 1500;
}
static msg_t *msg_by_id(uint32_t id) { for (int i = 0; i < nmsg; i++) if (msgs[i].id == id) return &msgs[i]; return NULL; }
static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static void core_key(char *out, const uint8_t *pub) { snprintf(out, 16, "d%02x%02x%02x%02x%02x%02x", pub[0], pub[1], pub[2], pub[3], pub[4], pub[5]); }
static const char *core_name(const uint8_t *prefix, int n) {
  for (int i = 0; i < MAXNODES; i++) if (nodes[i].used && !memcmp(nodes[i].pub, prefix, n)) return nodes[i].name;
  return NULL;
}
static void core_contact(const uint8_t *d, int n) {
  if (n < 148) return;
  char key[16];
  core_key(key, d + 1);
  node_t *c = node_get(key);
  memcpy(c->pub, d + 1, 6);
  c->type = d[33];
  c->hops = d[35] == 0xff ? -1 : d[35] & 0x3f;
  to_palm(c->name, sizeof(c->name), d + 100, 32);
  if (!c->name[0]) snprintf(c->name, sizeof(c->name), "%s", key + 1);
  c->heard = le32(d + 144);
  pos_set(&c->lat, &c->lon, &c->has_pos, (int32_t)le32(d + 136) * 10, (int32_t)le32(d + 140) * 10);   // its advert: 1e-6 degrees
  dirty = 1;
}
static void core_message(const uint8_t *d, int n) {
  int v3 = d[0] == 0x10 || d[0] == 0x11, channel = d[0] == 0x08 || d[0] == 0x11, at = 1 + (v3 ? 3 : 0);
  float snr = v3 ? (int8_t)d[1] / 4.0f : 0;
  int head = at + (channel ? 1 : 6) + 6;
  if (n < head) return;
  const uint8_t *who = d + at;
  at += channel ? 1 : 6;
  int path = d[at], type = d[at + 1];
  uint32_t when = le32(d + at + 2);
  at += 6;
  if (type == 1 || type == 3) return;   // commands of a node's console
  char chat[16], from[40] = "", text[260];
  const uint8_t *body = d + at;
  int len = n - at;
  if (channel) {
    snprintf(chat, sizeof(chat), "c%d", who[0]);
    for (int i = 0; i + 1 < len && i < 36; i++) if (body[i] == ':' && body[i + 1] == ' ') { to_palm(from, sizeof(from), body, i); body += i + 2; len -= i + 2; break; }
  } else {
    core_key(chat, who);
    const char *name = core_name(who, 6);
    snprintf(from, sizeof(from), "%s", name ? name : chat + 1);
    node_t *c = node_by_key(chat);
    if (c) {   // a screen refresh is only worth it for what is shown: the age in minutes, the hops, the signal in whole dB
      uint32_t now = now_s();
      int hops = path != 0xff ? (path & 0x3f) : c->hops;
      int seen = now - c->heard >= 60 || c->heard == 0 || hops != c->hops || (v3 && (!c->has_snr || (int)c->snr != (int)snr));
      c->heard = seen ? now : c->heard;
      c->hops = hops;
      if (v3) { c->snr = snr; c->has_snr = 1; }
      if (seen) dirty = 1;
    }
    if (type == 2 && len >= 4) {   // a post in a room: who wrote it comes first
      const char *author = core_name(body, 4);
      if (author) snprintf(from, sizeof(from), "%s", author);
      body += 4; len -= 4;
    }
  }
  to_palm(text, sizeof(text), body, len);
  msg_add(chat, from, "in", when ? when : now_s(), text);
}
static void core_frame(const uint8_t *d, int n) {
  if (n < 1) return;
  uint8_t code = d[0];
  if (code >= 0x80) {
    if (code == 0x83) core_cmd(0x0a);
    else if (code == 0x82 && n >= 5) {
      for (int i = 0; i < nmsg; i++) if (msgs[i].ack && msgs[i].ack == le32(d + 1)) msg_state(&msgs[i], "delivered");
    } else if (code == 0x8a) core_contact(d, n);
    else if (code == 0x8b && n >= 8) { sense_parse(d + 8, n - 8); if (mc.cur == 0x27) mc.busy = 0; }
    else if (code == 0x80 || code == 0x81) { if ((int32_t)(mc.contacts_at - mono_ms()) > 3000) mc.contacts_at = mono_ms() + 3000; }
    return;
  }
  msg_t *m = mc.cur_msg ? msg_by_id(mc.cur_msg) : NULL;
  if (code == 0x02) return;                        // contacts follow
  if (code == 0x03) { core_contact(d, n); mc.busy_at = mono_ms(); return; }
  mc.busy = 0;
  if (code == 0x0d && n >= 4) mc.channels = d[3] > MAXCHAN ? MAXCHAN : d[3];
  else if (code == 0x05 && n >= 58) {   // about itself: its position (1e-6 degrees) at 36, its name at 58
    to_palm(my_name, sizeof(my_name), d + 58, n - 58); max_text = 160; dirty = 1;
    pos_set(&my_lat, &my_lon, &my_pos, (int32_t)le32(d + 36) * 10, (int32_t)le32(d + 40) * 10);
  }
  else if (code == 0x15) {   // custom variables: "gps:1,..."
    char v[160]; int k = n - 1 < 159 ? n - 1 : 159; memcpy(v, d + 1, k); v[k] = 0;
    char *g = strstr(v, "gps:");
    if (g) { sn.gps = g[4] == '1'; if (sn.buf[0] || sn.on) sense_write(); }
  } else if (code == 0x04) {
    if (n >= 5) mc.since = le32(d + 1);
    if (strcmp(state, "on")) {
      for (int i = 0; i < mc.channels; i++) { uint8_t q[2] = { 0x1f, i }; core_queue(q, 2, 0); }
      core_cmd(0x0a);
      retry_s = 5;
      set_state("on", "");
    }
  } else if (code == 0x12 && n >= 34) {
    char name[34];
    to_palm(name, sizeof(name), d + 2, 32);
    chan_set(d[1], name[0] ? name : NULL);
  } else if (code == 0x07 || code == 0x08 || code == 0x10 || code == 0x11) { core_message(d, n); core_cmd(0x0a); }
  else if (code == 0x06 && n >= 10 && m) {          // a direct message is on its way
    m->ack = le32(d + 2); m->timeout = le32(d + 6); m->sent_at = mono_ms();
    msg_state(m, "sent");
  } else if (code == 0x00 && mc.cur == 0x03 && m) msg_state(m, "sent");   // channels are not acknowledged
  else if (code == 0x01 && m) msg_state(m, "failed");
}
static void core_bytes(const uint8_t *d, int n) {
  while (n > 0) {
    int take = n < (int)sizeof(mc.rx) - mc.have ? n : (int)sizeof(mc.rx) - mc.have;
    memcpy(mc.rx + mc.have, d, take);
    mc.have += take; d += take; n -= take;
    int at = 0;
    while (mc.have - at >= 3) {
      int len = mc.rx[at + 1] | mc.rx[at + 2] << 8;
      if (mc.rx[at] != '>' || len > 176) { at++; continue; }
      if (mc.have - at < 3 + len) break;
      core_frame(mc.rx + at + 3, len);
      at += 3 + len;
    }
    memmove(mc.rx, mc.rx + at, mc.have - at);
    mc.have -= at;
  }
}
static void core_send(msg_t *m) {
  uint8_t c[200], text[180];
  int n = to_utf8(text, sizeof(text), m->text), channel = m->chat[0] == 'c', k;
  uint32_t now = now_s();
  if (n > (channel ? max_text - (int)strlen(my_name) - 2 : max_text)) { msg_state(m, "failed"); return; }
  if (channel) { c[0] = 0x03; c[1] = 0; c[2] = atoi(m->chat + 1); k = 3; }
  else { c[0] = 0x02; c[1] = 0; c[2] = 0; k = 3; }
  for (int i = 0; i < 4; i++) c[k++] = now >> (8 * i);
  if (!channel) for (int i = 0; i < 6; i++) { unsigned v = 0; sscanf(m->chat + 1 + 2 * i, "%2x", &v); c[k++] = v; }
  memcpy(c + k, text, n);
  core_queue(c, k + n, m->id);
}
static void core_tick(void) {
  uint32_t now = mono_ms();
  if (mc.busy && now - mc.busy_at > 6000) {
    mc.busy = 0;
    msg_t *m = mc.cur_msg ? msg_by_id(mc.cur_msg) : NULL;
    if (m) msg_state(m, "failed");
    if (strcmp(state, "on")) { drop("no answer from a MeshCore node there"); return; }
  }
  if ((int32_t)(now - mc.poll_at) >= 0 && !strcmp(state, "on")) { core_cmd(0x0a); mc.poll_at = now + 30000; }   // a push can get lost
  if ((int32_t)(now - mc.contacts_at) >= 0 && !strcmp(state, "on")) { core_contacts(); mc.contacts_at = now + 300000; }
  if (sn.on && !strcmp(state, "on")) {
    if ((int32_t)(now - sn.at) >= 0 && mc.q_n < 4) { uint8_t t[4] = { 0x27 }; core_queue(t, 4, 0); sn.at = now + 5000; }
    if ((int32_t)(now - sn.vars_at) >= 0 && mc.q_n < 4) { core_cmd(0x28); sn.vars_at = now + 30000; }
  }
  core_pump();
}
