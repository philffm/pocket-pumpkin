// Synergy: an office career in meetings, mails and coffee, for PumpkinOS on Kindle.
// The day planner (9:00 to 17:00) is the main screen. Meetings you attend become turn-based fights against
// the meeting's host; declining costs Karma. Mails pile up in the inbox, each with three replies.
// Energy at 0 sends you home early. On Fridays, enough Impact gets you promoted: Intern to VP of Synergy.
#include "resource.h"
#include "common.h"

#define CREATOR 'SnrG'
#define SLOTS   16          // half hours from 9:00 to 17:00
#define MAXMAIL 8
#define ROWH    12

static const char *levels[] = { "Intern", "Junior Associate", "Associate", "Senior Associate", "Manager",
  "Senior Manager", "Director", "VP of Synergy" };
#define NLEVELS 8
static const UInt8 needed[NLEVELS] = { 8, 12, 16, 20, 26, 32, 40, 255 };   // Impact for the next level

// ------------------------------------------------------------------ meetings
typedef struct { const char *title, *host, *hostLine; UInt8 minutes; } Meeting;
static const Meeting meetings[] = {
  { "Stand-up (that sits down)", "Scrum Master", "\"Let's go round the room.\"", 30 },
  { "Quick sync", "Head of Alignment", "\"Let's level-set.\"", 45 },
  { "Alignment on alignment", "Head of Alignment", "\"Are we aligned on being aligned?\"", 60 },
  { "Deck review v17", "Partner", "\"Can we make the logo bigger?\"", 60 },
  { "Brainstorm: no bad ideas", "Innovation Lead", "\"Let's blue-sky this.\"", 45 },
  { "Town hall", "CEO", "\"We are a family.\"", 60 },
  { "1:1 with your manager", "Your manager", "\"So, how are we feeling?\"", 30 },
  { "Workshop: Post-its", "Agile Coach", "\"Everyone grab a Sharpie.\"", 60 },
  { "Budget call", "Controller", "\"Let's double-click on the numbers.\"", 45 },
  { "Sync about the sync", "Program Manager", "\"Just a quick one.\"", 30 },
  { "Webinar: Thought leadership", "Growth Hacker", "\"Let's disrupt disruption.\"", 60 },
  { "Offsite: Culture of trust", "Chief Happiness Officer", "\"Fall backwards, we catch you.\"", 60 },
  { "AMA with the founder", "Founder", "\"No question is too hard (submit in Slack).\"", 45 },
  { "Kickoff: Project Phoenix", "Transformation Lead", "\"This time it is different.\"", 60 },
  { "Quarterly all-hands", "Chief of Staff", "\"Great numbers! (Not shown.)\"", 45 } };
#define NMEET (sizeof(meetings) / sizeof(meetings[0]))
static const char *fillers[] = { "Deep work (ha)", "Inbox zero attempt", "Lunch at desk", "Expense report",
  "Update the tracker", "Coffee machine chat", "Write a LinkedIn post", "Accept 40 connections" };
#define NFILL (sizeof(fillers) / sizeof(fillers[0]))

