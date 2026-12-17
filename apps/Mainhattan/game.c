// Mainhattan: Dope Wars in Frankfurt am Main, for PumpkinOS on Kindle.
// 30 days to pay back the Kredithai and get rich, trading between six districts. Two sets of goods:
// Frankfurt (Ebbelwoi, Grie Soss, Handkaes, Bembel, Messe tickets, Bitcoin ...) or the classic list.
// Text is Windows-1252 (Palm): umlauts are written as octal escapes.
// Beyond trading (design "More games"): jobs with a deadline (deliver goods to a district by a day, for a
// premium; take, haggle or turn them down), a reputation of 0 to 5 stars that grows with jobs done and shrinks
// with jobs missed (a good name means fewer checks), and tips that may or may not be true.
#include "resource.h"
#include "common.h"
#include "art.h"   // the characters and the goods as 1-bit pictures (tools/mainhattan_art)

#define CREATOR 'FfmW'
#define DAYS    30
#define NLOC    6
#define MAXG    12
#define START_CASH 2000L
#define START_DEBT 5500L
#define START_BAG  100
#define ROWH    11

typedef struct { const char *name; Int32 lo, hi; } Good;
static const Good ffm[] = {
  { "Bitcoin", 15000, 29000 }, { "Messe-Ticket", 5000, 13000 }, { "Eintracht-Trikot", 1000, 4400 },
  { "Bembel", 480, 1280 }, { "Bethm\344nnchen", 220, 700 }, { "Grie So\337", 90, 250 },
  { "Frankfurter W\374rstchen", 40, 120 }, { "Handk\344s", 10, 60 }, { "Ebbelwoi", 1, 6 } };
static const Good classic[] = {
  { "Cocaine", 15000, 29000 }, { "Heroin", 5500, 13000 }, { "Acid", 1000, 4400 }, { "MDA", 1500, 4400 },
  { "PCP", 1000, 2500 }, { "Shrooms", 630, 1300 }, { "Opium", 540, 1250 }, { "Hashish", 480, 1280 },
  { "Weed", 315, 890 }, { "Peyote", 220, 700 }, { "Speed", 90, 250 }, { "Ludes", 11, 60 } };
static const char *loc[NLOC] = { "Bahnhofsviertel", "Sachsenhausen", "Bornheim", "Westend", "H\366chst", "Flughafen" };
#define BANKLOC 3
#define SHARKLOC 0

#define NJOBS 3
typedef struct { UInt8 active, good, where, due; UInt16 qty; Int32 pay; const char *who; } Job;

typedef struct {
  UInt8 classic;            // goods set
  UInt8 day, where, over;
  Int32 cash, debt, bank;
  UInt16 bag;               // capacity
  UInt16 have[MAXG];
  Int32 price[MAXG];        // 0 = not sold here today
  Int32 paid[MAXG];         // average price paid, for the profit hint
  Int32 best[5];            // high scores (net worth)
  UInt8 bestDay[5];
  Job jobs[NJOBS];
  UInt8 rep;                // reputation, 0..5 stars
  UInt8 tip, tipTrue;       // a tip about good tip-1 for the next market, and whether it is right
} Game;
static Game g;
static UInt16 sel = 0xffff, top = 0;
static Coord listY, rowsShown;
static UInt16 shownIdx[MAXG], nShown;
static char *jetNames[NLOC];
static UInt16 jetMap[NLOC];

