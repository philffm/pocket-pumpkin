// Body: first aid cards, and neck and lower back pain sorted by how urgent, offline (kindle-palmos).
// It never names an illness to you: it asks for warning signs, most urgent first. Texts are in cards.h.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#include "cards.h"
#include "../Travel/countries.h"

enum { S_MAP, S_AID, S_CARD, S_CPR, S_SPOT, S_NOW, S_TODAY, S_SOON, S_CALL, S_RESULT, S_CARE, S_MOVE };
enum { R_HOME, R_DOCTOR, R_TODAY };
enum { B_BACK = 1, B_AID, B_BODY, B_PASS, B_CPR, B_YES, B_NO, B_HURT, B_STIFF, B_TRAIN, B_CARE, B_MOVE,
       B_MORE, B_GO, B_NEXT, B_BEAT, B_BREATH, B_CALL, B_SPOT = 40, B_CARD = 50 };

static UInt8 screen = S_MAP, hist[16], nhist, sp, result, card;
static Boolean stiff;
static UInt16 from, shown;        // paged text: first line on this page, and how many fit
static char country_[40];

static Boolean beating, breaths;  // CPR
static UInt16 beat, sets;
static UInt32 due, started;
static UInt8 mv, side, rep, left; // exercise: which, left or right, repetition, seconds of the hold (0 = not running)

static void readCountry(void) {
  UInt16 v;
  UInt32 it = vfsIteratorStart, got = 0;
  FileRef f;
  country_[0] = 0;
  if (VFSVolumeEnumerate(&v, &it) != errNone || VFSFileOpen(v, "/PALM/Travel/country", vfsModeRead, &f) != errNone) return;
  VFSFileRead(f, sizeof(country_) - 1, country_, &got);
  VFSFileClose(f);
  country_[got] = 0;
}

static Boolean otherApp(UInt32 creator, Boolean go) {
  UInt16 cn;
  LocalID id;
  DmSearchStateType st;
  if (DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, creator, true, &cn, &id) != errNone) return false;
  if (go) SysUIAppSwitch(cn, id, sysAppLaunchCmdNormalLaunch, NULL);
  return true;
}

// word-wrapped text; returns the height used. With draw false it only measures.
static Coord wrap(const char *s, Coord x, Coord y, Coord w, FontID f, Boolean draw) {
  FontID old = FntSetFont(f);
  Coord h = FntCharHeight(), at = y;
  while (*s) {
    UInt16 n = FntWordWrap(s, w), len;
    if (!n) break;
    len = n;
    while (len && (s[len - 1] == ' ' || s[len - 1] == '\n')) len--;
    if (draw) WinDrawChars(s, len, x, at);
    at += h;
    s += n;
  }
  FntSetFont(old);
  return at - y;
}

// a list of lines from `from` on, as far as `bottom`; adds "More" when they don't all fit
static Coord list(const Card *c, Coord y, Coord bottom, Boolean dots) {
  UInt16 i, n = 0;
  while (n < 10 && c->line[n]) n++;
  if (from >= n) from = 0;
  for (i = from; i < n; i++) {
    Coord x = dots ? 30 : 14, h = wrap(c->line[i], x, y, W - x - 12, stdFont, false);
    if (i > from && y + h > bottom) break;
    if (dots) kFill(15, y + 7, 7, 7, true);
    wrap(c->line[i], x, y, W - x - 12, stdFont, true);
    y += h + 7;
  }
  shown = i - from;
  if (from || i < n) kDrawButton(kAdd(B_MORE, i < n ? "More \xBB" : "\xAB Start", W - 120, bottom + 2, 110, 30), boldFont);
  return y;
}

static void button(UInt16 id, const char *label, Coord x, Coord y, Coord w, Boolean dark) {
  KButton *b = kAdd(id, label, x, y, w, 36);
  b->inv = dark;
  kDrawButton(b, boldFont);
}
static void backButton(void) { button(B_BACK, "Back", 8, H - 42, 80, false); }
static void big(UInt16 id, const char *t, const char *sub, Coord y) {
  kFrame(12, y, W - 24, 58, 3);
  kText(t, 26, y + 5, largeBoldFont, false);
  kText(sub, 26, y + 30, stdFont, false);
  kAdd(id, "", 12, y, W - 24, 58);
}

