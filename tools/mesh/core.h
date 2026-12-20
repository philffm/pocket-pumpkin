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
    if (c) { c->heard = now_s(); if (path != 0xff) c->hops = path & 0x3f; if (v3) { c->snr = snr; c->has_snr = 1; } dirty = 1; }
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
    else if (code == 0x80 || code == 0x81) { if ((int32_t)(mc.contacts_at - mono_ms()) > 3000) mc.contacts_at = mono_ms() + 3000; }
    return;
  }
  msg_t *m = mc.cur_msg ? msg_by_id(mc.cur_msg) : NULL;
  if (code == 0x02) return;                        // contacts follow
  if (code == 0x03) { core_contact(d, n); mc.busy_at = mono_ms(); return; }
  mc.busy = 0;
  if (code == 0x0d && n >= 4) mc.channels = d[3] > MAXCHAN ? MAXCHAN : d[3];
  else if (code == 0x05 && n >= 58) { to_palm(my_name, sizeof(my_name), d + 58, n - 58); max_text = 160; dirty = 1; }
  else if (code == 0x04) {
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
  core_pump();
}