// ------------------------------------------------------------------ pictures
// A picture is runs of black pixels (see art.h). One picture pixel is one unit of the double coordinate system, so the
// pictures stay sharp on the Kindle's screen while the rest of the app draws in standard coordinates.
static void drawArtD(const UInt8 *a, Coord x, Coord y, Coord k) {   // x, y in double units, k: size of one picture pixel
  UInt16 prev = WinSetCoordinateSystem(kCoordinatesDouble);
  UInt8 h = a[1], r, q, n;
  const UInt8 *p = a + 2;
  RectangleType box;
  for (r = 0; r < h; r++) {
    n = *p++;
    for (q = 0; q < n; q++, p += 2) { RctSetRectangle(&box, x + p[0] * k, y + r * k, p[1] * k, k); WinDrawRectangle(&box, 0); }
  }
  WinSetCoordinateSystem(prev);
}
static const UInt8 hostOf[NLOC] = { 0, 2, 4, 1, 3, 5 };   // who stands in each district: shark, landlady, fan, banker, parakeet, fair visitor
static const char *charName[6] = { "Herr Haifisch", "Nadelstreifen", "Frau Bembel", "Sittich", "Der Fan", "Messegast" };
static const char *charRole[6] = { "the Kredithai", "the banker", "the landlady", "the parakeet", "Eintracht fan", "fair visitor" };
static const char *hostSay[NLOC] = { "", "Ebbelwoi? Always!", "Eintracht, Eintracht!", "Keep it safe with me.", "Psst. Tips cost money.", "The Messe is in town." };

static const Good *goods(void) { return g.classic ? classic : ffm; }
static UInt16 ngoods(void) { return g.classic ? 12 : 9; }
static UInt16 carried(void) { UInt16 i, n = 0; for (i = 0; i < MAXG; i++) n += g.have[i]; return n; }
static Int32 rnd(Int32 lo, Int32 hi) { return lo + (Int32)(SysRandom(0) % (UInt32)(hi - lo + 1)); }

static void money(Int32 v, char *out) {   // 12345 -> "12.345" with the euro sign
  char t[16], *p = t + 15;
  Boolean neg = v < 0;
  Int16 k = 0;
  UInt32 u = neg ? (UInt32)-v : (UInt32)v;
  *p = 0;
  do { if (k && k % 3 == 0) *--p = '.'; *--p = (char)('0' + u % 10); u /= 10; k++; } while (u);
  StrPrintF(out, "%s\200%s", neg ? "-" : "", p);
}

static void info(const char *a, const char *b, const char *c) { FrmCustomAlert(InfoAlert, a, b ? b : "", c ? c : ""); }

// ------------------------------------------------------------------ events (cards)
static const char *evButtons[3];
static char evText[300], evTitle[32];
static Int16 evChoice, evArt = -1;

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
    if (evArt >= 0) { drawArtD(artChars[evArt], 12, 34, 2); G_Text(charName[evArt], 60, 32, boldFont, false); G_Text(charRole[evArt], 60, 46, stdFont, false); }
    return true;
  }
  if (e->eType == ctlSelectEvent && e->data.ctlSelect.controlID >= EventB1 && e->data.ctlSelect.controlID <= EventB3) {
    evChoice = e->data.ctlSelect.controlID - EventB1;
    return false;   // FrmDoDialog returns
  }
  return false;
}

static Int16 cardArt(Int16 art, const char *title, const char *text, const char *b1, const char *b2, const char *b3) {
  FormType *frm = FrmInitForm(EventForm), *prev = FrmGetActiveForm();
  EventType e;
  StrNCopy(evTitle, title, 31); evTitle[31] = 0;
  StrNCopy(evText, text, 299); evText[299] = 0;
  evButtons[0] = b1; evButtons[1] = b2; evButtons[2] = b3;
  evChoice = 0;
  evArt = art;
  FrmSetActiveForm(frm);
  FrmSetEventHandler(frm, EventHandler);
  MemSet(&e, sizeof(e), 0);
  e.eType = frmOpenEvent;
  EventHandler(&e);
  FrmDoDialog(frm);
  FrmDeleteForm(frm);
  FrmSetActiveForm(prev);
  evArt = -1;
  return evChoice;
}
#define card(...) cardArt(-1, __VA_ARGS__)
static Int16 goodArt(UInt16 k) { return g.classic ? -1 : k == 1 ? 5 : k == 2 ? 4 : k == 8 || k == 7 ? 2 : k == 0 ? 1 : -1; }