// ---- drawings, made of lines
static void line(Coord x1, Coord y1, Coord x2, Coord y2) {
  Coord d;
  for (d = -1; d <= 1; d++) { WinDrawLine(x1 + d, y1, x2 + d, y2); WinDrawLine(x1, y1 + d, x2, y2 + d); }
}
static void circle(Coord cx, Coord cy, Coord r, Boolean filled) {
  RectangleType rc;
  RctSetRectangle(&rc, cx - r, cy - r, 2 * r, 2 * r);
  WinDrawRectangle(&rc, r);
  if (!filled) { RctSetRectangle(&rc, cx - r + 3, cy - r + 3, 2 * r - 6, 2 * r - 6); WinEraseRectangle(&rc, r - 3); }
}
// one half of the standing figure; mirrored around cx
static const Int16 half[][2] = { {7,44}, {8,56}, {40,66}, {52,96}, {66,152}, {54,158}, {40,112}, {30,92}, {26,132}, {34,164}, {30,230}, {32,268}, {18,268}, {14,230}, {4,176}, {0,176} };
static void figure(Coord cx, Coord y, Boolean back) {
  UInt16 i;
  circle(cx, y + 24, 22, false);
  for (i = 1; i < sizeof(half) / sizeof(half[0]); i++) {
    line(cx + half[i - 1][0], y + half[i - 1][1], cx + half[i][0], y + half[i][1]);
    line(cx - half[i - 1][0], y + half[i - 1][1], cx - half[i][0], y + half[i][1]);
  }
  if (back) for (i = 62; i < 156; i += 9) line(cx, y + i, cx, y + i + 3);
  else { circle(cx - 7, y + 22, 3, true); circle(cx + 7, y + 22, 3, true); line(cx - 6, y + 34, cx + 6, y + 34); }
}
static void picture(UInt8 p, Coord cx, Coord y) {
  if (p == 0) {          // head turning
    circle(cx, y + 34, 28, false); circle(cx + 8, y + 28, 3, true); circle(cx + 22, y + 28, 3, true);
    line(cx - 8, y + 62, cx - 8, y + 74); line(cx + 8, y + 62, cx + 8, y + 74);
    line(cx - 60, y + 96, cx - 8, y + 74); line(cx + 60, y + 96, cx + 8, y + 74);
    line(cx - 46, y + 12, cx - 62, y + 34); line(cx - 62, y + 34, cx - 46, y + 56);
    line(cx + 46, y + 12, cx + 62, y + 34); line(cx + 62, y + 34, cx + 46, y + 56);
  } else if (p == 1) {   // head tilting, a hand holding the shoulder
    circle(cx + 24, y + 36, 27, false); circle(cx + 22, y + 29, 3, true); circle(cx + 36, y + 37, 3, true);
    line(cx + 8, y + 59, cx, y + 74); line(cx - 60, y + 90, cx, y + 74); line(cx + 60, y + 94, cx + 10, y + 76);
    line(cx - 40, y + 86, cx + 10, y + 100); line(cx + 10, y + 100, cx + 52, y + 98);
  } else {               // side bend
    circle(cx + 22, y + 14, 13, false);
    line(cx + 14, y + 26, cx, y + 60); line(cx, y + 60, cx - 18, y + 98); line(cx, y + 60, cx + 18, y + 98);
    line(cx + 14, y + 30, cx + 30, y + 72); line(cx + 14, y + 30, cx - 22, y + 46);
  }
}

static void drawSpotDot(Coord cx, Coord cy, const char *name, UInt16 id) {
  circle(cx, cy, 15, true);
  circle(cx, cy, 6, false);
  kAdd(id, name, cx - 40, cy - 24, 80, 48);
}

#define RATE 110      // presses a minute
#define PAUSE 4       // seconds for two breaths