// ------------------------------------------------------------------ mails
typedef struct { const char *from, *subject, *body; const char *reply[3]; Int8 energy[3], karma[3], impact[3]; } Mail;
static const Mail mails[] = {
  { "Jens", "Per my last email...", "\"As discussed, could you also own this? Asking for a friend (me).\"",
    { "Happy to help!", "Let's take this offline.", "Reply-all with a GIF." }, { -20, -2, -5 }, { 2, -1, 0 }, { 2, 0, 1 } },
  { "IT", "Password expires today", "\"Your new password must not be one of your last 24 passwords.\"",
    { "Summer2026!", "Call the helpdesk.", "Ignore it." }, { -3, -12, 0 }, { 0, 1, -1 }, { 0, 0, -1 } },
  { "Kim (HR)", "Mandatory fun on Friday", "\"Bowling at 18:00. Attendance is optional but noted.\"",
    { "Can't wait!", "I have a conflict.", "Propose karaoke." }, { -10, 0, -15 }, { 2, -2, 3 }, { 1, 0, 1 } },
  { "Head of Alignment", "Re: Re: Fwd: Quick question", "\"Looping in 14 people for visibility.\"",
    { "+1", "Remove me from this thread.", "Write a 2-page answer." }, { -2, -4, -25 }, { 0, -1, 1 }, { 0, 0, 3 } },
  { "CEO", "We are a family", "\"Bonuses are paused. Pizza in the kitchen at 12:00.\"",
    { "Go get pizza.", "Update your CV.", "Thank the CEO." }, { 10, -8, -2 }, { 0, 0, 1 }, { 0, -1, 1 } },
  { "Facilities", "The coffee machine is broken", "\"A technician is coming on Thursday (next month).\"",
    { "Bring your own.", "Start a petition.", "Cry quietly." }, { -4, -8, 3 }, { 0, 2, 0 }, { 0, 1, 0 } },
  { "Your manager", "Got 5 minutes?", "\"Nothing bad. Just want to chat. Now?\"",
    { "Sure!", "In 5 minutes.", "Pretend you didn't see it." }, { -12, -6, 0 }, { 1, 0, -2 }, { 2, 1, -1 } },
  { "Recruiter", "Exciting opportunity", "\"A fast-paced start-up is looking for a rockstar ninja.\"",
    { "Tell me more.", "Not now.", "Forward to your manager." }, { -5, 0, -3 }, { 0, 0, -3 }, { 1, 0, 0 } },
  { "Calendar", "Updated: Sync about the sync", "\"Moved to 7:30 to fit all time zones.\"",
    { "Accept.", "Decline.", "Accept and never go." }, { -15, 0, 0 }, { 1, -1, -2 }, { 1, 0, 0 } },
  { "Intern", "Can you review my deck?", "\"It's only 84 slides. No rush (by noon).\"",
    { "Review it all.", "Two quick comments.", "\"Looks great!\"" }, { -25, -8, 0 }, { 3, 1, -1 }, { 2, 1, 0 } },
  { "LinkedIn", "Congrats on your work anniversary!", "\"Celebrate with a post. 214 people already liked 'Happy birthday'.\"",
    { "Post a photo.", "Thank everyone.", "Mute the app." }, { -8, -5, 4 }, { 1, 2, 0 }, { 1, 1, -1 } },
  { "LinkedIn", "You appeared in 3 searches", "\"Recruiters are looking at you! (One is a bot selling SEO.)\"",
    { "Open to work!", "Update headline.", "Ignore." }, { -6, -8, 0 }, { 0, 0, 0 }, { -2, 2, 0 } },
  { "Former colleague", "Quick favour?", "\"Could you endorse my skills? I did yours (Excel, Synergy).\"",
    { "Endorse all 50.", "Endorse one.", "Endorse for 'Kayaking'." }, { -10, -3, -1 }, { 3, 1, 0 }, { 0, 0, 1 } },
  { "Someone you met once", "Let's connect!", "\"I help leaders unlock their potential. Pitch attached.\"",
    { "Accept.", "Accept, then mute.", "Report as spam." }, { -2, -2, -3 }, { 0, 0, -1 }, { 0, 0, 1 } },
  { "Marketing", "Please repost the post", "\"The company post needs likes by 9:00. Bring your family.\"",
    { "Like and share.", "Comment 'Great!'.", "Rate-limit yourself." }, { -4, -6, 0 }, { 1, 2, -1 }, { 1, 1, 0 } },
  { "Your manager", "Thrilled to announce", "\"I am thrilled to announce that I'm... staying. Please congratulate me.\"",
    { "Congratulations!", "Insightful.", "Never reply." }, { -3, -6, 0 }, { 2, 1, -3 }, { 1, 1, 0 } },
  { "Agile Coach", "Retro action items", "\"We have 61 action items. Last time we had 61 too.\"",
    { "Own three.", "Dot-vote.", "Hide the doc." }, { -15, -6, 2 }, { 2, 1, -2 }, { 2, 1, 0 } },
  { "Growth Hacker", "Funnel, not a pipe", "\"Can we align on top-of-mind, mid-funnel learnings? 3 min.\"",
    { "Book 3 min.", "Ask for a doc.", "Out of office." }, { -12, -4, 3 }, { 0, 1, 0 }, { 1, 1, -1 } },
  { "Finance", "Reminder: expense report", "\"Your lunch with the client (kebab, 6.50) needs 3 approvals.\"",
    { "Chase them.", "Pay it yourself.", "Eat cheaper." }, { -10, -2, 0 }, { 1, 0, 0 }, { 1, 0, -1 } } };