// ------------------------------------------------------------------ game logic
static void newPrices(Boolean events) {
  UInt16 i, n = ngoods(), missing = g.classic ? (UInt16)rnd(2, 5) : (UInt16)rnd(0, 2);
  char t[200], a[20];
  for (i = 0; i < n; i++) g.price[i] = rnd(goods()[i].lo, goods()[i].hi);
  for (i = 0; i < missing; i++) g.price[rnd(0, n - 1)] = 0;
  if (!events) return;
  if (g.tip) {   // yesterday's tip
    UInt16 k = g.tip - 1;
    g.tip = 0;
    if (g.tipTrue) {
      g.price[k] = goods()[k].hi * rnd(3, 5);
      money(g.price[k], a);
      StrPrintF(t, "The tip was right: %s sells for %s.", goods()[k].name, a);
      cardArt(3, "Prices up", t, "OK", NULL, NULL);
      return;
    }
    cardArt(3, "The tip", "The tip was nothing. Prices are as usual.", "OK", NULL, NULL);
  }
  if (SysRandom(0) % 100 < 14) {   // a run on something: very high
    UInt16 k = (UInt16)rnd(0, n - 1);
    g.price[k] = goods()[k].hi * rnd(3, 5);
    money(g.price[k], a);
    if (!g.classic && k == 1) StrPrintF(t, "Messe in town! Everybody wants a Messe-Ticket. They go for %s.", a);
    else if (!g.classic && k == 2) StrPrintF(t, "Eintracht won the derby. Trikots sell for %s.", a);
    else if (!g.classic && k == 8) StrPrintF(t, "Sun's out in %s. Ebbelwoi goes for %s a Bembel.", loc[g.where], a);
    else if (g.classic) StrPrintF(t, "Cops raided a dealer at Konstablerwache. %s is scarce: %s.", goods()[k].name, a);
    else StrPrintF(t, "Everybody in %s wants %s: %s each.", loc[g.where], goods()[k].name, a);
    cardArt(goodArt(k), "Prices up", t, "OK", NULL, NULL);
  } else if (SysRandom(0) % 100 < 14) {   // a glut: very low
    UInt16 k = (UInt16)rnd(0, n - 1);
    g.price[k] = goods()[k].lo / rnd(3, 6);
    if (g.price[k] < 1) g.price[k] = 1;
    money(g.price[k], a);
    if (!g.classic && k == 0) StrPrintF(t, "Bitcoin crashed overnight. It's %s now.", a);
    else if (!g.classic && k == 7) StrPrintF(t, "A cheese truck tipped over on the Zeil. Handk\344s for %s.", a);
    else if (g.classic) StrPrintF(t, "A shipment of %s just landed at the Flughafen. Only %s.", goods()[k].name, a);
    else StrPrintF(t, "Too much %s in %s: %s each.", goods()[k].name, loc[g.where], a);
    cardArt(goodArt(k), "Prices down", t, "OK", NULL, NULL);
  }
}

static void loseGoods(UInt16 percent) {
  UInt16 i;
  for (i = 0; i < MAXG; i++) g.have[i] -= (UInt16)((UInt32)g.have[i] * percent / 100);
}

// ------------------------------------------------------------------ jobs
static const char *whoFfm[] = { "Tante Gerda from the Apfelwein festival", "A banker in the Westend", "The Eintracht fan club",
  "A hotel by the Messe", "The Kiosk at the Berger Straße", "A caterer at the Flughafen" };
static const char *whoClassic[] = { "A club owner", "A guy with a Porsche", "Some students", "A man in a suit", "A DJ", "A bartender" };

static Int16 jobArt(const Job *j) {   // who offered it: landlady, banker, fan, fair visitor ...
  static const Int8 who[6] = { 2, 1, 4, 5, 4, 5 };
  UInt16 i;
  if (g.classic) return -1;
  for (i = 0; i < 6; i++) if (j->who == whoFfm[i]) return who[i];
  return -1;
}
static UInt16 activeJobs(void) { UInt16 i, n = 0; for (i = 0; i < NJOBS; i++) if (g.jobs[i].active) n++; return n; }

static void jobText(Job *j, char *t) {
  char a[20];
  money(j->pay, a);
  StrPrintF(t, "%u %s to %s by day %u: %s", j->qty, goods()[j->good].name, loc[j->where], j->due, a);
}