// where the beat is, from the clock alone: a late repaint skips a number, it never slows the rhythm
static void beatAt(UInt32 now) {
  UInt32 tps = SysTicksPerSecond(), t = now - started, minute = 60 * tps, set = (30 * minute + RATE - 1) / RATE, n;
  if (breaths) {
    UInt32 cycle = set + PAUSE * tps, c = t % cycle;
    sets = t / cycle;
    if (c >= set) { beat = 0; due = now + cycle - c; return; }
    n = c * RATE / minute;
    beat = n + 1;
    due = now - c + ((n + 1) * minute + RATE - 1) / RATE;
  } else {
    n = t * RATE / minute;
    beat = n % 30 + 1; sets = n / 30;
    due = started + ((n + 1) * minute + RATE - 1) / RATE;
  }
}
static void startBeat(void) {
  started = TimGetTicks();
  beatAt(started);
}
static void drawBeat(void) {
  char t[80];
  UInt32 sec = (TimGetTicks() - started) / SysTicksPerSecond();
  kFill(0, KTITLE + 2, W, H - 48 - KTITLE - 2, false);
  if (!beat) {
    kTextC("2 breaths", W / 2, H / 2 - 40, largeBoldFont);
    kTextC("then press again", W / 2, H / 2 - 10, stdFont);
  } else {
    StrPrintF(t, "%d", beat);
    kDigits(t, W / 2, KTITLE + 50, 56, 96, 13);
    kTextC("PRESS", W / 2, KTITLE + 164, largeBoldFont);
    if (beat & 1) kFill(20, KTITLE + 198, W - 40, 26, true);
  }
  StrPrintF(t, "%ld:%s%ld - swap every 1 to 2 min", (long)(sec / 60), sec % 60 < 10 ? "0" : "", (long)(sec % 60));
  kTextC(t, W / 2, H - 100, boldFont);
  StrPrintF(t, "%s - set %d", breaths ? "30 presses, 2 breaths" : "Press without stopping", sets + 1);
  kTextC(t, W / 2, H - 74, stdFont);
}