#define NMAIL (sizeof(mails) / sizeof(mails[0]))

// ------------------------------------------------------------------ state
typedef struct {
  UInt8 level, impact, day;      // day 1 = Monday of week 1
  Int8 karma;
  UInt8 energy, coffee, slot, over;
  UInt8 agenda[SLOTS];           // 0 = free, 1..NMEET = meeting, 100+ = filler
  UInt8 done[SLOTS];
  UInt8 inbox[MAXMAIL], ninbox;
  UInt16 meetingsWon, mailsAnswered;
} Game;
static Game g;
static Int16 selMail = -1;

static Int32 rnd(Int32 lo, Int32 hi) { return lo + (Int32)(SysRandom(0) % (UInt32)(hi - lo + 1)); }
static Int16 clampI(Int16 v, Int16 lo, Int16 hi) { return v < lo ? lo : v > hi ? hi : v; }
static const char *dayName(void) { static const char *d[] = { "Mon", "Tue", "Wed", "Thu", "Fri" }; return d[(g.day - 1) % 5]; }
static void slotTime(UInt8 s, char *out) { StrPrintF(out, "%u:%02u", 9 + s / 2, (s % 2) * 30); }

// ------------------------------------------------------------------ message cards (as in Mainhattan)
static const char *evButtons[3];
static char evText[400], evTitle[32];
static Int16 evChoice;

static Boolean EventHandler(EventType *e) {
  FormType *frm = FrmGetActiveForm();
  if (e->eType == frmOpenEvent) {
    FieldType *f = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, EventText));
    MemHandle h = MemHandleNew(StrLen(evText) + 1), old = FldGetTextHandle(f);
    UInt16 i;
    StrCopy(MemHandleLock(h), evText);
    MemHandleUnlock(h);
    FldSetTextHandle(f, h);
    if (old) MemHandleFree(old);
    FrmSetTitle(frm, evTitle);
    for (i = 0; i < 3; i++) {
      UInt16 idx = FrmGetObjectIndex(frm, EventB1 + i);
      if (evButtons[i]) { CtlSetLabel(FrmGetObjectPtr(frm, idx), evButtons[i]); FrmShowObject(frm, idx); }
      else FrmHideObject(frm, idx);
    }
    FrmDrawForm(frm);
    return true;
  }
  if (e->eType == ctlSelectEvent && e->data.ctlSelect.controlID >= EventB1 && e->data.ctlSelect.controlID <= EventB3)
    evChoice = e->data.ctlSelect.controlID - EventB1;
  return false;
}

static Int16 card(const char *title, const char *text, const char *b1, const char *b2, const char *b3) {
  FormType *frm = FrmInitForm(EventForm), *prev = FrmGetActiveForm();
  EventType e;
  StrNCopy(evTitle, title, 31); evTitle[31] = 0;
  StrNCopy(evText, text, 399); evText[399] = 0;
  evButtons[0] = b1; evButtons[1] = b2; evButtons[2] = b3;
  evChoice = 0;
  FrmSetActiveForm(frm);
  FrmSetEventHandler(frm, EventHandler);
  MemSet(&e, sizeof(e), 0);
  e.eType = frmOpenEvent;
  EventHandler(&e);
  FrmDoDialog(frm);
  FrmDeleteForm(frm);
  FrmSetActiveForm(prev);
  return evChoice;
}

// ------------------------------------------------------------------ the day
static void newDay(void) {
  UInt8 s, n;
  MemSet(g.agenda, sizeof(g.agenda), 0);
  MemSet(g.done, sizeof(g.done), 0);
  g.slot = 0; g.energy = 100; g.coffee = 3;
  n = (UInt8)rnd(5, 8);   // meetings today, more as you climb
  if (g.level >= 4) n += 2;
  while (n) {
    s = (UInt8)rnd(0, SLOTS - 1);
    if (!g.agenda[s] && s != 6) { g.agenda[s] = (UInt8)rnd(1, NMEET); n--; }
  }
  g.agenda[6] = 100 + 2;   // 12:00 lunch at desk
  for (s = 0; s < SLOTS; s++) if (!g.agenda[s] && SysRandom(0) % 3 == 0) g.agenda[s] = (UInt8)(100 + rnd(0, NFILL - 1));
}