static void offerJob(void) {
  UInt16 i, k;
  Job j;
  char t[220], a[20];
  Int16 c;
  for (i = 0; i < NJOBS && g.jobs[i].active; i++) ;
  if (i == NJOBS || g.day + 3 > DAYS) return;
  MemSet(&j, sizeof(j), 0);
  k = (UInt16)rnd(ngoods() / 3, ngoods() - 1);   // something you can carry enough of
  j.good = (UInt8)k;
  j.qty = (UInt16)(goods()[k].hi > 1000 ? rnd(2, 6) : goods()[k].hi > 200 ? rnd(5, 15) : rnd(15, 45));
  do j.where = (UInt8)rnd(0, NLOC - 1); while (j.where == g.where);
  j.due = (UInt8)(g.day + rnd(3, 6) > DAYS ? DAYS : g.day + rnd(3, 6));
  j.pay = (Int32)j.qty * goods()[k].hi * rnd(13, 18) / 10 + g.rep * 50L;
  j.who = g.classic ? whoClassic[SysRandom(0) % 6] : whoFfm[SysRandom(0) % 6];
  money(j.pay, a);
  StrPrintF(t, "%s needs %u %s in %s by day %u and pays %s.\n\nMiss it, and people will talk.", j.who, j.qty, goods()[k].name, loc[j.where], j.due, a);
  c = cardArt(jobArt(&j), "A job", t, "Take it", "Haggle", "No thanks");
  if (c == 1) {   // haggle: more money, or they walk away
    if (SysRandom(0) % 100 < 50 + g.rep * 6) { j.pay += j.pay / 4; money(j.pay, a); StrPrintF(t, "Deal: %s.", a); cardArt(jobArt(&j), "A job", t, "OK", NULL, NULL); c = 0; }
    else { cardArt(jobArt(&j), "A job", "They found someone cheaper.", "OK", NULL, NULL); return; }
  }
  if (c == 0) { j.active = 1; g.jobs[i] = j; }
}

// arriving somewhere: deliver what is due here; a job past its day is lost
static void checkJobs(void) {
  UInt16 i;
  char t[220], a[20];
  for (i = 0; i < NJOBS; i++) {
    Job *j = &g.jobs[i];
    if (!j->active) continue;
    if (g.day > j->due) {
      j->active = 0;
      if (g.rep) g.rep--;
      StrPrintF(t, "You missed the delivery of %u %s to %s. Word gets around.", j->qty, goods()[j->good].name, loc[j->where]);
      cardArt(jobArt(j), "Job lost", t, "OK", NULL, NULL);
      continue;
    }
    if (j->where == g.where && g.have[j->good] >= j->qty) {
      money(j->pay, a);
      StrPrintF(t, "Deliver %u %s here for %s?", j->qty, goods()[j->good].name, a);
      if (cardArt(jobArt(j), "Delivery", t, "Deliver", "Not yet", NULL) == 0) {
        g.have[j->good] -= j->qty;
        g.cash += j->pay;
        if (g.rep < 5) g.rep++;
        j->active = 0;
      }
    }
  }
}

static void jobsCard(void) {
  char t[400], l[120];
  UInt16 i;
  StrPrintF(t, "Reputation: %u of 5.\n\n", g.rep);
  for (i = 0; i < NJOBS; i++) if (g.jobs[i].active) { jobText(&g.jobs[i], l); StrCat(t, l); StrCat(t, "\n"); }
  if (!activeJobs()) StrCat(t, "No jobs. People offer them on the way; a good name pays more.");
  card("Jobs", t, "OK", NULL, NULL);
}