static void draw(void) {
  const Spot *s = &spot[sp];
  char t[80];
  UInt16 i;
  Coord y;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  switch (screen) {
    case S_MAP: {
      Coord top = KTITLE + 6 + (H - KTITLE - 6 - 48 - 290) / 2;
      kTitle("Body", "tap where it is");
      figure(W / 4 + 4, top, false);
      figure(3 * W / 4 - 4, top, true);
      drawSpotDot(3 * W / 4 - 4, top + 52, "Neck", B_SPOT + 1);
      drawSpotDot(3 * W / 4 - 4, top + 142, "Lower back", B_SPOT);
      kTextC("Front", W / 4 + 4, top + 272, boldFont);
      kTextC("Back", 3 * W / 4 - 4, top + 272, boldFont);
      kText("Neck \xBB", 3 * W / 4 + 24, top + 30, boldFont, false);
      kText("Back \xBB", W / 2 - 14, top + 134, boldFont, false);
      button(B_AID, "First aid", 8, H - 42, 130, true);
      button(B_CALL, "Call help", W - 138, H - 42, 130, false);
      break;
    }
    case S_AID:
      kTitle("First aid", "");
      y = KTITLE + 6;
      big(B_CPR, "Not breathing: CPR", "Steps, and a beat to press to", y);
      for (i = 0; i < NAID; i++) {
        y += 64;
        kFrame(12, y + 8, W - 24, 46, 2);
        kText(aid[i].title, 26, y + 20, largeBoldFont, false);
        kAdd(B_CARD + i, "", 12, y + 8, W - 24, 46);
        y -= 12;
      }
      backButton();
      break;
    case S_CARD:
      kTitle(aid[card].title, "");
      list(&aid[card], KTITLE + 10, H - 80, false);
      backButton();
      button(B_CALL, "Call 112", W - 138, H - 42, 130, true);
      break;
    case S_CPR:
      kTitle("Not breathing", "CPR");
      if (!beating) {
        list(&cpr, KTITLE + 10, H - 80, false);
        backButton();
        button(B_BEAT, "Start beat", W - 138, H - 42, 130, true);
      } else {
        drawBeat();
        button(B_BREATH, breaths ? "No breaths" : "With breaths", 8, H - 42, 160, false);
        button(B_BEAT, "Stop", W - 138, H - 42, 130, true);
      }
      break;
    case S_SPOT:
      kTitle(s->name, "");
      y = KTITLE + 14;
      kText("What is it?", 14, y, boldFont, false);
      big(B_HURT, "It hurts", "A few questions, then what to do", y + 26);
      big(B_STIFF, "It is stiff", "Warning signs, then gentle stretches", y + 92);
      big(B_TRAIN, "Keep it moving", "Straight to the stretches", y + 158);
      backButton();
      break;
    case S_NOW: case S_TODAY: case S_SOON: {
      const Card *c = screen == S_NOW ? &s->now : screen == S_TODAY ? &s->today : &s->soon;
      kTitle(s->name, "warning signs");
      kText(c->title, 14, KTITLE + 8, largeBoldFont, false);
      list(c, KTITLE + 40, H - 80, true);
      backButton();
      button(B_YES, "Yes", 96, H - 42, 120, false);
      button(B_NO, "No, none", W - 178, H - 42, 170, true);
      break;
    }
    case S_CALL:
      kTitle("Get help now", "");
      kFrame(14, KTITLE + 16, W - 28, 180, 5);
      kTextC("Call", W / 2, KTITLE + 30, largeBoldFont);
      kDigits("112", W / 2, KTITLE + 64, 62, 108, 15);
      y = KTITLE + 210;
      y += wrap("Say where you are, what happened and what you see. Do not drive yourself.", 14, y, W - 28, stdFont, true) + 10;
      for (i = 0; i < NCOUNTRY; i++) if (!StrCompare(country_, country[i].name)) {
        StrPrintF(t, "Travel lists for %s: %s", country[i].name, country[i].sos);
        wrap(t, 14, y, W - 28, boldFont, true);
      }
      backButton();
      if (otherApp('Kemg', false)) button(B_PASS, "Emergency pass", W - 188, H - 42, 180, true);
      break;
    case S_RESULT: {
      const char *head = result == R_TODAY ? "See a doctor today" : result == R_DOCTOR ? "Book a doctor" : "Look after it at home";
      kTitle(s->name, "what to do");
      kFrame(12, KTITLE + 10, W - 24, 46, 3);
      kTextC(head, W / 2, KTITLE + 22, largeBoldFont);
      y = KTITLE + 70;
      if (result == R_TODAY)
        y += wrap("Call your practice today. Outside its hours in Germany: 116117. In the UK: 111.", 14, y, W - 28, stdFont, true) + 10;
      else if (result == R_DOCTOR)
        y += wrap("Make an appointment in the next days. Until then the tips may help.", 14, y, W - 28, stdFont, true) + 10;
      else y += wrap("You said no to all the warning signs. See a doctor if that changes, or if you are not sure.", 14, y, W - 28, stdFont, true) + 10;
      wrap("It gets much worse, or a warning sign appears: call 112.", 14, y, W - 28, boldFont, true);
      backButton();
      button(B_CARE, result == R_TODAY ? "Until then" : "What helps", W - 168, H - 42, 160, true);
      break;
    }
    case S_CARE:
      kTitle(s->name, "what helps");
      list(&s->care, KTITLE + 10, H - 80, true);
      backButton();
      button(B_MOVE, "Stretches", W - 148, H - 42, 140, true);
      break;
    case S_MOVE: {
      const Move *m = &move[s->first + mv];
      StrPrintF(t, "%d / %d", mv + 1, s->nex);
      kTitle(m->name, t);
      picture(m->pic, W / 2, KTITLE + 10);
      y = KTITLE + 122;
      y += wrap(m->how, 14, y, W - 28, stdFont, true) + 6;
      StrPrintF(t, "%d", left ? left : m->hold);
      kDigits(t, W / 2, H - 158, 40, 66, 10);
      StrPrintF(t, "%s side, %d of %d - stop if it hurts more", side ? "Right" : "Left", rep + 1, m->reps);
      kTextC(t, W / 2, H - 76, boldFont);
      backButton();
      button(B_GO, left ? "Stop" : "Hold", 100, H - 42, 130, true);
      if (mv + 1 < s->nex) button(B_NEXT, "Next", W - 98, H - 42, 90, false);
      break;
    }
  }
}

static void go(UInt8 next) {
  if (nhist < sizeof(hist)) hist[nhist++] = screen;
  screen = next;
  from = 0;
  draw();
}
static void back(void) {
  beating = false; left = 0; from = 0;
  screen = nhist ? hist[--nhist] : S_MAP;
  draw();
}