static void newCareer(void) {
  MemSet(&g, sizeof(g), 0);
  g.day = 1;
  newDay();
}

static void addMail(void) {
  if (g.ninbox < MAXMAIL) g.inbox[g.ninbox++] = (UInt8)rnd(0, NMAIL - 1);
}

static void endDay(Boolean early) {
  char t[300];
  Boolean isFriday = (g.day % 5) == 0;
  StrPrintF(t, "%s %s.\n\nImpact %u of %u for %s. Karma %d.",
    early ? "Out of energy: you went home early on" : "That's it for", dayName(), g.impact, needed[g.level],
    g.level + 1 < NLEVELS ? levels[g.level + 1] : "the top", g.karma);
  card(early ? "Home early" : "17:00", t, "OK", NULL, NULL);
  if (isFriday) {
    if (g.level + 1 < NLEVELS && g.impact >= needed[g.level] && g.karma >= -2) {
      g.level++; g.impact = 0;
      StrPrintF(t, "Performance review: you are now %s!%s", levels[g.level],
        g.level == NLEVELS - 1 ? "\n\nYou made it. Nobody knows what you do, which is the point." : "");
      card("Promotion", t, "Yay", NULL, NULL);
      if (g.level == NLEVELS - 1) g.over = 1;
    } else {
      StrPrintF(t, "Performance review: \"Meets expectations.\" You stay %s.%s", levels[g.level],
        g.karma < -2 ? " (Your Karma came up.)" : "");
      card("Review", t, "OK", NULL, NULL);
    }
  }
  g.day++;
  newDay();
}

static void nextSlot(void) {
  g.slot++;
  if (SysRandom(0) % 100 < 45) addMail();
  if (g.energy == 0) { endDay(true); return; }
  if (g.slot >= SLOTS) endDay(false);
}

static void tire(Int16 by) { g.energy = (UInt8)clampI((Int16)g.energy - by, 0, 100); }

// ------------------------------------------------------------------ main form: the planner
static Coord listY;

static void meter(const char *label, Int16 v, Int16 max, Coord y, const char *right) {
  RectangleType r;
  Coord x = 46, w = gW - x - 40, fill = (Coord)((Int32)w * clampI(v, 0, max) / max);
  G_Text(label, 2, y, boldFont, false);
  RctSetRectangle(&r, x, y + 2, w, 7);
  WinDrawRectangleFrame(simpleFrame, &r);
  if (fill > 0) { RctSetRectangle(&r, x, y + 2, fill, 7); WinDrawRectangle(&r, 0); }
  G_Text(right, gW - 3 - G_TextW(right, stdFont), y, stdFont, false);
}