static void travelEvents(void) {
  char t[220], a[20];
  UInt16 r = (UInt16)(SysRandom(0) % 100);
  if (r < 3 + 2 * (6 - g.rep) && carried() > 0) {   // a check: rarer with a good name (5 % .. 15 %)
    Int32 fine = g.cash / 10 + 50;
    Int16 c;
    money(fine, a);
    if (g.classic) StrPrintF(t, "Zivilfahnder in %s! They want to see what's in your bag.\n\nRun (60%% chance) or pay %s?", loc[g.where], a);
    else StrPrintF(t, "The Ordnungsamt checks your Jutebeutel in %s.\n\nRun (60%% chance) or pay a %s fine?", loc[g.where], a);
    c = card(g.classic ? "Police!" : "Ordnungsamt!", t, "Run", "Pay", NULL);
    if (c == 0) {
      if (SysRandom(0) % 100 < 60) info("You got away through the U-Bahn.", NULL, NULL);
      else { loseGoods(40); info("Caught. They took a lot of your stuff.", NULL, NULL); }
    } else {
      if (g.cash >= fine) g.cash -= fine; else { loseGoods(25); g.cash = 0; info("Not enough cash: they took some goods instead.", NULL, NULL); }
    }
  } else if (r < 15 && g.cash > 100) {   // pickpocket
    Int32 lost = g.cash * rnd(10, 30) / 100;
    g.cash -= lost;
    money(lost, a);
    StrPrintF(t, "Pickpocket at the Hauptwache. %s gone.", a);
    card("Ouch", t, "OK", NULL, NULL);
  } else if (r < 20) {   // found something
    UInt16 k = (UInt16)rnd(ngoods() / 2, ngoods() - 1), n = (UInt16)rnd(3, 10);
    if (carried() + n <= g.bag) {
      g.have[k] += n;
      StrPrintF(t, "Someone left a bag on the S-Bahn. Inside: %u %s.", n, goods()[k].name);
      card("Lucky", t, "OK", NULL, NULL);
    }
  } else if (r < 26) {   // a bigger bag
    Int32 cost = rnd(150, 400);
    money(cost, a);
    StrPrintF(t, "A guy at the Kleinmarkthalle sells a bigger Jutebeutel: 20 more space for %s.", a);
    if (g.cash >= cost && card("Offer", t, "Buy", "No", NULL) == 0) { g.cash -= cost; g.bag += 20; }
  } else if (r < 42) {
    offerJob();
  } else if (r < 48 && !g.tip) {   // a tip
    UInt16 k = (UInt16)rnd(0, ngoods() - 1);
    Int32 cost = rnd(80, 300);
    money(cost, a);
    StrPrintF(t, g.classic ? "A guy at the Konstablerwache says %s will be in short supply tomorrow. The tip costs %s." :
                             "At the Trinkhalle someone whispers: tomorrow everybody wants %s. The tip costs %s.", goods()[k].name, a);
    if (g.cash >= cost && cardArt(3, "A tip", t, "Pay", "Ignore", NULL) == 0) {
      g.cash -= cost;
      g.tip = (UInt8)(k + 1);
      g.tipTrue = SysRandom(0) % 100 < 65;
    }
  }
}

static void scoreEnd(void) {
  Int32 net = g.cash + g.bank - g.debt;
  UInt16 i, j;
  char a[20], t[120];
  for (i = 0; i < 5; i++) if (net > g.best[i] || g.bestDay[i] == 0) break;
  if (i < 5) {
    for (j = 4; j > i; j--) { g.best[j] = g.best[j - 1]; g.bestDay[j] = g.bestDay[j - 1]; }
    g.best[i] = net; g.bestDay[i] = DAYS;
  }
  money(net, a);
  StrPrintF(t, "Day %u is over. Your net worth: %s.%s", DAYS, a, i == 0 ? "\n\nA new high score!" : i < 5 ? "\n\nIt made the high scores." : "");
  card("Game over", t, "OK", NULL, NULL);
  g.over = 1;
}

static void newGame(void) {
  UInt8 c = g.classic;
  Int32 best[5];
  UInt8 bestDay[5];
  MemMove(best, g.best, sizeof(best));
  MemMove(bestDay, g.bestDay, sizeof(bestDay));
  MemSet(&g, sizeof(g), 0);
  g.classic = c;
  MemMove(g.best, best, sizeof(best));
  MemMove(g.bestDay, bestDay, sizeof(bestDay));
  g.day = 1; g.where = SHARKLOC; g.cash = START_CASH; g.debt = START_DEBT; g.bag = START_BAG; g.rep = 3;
  newPrices(false);
  sel = 0xffff;
}