// after "No" (or for an empty list) on to the next, milder question
static void onward(void) {
  const Spot *s = &spot[sp];
  if (stiff && (screen == S_TODAY || (screen == S_NOW && !s->today.title))) { mv = side = rep = 0; go(S_CARE); }
  else if (screen == S_NOW && s->today.title) go(S_TODAY);
  else if (screen == S_NOW || screen == S_TODAY) go(S_SOON);
  else { result = R_HOME; go(S_RESULT); }
}

static void startHold(void) {
  left = move[spot[sp].first + mv].hold;
  due = TimGetTicks() + SysTicksPerSecond();
}

static void press(UInt16 id) {
  switch (id) {
    case B_BACK: back(); return;
    case B_AID: go(S_AID); return;
    case B_CALL: beating = false; go(S_CALL); return;
    case B_PASS: otherApp('Kemg', true); return;
    case B_CPR: go(S_CPR); return;
    case B_YES:
      if (screen == S_NOW) go(S_CALL);
      else { result = screen == S_TODAY ? R_TODAY : R_DOCTOR; go(S_RESULT); }
      return;
    case B_NO: onward(); return;
    case B_HURT: stiff = false; go(S_NOW); return;
    case B_STIFF: stiff = true; go(S_NOW); return;
    case B_TRAIN: mv = side = rep = 0; go(S_MOVE); return;
    case B_CARE: go(S_CARE); return;
    case B_MOVE: mv = side = rep = 0; go(S_MOVE); return;
    case B_MORE: from += shown; break;
    case B_GO: if (left) left = 0; else startHold(); break;
    case B_NEXT: mv++; side = rep = 0; left = 0; break;
    case B_BEAT: beating = !beating; if (beating) startBeat(); break;
    case B_BREATH: breaths = !breaths; startBeat(); break;
    default:
      if (id >= B_CARD) { card = id - B_CARD; go(S_CARD); return; }
      if (id >= B_SPOT) { sp = id - B_SPOT; go(S_SPOT); return; }
      return;
  }
  draw();
}

static void tick(void) {
  if (beating) {
    EvtResetAutoOffTimer();
    beatAt(TimGetTicks());
    drawBeat();
  } else if (left) {
    EvtResetAutoOffTimer();
    due += SysTicksPerSecond();
    if (!--left) {               // held: the other side, then the next repetition
      SndPlaySystemSound(sndInfo);
      if (side) { side = 0; if (++rep >= move[spot[sp].first + mv].reps) rep = 0; } else side = 1;
    }
    draw();
  }
}

static Int32 nextWait(void) {
  UInt32 now = TimGetTicks();
  if (!beating && !left) return evtWaitForever;
  return due > now ? (Int32)(due - now) : 1;
}

static Boolean handler(EventType *e) {
  switch (e->eType) {
    case frmOpenEvent: FrmDrawForm(FrmGetActiveForm()); draw(); return true;
    case frmUpdateEvent: case winDisplayChangedEvent: draw(); return true;
    case penDownEvent: {
      KButton *b = kHit(e->screenX, e->screenY);
      if (!b) return false;
      press(b->id);
      return true;
    }
    default: return false;
  }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 err;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  readCountry();
  screen = S_MAP; nhist = 0; beating = false; left = 0;
  FrmGotoForm(MainForm);
  do {
    kGetEvent(&e, nextWait());
    if ((beating || left) && TimGetTicks() >= due && !kMenuOpen()) tick();
    if (e.eType == nilEvent) continue;
    if (kMenuOpen()) { if (SysHandleEvent(&e) || kMenu(&e)) continue; }
    else {
      if (SysHandleEvent(&e)) continue;
      if (e.eType == menuEvent) { if (e.data.menu.itemID == aboutCmd) { kAlert(AboutAlert); draw(); } continue; }
      if (MenuHandleEvent(NULL, &e, &err)) continue;
    }
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetActiveForm(frm);
      FrmSetEventHandler(frm, handler);
      continue;
    }
    FrmDispatchEvent(&e);
  } while (e.eType != appStopEvent);
  FrmCloseAllForms();
  return 0;
}