static void drawPlanner(void) {
  FormType *frm = FrmGetActiveForm();
  char t[40], tm[8];
  UInt8 s;
  RectangleType r;
  Coord y;
  G_FitForm();
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, DeclineBtn), 39, gH - 13);
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, CoffeeBtn), 81, gH - 13);
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, InboxBtn), 119, gH - 13);
  G_Clear();
  slotTime(g.slot, tm);
  StrPrintF(t, "%s %s", dayName(), tm);
  G_Text(t, gW - 3 - G_TextW(t, boldFont), 1, boldFont, false);
  StrPrintF(t, "%u", g.energy); meter("Energy", g.energy, 100, 14, t);
  StrPrintF(t, "%u left", g.coffee); meter("Coffee", g.coffee, 3, 25, t);
  StrPrintF(t, "%s%d", g.karma > 0 ? "+" : "", g.karma); meter("Karma", g.karma + 10, 20, 36, t);
  StrPrintF(t, "%s, week %u", levels[g.level], (g.day - 1) / 5 + 1);
  G_Text(t, 2, 48, boldFont, false);
  StrPrintF(t, "%u/%u", g.impact, needed[g.level]);
  G_Text(t, gW - 3 - G_TextW(t, stdFont), 48, stdFont, false);
  RctSetRectangle(&r, 2, 60, gW - 4, 1);
  WinDrawRectangle(&r, 0);
  listY = 62;
  y = listY;
  for (s = g.slot; s < SLOTS && y + ROWH <= gH - 15; s++) {
    const char *what = g.agenda[s] == 0 ? "" : g.agenda[s] >= 100 ? fillers[g.agenda[s] - 100] : meetings[g.agenda[s] - 1].title;
    Coord x;
    slotTime(s, tm);
    G_Text(tm, 2, y, s == g.slot ? boldFont : stdFont, false);
    G_Text(what, 34, y, g.agenda[s] && g.agenda[s] < 100 ? boldFont : stdFont, false);
    if (g.agenda[s] && g.agenda[s] < 100) {
      RctSetRectangle(&r, gW - 24, y + 1, 21, 10);
      WinDrawRectangleFrame(roundFrame, &r);
      G_Text("mtg", gW - 22, y, stdFont, false);
    }
    for (x = 2; x < gW - 2; x += 2) WinDrawPixel(x, y + ROWH - 1);
    if (s == g.slot) { RctSetRectangle(&r, 0, y - 1, gW, ROWH); WinInvertRectangle(&r, 0); }
    y += ROWH;
  }
  if (g.ninbox) {
    StrPrintF(t, "Inbox (%u)", g.ninbox);
    CtlSetLabel(FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, InboxBtn)), g.ninbox > 9 ? "Inbox!" : "Inbox");
  }
  if (g.over) G_Text("Career complete. Menu: New career.", 2, y + 2, boldFont, false);
}

// width-wrapped text, breaking at spaces; returns the y after the last line
static Coord wrapText(const char *p, Coord x, Coord y, Coord w, Coord maxY) {
  FntSetFont(stdFont);
  while (*p && y < maxY) {
    Int16 len = StrLen(p), cw = w, n;
    Boolean fits;
    const char *nl = StrChr(p, '\n');
    if (nl && nl - p < len) len = (Int16)(nl - p);
    n = len;
    FntCharsInWidth(p, &cw, &n, &fits);
    if (n < len) { Int16 k = n; while (k > 0 && p[k] != ' ') k--; if (k > 0) n = k; }
    WinDrawChars(p, n, x, y);
    p += n;
    while (*p == ' ' || *p == '\n') { if (*p == '\n' && n == len) { p++; break; } p++; }
    y += 11;
  }
  return y;
}

// ------------------------------------------------------------------ meeting fights
static UInt8 fightMeeting;
static Int16 minutesLeft, minutesTotal;
static char fightLog[160];

static void drawFight(void) {
  const Meeting *m = &meetings[fightMeeting - 1];
  char t[40];
  G_FitForm();
  G_Clear();
  G_Text("A wild", 2, 14, stdFont, false);
  G_Text(m->host, 2, 25, largeBoldFont, false);
  G_Text(m->hostLine, 2, 40, stdFont, false);
  StrPrintF(t, "%d min", minutesLeft); meter("Meeting", minutesLeft, minutesTotal, 54, t);
  StrPrintF(t, "%u", g.energy); meter("Energy", g.energy, 100, 65, t);
  { RectangleType r; RctSetRectangle(&r, 2, 78, gW - 4, 1); WinDrawRectangle(&r, 0); }
  wrapText(fightLog, 3, 81, gW - 6, 115);
}