static void jet(UInt16 to) {
  g.where = (UInt8)to;
  g.day++;
  g.debt += g.debt / 10;
  g.bank += g.bank / 20;
  sel = 0xffff;
  top = 0;
  if (g.day > DAYS) { scoreEnd(); return; }
  newPrices(true);
  travelEvents();
  checkJobs();
}

// ------------------------------------------------------------------ drawing
static void placeButtons(void) {
  FormType *frm = FrmGetActiveForm();
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, SellButton), 31, gH - 13);
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, JetButton), 61, gH - 13);
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, MoneyButton), 89, gH - 13);
}

static void draw(void) {
  UInt16 i, n = ngoods(), r;
  char a[20], b[20], t[60];
  RectangleType box;
  FormType *frm = FrmGetActiveForm();
  G_FitForm();
  FrmSetTitle(frm, (char *)loc[g.where]);
  placeButtons();
  G_Clear();
  StrPrintF(t, "Day %u/%u", g.day > DAYS ? DAYS : g.day, DAYS);
  G_Text(t, gW - 3 - G_TextW(t, boldFont), 1, boldFont, false);
  money(g.cash, a); money(g.debt, b);
  StrPrintF(t, "Cash %s", a); G_Text(t, 2, 14, stdFont, false);
  StrPrintF(t, "Debt %s", b); G_Text(t, gW / 2 + 4, 14, stdFont, false);
  money(g.bank, a);
  StrPrintF(t, "Bank %s", a); G_Text(t, 2, 25, stdFont, false);
  StrPrintF(t, "%s %u/%u", g.classic ? "Coat" : "Beutel", carried(), g.bag); G_Text(t, gW / 2 + 4, 25, stdFont, false);
  {   // reputation as five small stars, and the jobs (tap the line for them)
    UInt16 k;
    G_Text("Rep", 2, 36, stdFont, false);
    for (k = 0; k < 5; k++) {
      Coord x = 22 + k * 9;
      RctSetRectangle(&box, x, 38, 7, 7);
      if (k < g.rep) WinDrawRectangle(&box, 2); else WinDrawRectangleFrame(roundFrame, &box);
    }
    StrPrintF(t, activeJobs() ? "Jobs: %u \273" : "No jobs", activeJobs());
    G_Text(t, gW / 2 + 4, 36, activeJobs() ? boldFont : stdFont, false);
  }
  RctSetRectangle(&box, 2, 48, gW - 4, 1);
  WinDrawRectangle(&box, 0);
  {   // who is here: a picture, the name and one line
    UInt8 hc = hostOf[g.where];
    drawArtD(artChars[hc], 4, 100, 1);
    G_Text(charName[hc], 30, 56, boldFont, false);
    if (g.where == SHARKLOC) { money(g.debt, a); StrPrintF(t, "You owe me %s.", a); G_Text(t, 30, 69, stdFont, false); }
    else G_Text(hostSay[g.where], 30, 69, stdFont, false);
    RctSetRectangle(&box, 2, 80, gW - 4, 1);
    WinDrawRectangle(&box, 0);
  }
  listY = 82;
  rowsShown = (gH - 15 - listY) / ROWH;
  nShown = 0;
  { UInt16 avail = 0, skip;
    for (i = 0; i < n; i++) if (g.price[i] || g.have[i]) avail++;
    if (top + rowsShown > avail) top = avail > rowsShown ? avail - rowsShown : 0;
    skip = top;
    if (avail > rowsShown) {   // more below or above: the dock's up/down scrolls
      StrPrintF(t, "%u-%u of %u", top + 1, top + rowsShown, avail);
      G_Text(t, gW - 3 - G_TextW(t, stdFont), gH - 12, stdFont, false);
    }
  for (i = 0; i < n && nShown < rowsShown; i++) {
    Coord y = listY + nShown * ROWH, x;
    if (!g.price[i] && !g.have[i]) continue;   // not sold here and you have none
    if (skip) { skip--; continue; }
    shownIdx[nShown] = i;
    if (!g.classic) { const UInt8 *ic = artGoods[i]; drawArtD(ic, 4 + (24 - ic[0]) / 2, 2 * y - 2 + (22 - ic[1]) / 2, 1); }
    G_Text(goods()[i].name, g.classic ? 2 : 15, y, stdFont, false);
    if (g.price[i]) { money(g.price[i], a); G_Text(a, gW - 30 - G_TextW(a, stdFont), y, stdFont, false); }
    else G_Text("-", gW - 36, y, stdFont, false);
    if (g.have[i]) { StrPrintF(a, "%u", g.have[i]); G_Text(a, gW - 3 - G_TextW(a, boldFont), y, boldFont, false); }
    for (x = 2; x < gW - 2; x += 2) WinDrawPixel(x, y + ROWH - 1);
    if (sel == i) { RctSetRectangle(&box, 0, y - 1, gW, ROWH); WinInvertRectangle(&box, 0); }
    nShown++;
  } }
  if (g.over) {
    r = (UInt16)(listY + nShown * ROWH + 4);
    G_Text("Game over. Menu: New game.", 2, r, boldFont, false);
  }
}

