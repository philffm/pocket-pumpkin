// test_fp.c: the Fast Pair messages and AT+XEVENT, fed to kbt's own functions. cc -o test_fp test_fp.c -lm && ./test_fp
#define main kbt_main
#include "kbt.c"
#undef main
static int fails;
static void check(const char *what, int ok) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) fails++; }
static link_t tl;
static int level(void) { for (int i = 0; i < 4; i++) if (bat[i].level && !memcmp(bat[i].addr, tl.addr, 6)) return bat[i].level - 1; return -1; }
static void fresh(void) { bat_forget(tl.addr); xm.l = &tl; xm.fp = 1; xm.state = X_FP; xm.n = 0; }
static void feed(const char *hex) {
  uint8_t b[600]; int n = 0; unsigned v;
  while (sscanf(hex + 2 * n, "%2x", &v) == 1) b[n++] = v;
  fp_stream(b, n);
}
int main(void) {
  tl.used = 1; tl.addr[0] = 1;
  fresh(); feed("0303000357417F"); check("two buds and a case: the lower bud", level() == 65);
  check("and the session ends", xm.state == X_OFF);
  fresh(); feed("03030001D0"); check("one value, charging", level() == 80);
  fresh(); feed("0301000312345603020001AA03"); feed("03"); feed("0001"); feed("32"); check("after other messages, in pieces", level() == 50);
  fresh(); feed("030300037F7F64"); check("only the case known: no level", level() == -1 && xm.state == X_FP);
  fresh(); feed("03030100AA"); check("an unfinished long message waits", level() == -1);
  fresh(); feed("0303FFFF"); check("a length too long is dropped", level() == -1 && xm.n == 0);
  call.l = &tl; bat_forget(tl.addr); at_line("AT+XEVENT=BATTERY,3,5,120,0"); check("AT+XEVENT: level 3 of 0..4", level() == 75);
  bat_forget(tl.addr); at_line("AT+XEVENT=BATTERY,9,5"); check("AT+XEVENT: a level out of range is ignored", level() == -1);
  // the way there: a headset whose hands-free link is open and told nothing
  hci_fd = open("/dev/null", O_WRONLY);
  setenv("KBT_FP_AFTER", "0", 1);
  link_t *l = &links[0];
  memset(l, 0, sizeof(*l)); l->used = l->up = l->encrypted = 1; l->addr[0] = 2;
  devs[0].used = 1; devs[0].kind = 'a'; memcpy(devs[0].addr, l->addr, 6); strcpy(devs[0].name, "MAJOR V");
  memset(&xm, 0, sizeof(xm)); call.state = C_BATT; call.l = l; call.batt_only = 1;
  xm_tick(0); check("hands-free with no level is given up first", call.state == C_OFF && xm.state == X_OFF);
  xm_tick(0); check("then Fast Pair is asked", xm.state == X_SDP && xm.fp);
  static const uint8_t answer[] = { 0x07, 0, 4, 0, 12, 0, 9, 0x35, 7, 0x19, 0x00, 0x03, 0x08, 5, 0 };
  chan_t *c = xm_chan(PSM_SDP);
  check("a discovery channel is asked for", c != NULL);
  if (c) { c->state = 4; xm_sdp_answer(c, answer, sizeof(answer)); }
  check("the channel it names is opened", xm.state == X_MUX && xm.dlci == 10);
  { static const uint8_t ua0[] = { 0x03, 0x73, 0x01, 0 }, pn[] = { 0x01, 0xef, 0x15, 0x81, 0x11, 10, 0xe0, 0, 0, 127, 0, 0, 7, 0 }, ua[] = { 0x2b, 0x73, 0x01, 0 };
    xm_rfc_data(ua0, sizeof(ua0)); xm_rfc_data(pn, sizeof(pn)); xm_rfc_data(ua, sizeof(ua)); }
  check("and it waits for the messages", xm.state == X_FP);
  { static const uint8_t data[] = { 0x29, 0xef, 0x0b, 3, 3, 0, 1, 42, 0 }; xm_rfc_data(data, sizeof(data)); }
  { int got = -1; for (int i = 0; i < 4; i++) if (bat[i].level && !memcmp(bat[i].addr, l->addr, 6)) got = bat[i].level - 1;
    check("the level arrives and the session ends", got == 42 && xm.state == X_OFF); }
  call.state = C_BATT; call.l = l; call.batt_only = 1;
  xm_tick(0); check("asked not long ago: hands-free is left alone", call.state == C_BATT);
  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails != 0;
}