static Boolean fightTurn(UInt16 move) {   // true when the fight is over
  static const char *bossMoves[] = { "shares their screen", "says \"Let's take a step back\"", "asks \"Any questions?\"",
    "says \"Let's level-set\"", "goes through the agenda again" };
  const Meeting *m = &meetings[fightMeeting - 1];
  char me[80], boss[100];
  Int16 b = (Int16)rnd(0, 4);
  switch (move) {
    case 0: minutesLeft -= 10; tire(5); StrCopy(me, "You circle back. -10 min."); break;
    case 1: minutesLeft -= 15; tire(12); g.karma = (Int8)clampI(g.karma + 1, -10, 10); StrCopy(me, "You synergize. Super effective: -15 min."); break;
    case 2:
      g.energy = (UInt8)clampI(g.energy + 6, 0, 100); minutesLeft -= 3;
      if (SysRandom(0) % 100 < 30) { g.karma = (Int8)clampI(g.karma - 2, -10, 10); StrCopy(me, "On mute... \"Can you hear us?\" They could not. Karma -2."); }
      else StrCopy(me, "You go on mute and breathe. Energy +6.");
      break;
    default:
      if (minutesLeft <= 20 || g.karma >= 3) { minutesLeft = 0; StrCopy(me, "\"Sorry, hard stop.\" It works."); }
      else { g.karma = (Int8)clampI(g.karma - 2, -10, 10); StrCopy(me, "\"Hard stop?\" Too early. Karma -2."); }
      break;
  }
  if (minutesLeft > 0) {
    switch (b) {
      case 0: tire(8); break;
      case 1: minutesLeft += 10; break;
      case 2: tire(4); break;
      case 3: minutesLeft += 5; break;
      default: tire(6); break;
    }
    if (minutesLeft > minutesTotal) minutesLeft = minutesTotal;
    StrPrintF(boss, "%s %s.", m->host, bossMoves[b]);
  } else boss[0] = 0;
  StrPrintF(fightLog, "%s\n%s", me, boss);
  if (minutesLeft <= 0) {
    UInt8 gain = (UInt8)rnd(2, 4);
    g.impact += gain; g.meetingsWon++;
    StrPrintF(fightLog, "%s\nThe meeting ends early! Impact +%u.", me, gain);
    return true;
  }
  if (g.energy == 0) {
    g.impact = g.impact > 2 ? g.impact - 2 : 0;
    StrPrintF(fightLog, "%s\nYou fell asleep with the camera on. Impact -2.", me);
    return true;
  }
  return false;
}

static Boolean BattleHandler(EventType *e) {
  switch (e->eType) {
    case frmOpenEvent: case frmUpdateEvent: case winDisplayChangedEvent:
      drawFight();
      return true;
    case ctlSelectEvent:
      if (e->data.ctlSelect.controlID >= Move1 && e->data.ctlSelect.controlID <= Move4) {
        Boolean over = fightTurn(e->data.ctlSelect.controlID - Move1);
        drawFight();
        if (over) {
          card("Meeting over", fightLog, "OK", NULL, NULL);
          g.done[g.slot] = 1;
          nextSlot();
          FrmGotoForm(MainForm);
        }
        return true;
      }
      break;
    default:
      break;
  }
  return false;
}

static void linkedinPost(void) {   // a filler slot: write a post, hope for likes
  static const char *tone[3] = { "Humble-brag", "Hot take", "Gratitude" };
  char t[200];
  Int16 k = card("New post", "What do you post?\n\nA humble-brag, a hot take, or a story about gratitude (with a stock photo of a mountain).", tone[0], tone[1], tone[2]);
  Int32 likes = rnd(3, 40), roll = (Int32)(SysRandom(0) % 100);
  Int16 dk = 0, di = 0, de = -6;
  if (k == 0) { if (roll < 55) { likes *= 12; di = 2; dk = 0; StrPrintF(t, "\"Humbled and honoured.\" %ld likes, 9 comments saying 'Congrats!'. Impact +2.", likes); }
                else { dk = -1; StrPrintF(t, "%ld likes. A colleague comments: 'Wasn't that a team effort?' Karma -1.", likes); } }
  else if (k == 1) { if (roll < 35) { likes *= 40; di = 4; dk = 1; StrPrintF(t, "It went viral: %ld likes. Recruiters are calling. Impact +4, Karma +1.", likes); }
                else if (roll < 70) { dk = -3; de = -12; StrPrintF(t, "Backlash. 61 comments, 60 of them from strangers named Brad. Karma -3.", likes); }
                else StrPrintF(t, "%ld likes, and one from your mother.", likes); }
  else { likes *= 18; di = 1; dk = 2; de = 4; StrPrintF(t, "\"I lost everything. Then I found Excel.\" %ld likes, 3 tears. Karma +2, Impact +1.", likes); }
  g.impact = (UInt8)clampI((Int16)g.impact + di, 0, 250);
  g.karma = (Int8)clampI(g.karma + dk, -10, 10);
  tire(-de);
  card("Posted", t, "OK", NULL, NULL);
}