// ------------------------------------------------------------------ buy and sell
static Boolean buying;
static Int32 qtyMax;

static Boolean QtyHandler(EventType *e) {
  FormType *frm = FrmGetActiveForm();
  if (e->eType == ctlSelectEvent && e->data.ctlSelect.controlID == QtyMax) {
    FieldType *f = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, QtyField));
    char t[12];
    StrPrintF(t, "%ld", qtyMax);
    FldDelete(f, 0, FldGetTextLength(f));
    FldInsert(f, t, StrLen(t));
    return true;
  }
  return false;
}

static void trade(Boolean buy) {
  UInt16 k = sel;
  FormType *frm;
  FieldType *f;
  char l1[60], l2[60], a[20], t[12];
  Int32 n;
  if (g.over) return;
  if (k == 0xffff) { info("Tap a line first.", NULL, NULL); return; }
  if (!g.price[k]) { info("Nobody here trades ", goods()[k].name, " today."); return; }
  qtyMax = buy ? g.cash / g.price[k] : g.have[k];
  if (buy && qtyMax > (Int32)(g.bag - carried())) qtyMax = g.bag - carried();
  if (qtyMax <= 0) { info(buy ? "Not enough cash or space." : "You have none.", NULL, NULL); return; }
  money(g.price[k], a);
  StrPrintF(l1, "%s at %s", goods()[k].name, a);
  if (buy) StrPrintF(l2, "You can take %ld.", qtyMax);
  else StrPrintF(l2, "You have %ld.", qtyMax);
  buying = buy;
  frm = FrmInitForm(QtyForm);
  FrmSetTitle(frm, buy ? "Buy" : "Sell");
  FrmCopyLabel(frm, QtyLabel, l1);
  FrmCopyLabel(frm, QtyLabel2, l2);
  f = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, QtyField));
  StrPrintF(t, "%ld", qtyMax);
  FldInsert(f, t, StrLen(t));
  FrmSetFocus(frm, FrmGetObjectIndex(frm, QtyField));
  FrmSetEventHandler(frm, QtyHandler);
  if (FrmDoDialog(frm) == QtyOK) {
    const char *s = FldGetTextPtr(f);
    n = s ? StrAToI(s) : 0;
    if (n > qtyMax) n = qtyMax;
    if (n > 0) {
      if (buy) {
        g.paid[k] = (g.paid[k] * g.have[k] + g.price[k] * n) / (g.have[k] + n);
        g.cash -= g.price[k] * n; g.have[k] += (UInt16)n;
      } else {
        g.cash += g.price[k] * n; g.have[k] -= (UInt16)n;
      }
    }
  }
  FrmDeleteForm(frm);
}

static void moneyMenu(void) {
  char a[20], b[20], t[160];
  Int16 c;
  if (g.over) return;
  if (g.where == SHARKLOC) {
    money(g.debt, a); money(g.cash, b);
    StrPrintF(t, "The Kredithai behind the Kaiserstra\337e wants %s back (10%% a day). You have %s.", a, b);
    c = card("Kredithai", t, "Pay back", "Borrow 1.000", "Leave");
    if (c == 0) { Int32 p = g.cash < g.debt ? g.cash : g.debt; g.cash -= p; g.debt -= p; }
    else if (c == 1) { g.cash += 1000; g.debt += 1000; }
  } else if (g.where == BANKLOC) {
    money(g.bank, a); money(g.cash, b);
    StrPrintF(t, "Sparkasse, Westend branch. In the account: %s (5%% a day). Cash: %s.", a, b);
    c = card("Sparkasse", t, "Deposit", "Withdraw", "Leave");
    if (c == 0) { g.bank += g.cash; g.cash = 0; }
    else if (c == 1) { g.cash += g.bank; g.bank = 0; }
  } else {
    info("The Kredithai is in the Bahnhofsviertel, the Sparkasse in the Westend.", NULL, NULL);
  }
}

static void jetMenu(void) {
  FormType *frm = FrmGetActiveForm();
  ListType *l = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, JetList));
  UInt16 i, n = 0;
  Int16 s;
  if (g.over) return;
  for (i = 0; i < NLOC; i++) if (i != g.where) { jetNames[n] = (char *)loc[i]; jetMap[n] = i; n++; }
  LstSetListChoices(l, jetNames, n);
  LstSetHeight(l, n);
  LstSetSelection(l, noListSelection);
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, JetList), gW / 2 - 45, 30);
  s = LstPopupList(l);
  if (s >= 0) jet(jetMap[s]);
}

static void scores(void) {
  char t[200], a[20], line[40];
  UInt16 i;
  t[0] = 0;
  for (i = 0; i < 5; i++) {
    if (!g.bestDay[i]) break;
    money(g.best[i], a);
    StrPrintF(line, "%u. %s\n", i + 1, a);
    StrCat(t, line);
  }
  card("High scores", t[0] ? t : "No games finished yet.", "OK", NULL, NULL);
}

// ------------------------------------------------------------------ events
static Boolean MainHandler(EventType *e) {
  switch (e->eType) {
    case frmOpenEvent: case frmUpdateEvent: case winDisplayChangedEvent:
      draw();
      return true;
    case penDownEvent:
      if (e->screenY >= 35 && e->screenY < 48) { jobsCard(); draw(); return true; }
      if (e->screenY >= listY && e->screenY < listY + nShown * ROWH) {
        UInt16 r = (e->screenY - listY) / ROWH;
        sel = shownIdx[r] == sel ? 0xffff : shownIdx[r];
        draw();
        return true;
      }
      break;
    case ctlSelectEvent:
      switch (e->data.ctlSelect.controlID) {
        case NewButton: trade(true); draw(); return true;
        case SellButton: trade(false); draw(); return true;
        case JetButton: jetMenu(); draw(); return true;
        case MoneyButton: moneyMenu(); draw(); return true;
      }
      break;
    case keyDownEvent:
      if (e->data.keyDown.chr == vchrPageDown) { top += rowsShown; draw(); return true; }
      if (e->data.keyDown.chr == vchrPageUp) { top = top > rowsShown ? top - rowsShown : 0; draw(); return true; }
      break;
    case menuEvent:
      switch (e->data.menu.itemID) {
        case newCmd: if (g.over || FrmCustomAlert(AskAlert, "Start a new game?", "", "") == 0) { newGame(); draw(); } return true;
        case modeCmd:
          if (FrmCustomAlert(AskAlert, g.classic ? "Switch to Frankfurt goods" : "Switch to the classic goods", " and start a new game?", "") == 0) {
            g.classic = !g.classic; newGame(); draw();
          }
          return true;
        case scoresCmd: scores(); return true;
        case jobsCmd: jobsCard(); draw(); return true;
        case helpCmd: FrmAlert(HelpAlert); return true;
        case aboutCmd: FrmAlert(AboutAlert); return true;
      }
      break;
    default:
      break;
  }
  return false;
}

static Boolean AppHandleEvent(EventType *e) {
  if (e->eType == frmLoadEvent) {
    FormType *frm = FrmInitForm(e->data.frmLoad.formID);
    FrmSetActiveForm(frm);
    FrmSetEventHandler(frm, MainHandler);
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
    MemSet(&g, sizeof(g), 0);
    newGame();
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