static void attend(void) {
  UInt8 a = g.agenda[g.slot];
  if (g.over) return;
  if (a && a < 100) {
    fightMeeting = a;
    minutesTotal = minutesLeft = meetings[a - 1].minutes;
    StrPrintF(fightLog, "%s. Pick your move.", meetings[a - 1].title);
    FrmGotoForm(BattleForm);
    return;
  }
  // a filler or a free slot: some work gets done
  if (a == 106) { linkedinPost(); nextSlot(); drawPlanner(); return; }
  if (a == 107) { tire(3); g.karma = (Int8)clampI(g.karma + 1, -10, 10); if (SysRandom(0) % 2) g.impact++; nextSlot(); drawPlanner(); return; }
  if (a == 102) { g.energy = (UInt8)clampI(g.energy + 15, 0, 100); }
  else { tire(6); if (SysRandom(0) % 2) g.impact++; }
  nextSlot();
  drawPlanner();
}

static void decline(void) {
  UInt8 a = g.agenda[g.slot];
  if (g.over) return;
  if (a && a < 100) {
    g.karma = (Int8)clampI(g.karma - 2, -10, 10);
    if (SysRandom(0) % 100 < 25) card("Oops", "Your manager was in that meeting. \"Missed you earlier!\" Karma -2 more.", "OK", NULL, NULL), g.karma = (Int8)clampI(g.karma - 2, -10, 10);
    g.energy = (UInt8)clampI(g.energy + 5, 0, 100);
  }
  nextSlot();
  drawPlanner();
}

static void coffee(void) {
  if (g.over) return;
  if (!g.coffee) { card("Coffee", "The machine is empty. Somebody took the last cup and didn't refill it. (It was you.)", "OK", NULL, NULL); return; }
  g.coffee--;
  g.energy = (UInt8)clampI(g.energy + 25, 0, 100);
  if (SysRandom(0) % 100 < 30) { g.karma = (Int8)clampI(g.karma + 1, -10, 10); card("Coffee", "Kitchen chat with the CFO. They liked your joke. Karma +1.", "OK", NULL, NULL); }
  nextSlot();
  drawPlanner();
}

static Boolean MainHandler(EventType *e) {
  switch (e->eType) {
    case frmOpenEvent: case frmUpdateEvent: case winDisplayChangedEvent:
      drawPlanner();
      return true;
    case ctlSelectEvent:
      switch (e->data.ctlSelect.controlID) {
        case NewButton: attend(); return true;
        case DeclineBtn: decline(); return true;
        case CoffeeBtn: coffee(); return true;
        case InboxBtn: selMail = -1; FrmGotoForm(InboxForm); return true;
      }
      break;
    case menuEvent:
      switch (e->data.menu.itemID) {
        case newCmd: if (FrmCustomAlert(AskAlert, "Start a new career as an Intern?", "", "") == 0) { newCareer(); drawPlanner(); } return true;
        case helpCmd: FrmAlert(HelpAlert); return true;
        case aboutCmd: FrmAlert(AboutAlert); return true;
      }
      break;
    default:
      break;
  }
  return false;
}

// ------------------------------------------------------------------ inbox
static void drawInbox(void) {
  FormType *frm = FrmGetActiveForm();
  RectangleType r;
  UInt16 i;
  Coord y = 15;
  G_FitForm();
  for (i = 0; i < 3; i++) {
    UInt16 idx = FrmGetObjectIndex(frm, MailR1 + i);
    FrmSetObjectPosition(frm, idx, 1 + i * 22, gH - 13);
    if (selMail >= 0) FrmShowObject(frm, idx); else FrmHideObject(frm, idx);
  }
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, MailBack), 74, gH - 13);
  G_Clear();
  if (!g.ninbox) { G_Text("Inbox zero. Enjoy it while it lasts.", 4, 30, boldFont, false); return; }
  for (i = 0; i < g.ninbox; i++) {
    const Mail *m = &mails[g.inbox[i]];
    Coord x;
    G_Text(m->from, 2, y, boldFont, false);
    G_Text(m->subject, 70, y, stdFont, false);
    for (x = 2; x < gW - 2; x += 2) WinDrawPixel(x, y + ROWH - 1);
    if ((Int16)i == selMail) { RctSetRectangle(&r, 0, y - 1, gW, ROWH); WinInvertRectangle(&r, 0); }
    y += ROWH;
  }
  if (selMail >= 0) {
    const Mail *m = &mails[g.inbox[selMail]];
    char line[60];
    y += 4;
    RctSetRectangle(&r, 2, y, gW - 4, gH - 16 - y);
    WinDrawRectangleFrame(roundFrame, &r);
    y = wrapText(m->body, 6, y + 2, gW - 12, gH - 50);
    for (i = 0; i < 3; i++) {
      StrPrintF(line, "%u. %s", i + 1, m->reply[i]);
      G_Text(line, 6, y + 1 + i * 11, i == 0 ? stdFont : stdFont, false);
    }
  }
}

static void answer(UInt16 k) {
  const Mail *m = &mails[g.inbox[selMail]];
  char t[160];
  UInt16 i;
  tire(-m->energy[k]);
  g.karma = (Int8)clampI(g.karma + m->karma[k], -10, 10);
  if (m->impact[k] >= 0) g.impact += m->impact[k]; else g.impact = g.impact > (UInt8)-m->impact[k] ? g.impact + m->impact[k] : 0;
  g.mailsAnswered++;
  StrPrintF(t, "\"%s\"\n\nEnergy %s%d, Karma %s%d, Impact %s%d.", m->reply[k],
    m->energy[k] >= 0 ? "+" : "", m->energy[k], m->karma[k] >= 0 ? "+" : "", m->karma[k], m->impact[k] >= 0 ? "+" : "", m->impact[k]);
  for (i = selMail; i + 1 < g.ninbox; i++) g.inbox[i] = g.inbox[i + 1];
  g.ninbox--;
  selMail = -1;
  card("Sent", t, "OK", NULL, NULL);
  if (g.energy == 0) { endDay(true); FrmGotoForm(MainForm); return; }
  drawInbox();
}

static Boolean InboxHandler(EventType *e) {
  switch (e->eType) {
    case frmOpenEvent: case frmUpdateEvent: case winDisplayChangedEvent:
      drawInbox();
      return true;
    case penDownEvent:
      if (e->screenY >= 15 && e->screenY < 15 + g.ninbox * ROWH) {
        selMail = (e->screenY - 15) / ROWH;
        drawInbox();
        return true;
      }
      break;
    case ctlSelectEvent:
      switch (e->data.ctlSelect.controlID) {
        case MailR1: case MailR2: case MailR3: if (selMail >= 0) answer(e->data.ctlSelect.controlID - MailR1); return true;
        case MailBack: FrmGotoForm(MainForm); return true;
      }
      break;
    default:
      break;
  }
  return false;
}

static Boolean AppHandleEvent(EventType *e) {
  if (e->eType == frmLoadEvent) {
    UInt16 id = e->data.frmLoad.formID;
    FormType *frm = FrmInitForm(id);
    FrmSetActiveForm(frm);
    FrmSetEventHandler(frm, id == MainForm ? MainHandler : id == InboxForm ? InboxHandler : BattleHandler);
    return true;
  }
  return false;
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  Err err;
  UInt16 size = sizeof(g);
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  SysRandom(TimGetSeconds());
  if (PrefGetAppPreferences(CREATOR, 0, &g, &size, true) == noPreferenceFound || size != sizeof(g) || g.day == 0) {
    newCareer();
    addMail(); addMail();
  }
  FrmGotoForm(MainForm);
  do {
    EvtGetEvent(&e, evtWaitForever);
    if (SysHandleEvent(&e)) continue;
    if (MenuHandleEvent(NULL, &e, &err)) continue;
    if (AppHandleEvent(&e)) continue;
    FrmDispatchEvent(&e);
  } while (e.eType != appStopEvent);
  PrefSetAppPreferences(CREATOR, 0, 1, &g, sizeof(g), true);
  FrmCloseAllForms();
  return 0;
}
