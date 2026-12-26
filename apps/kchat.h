// kchat.h: what every messaging screen here is made of (design/LANGUAGE.md, pattern 25): the list of conversations and
// the messages of one. Chat (XMPP, Matrix) and Mesh draw with it, so they look and behave the same. Include after kui.h.
#define KC_ROW 50          // a conversation: its name, and the last line under it
#define KC_LINE 22         // a line of a message
#define KC_GAPH 36         // what a bubble adds to its lines: room round them and the "who - when" line

static void kcFit(const char *s, Coord x, Coord y, Coord w, FontID font, Boolean inv) {   // one line, cut with ".."
  FontID old = FntSetFont(font);
  Int16 n = StrLen(s);
  if (FntCharsWidth(s, n) <= w) { if (inv) WinDrawInvertedChars(s, n, x, y); else WinDrawChars(s, n, x, y); }
  else {
    while (n && FntCharsWidth(s, n) + FntCharsWidth("..", 2) > w) n--;
    if (inv) { WinDrawInvertedChars(s, n, x, y); WinDrawInvertedChars("..", 2, x + FntCharsWidth(s, n), y); }
    else { WinDrawChars(s, n, x, y); WinDrawChars("..", 2, x + FntCharsWidth(s, n), y); }
  }
  FntSetFont(old);
}
static void kcStatus(const char *s) {   // the line under the title, over a dotted rule
  Coord x;
  kcFit(s, 8, KTITLE + 6, W - 16, stdFont, false);
  for (x = 4; x < W - 4; x += 6) kFill(x, KTITLE + 30, 2, 2, true);
}
// one conversation: the name (bold while something is unread), the last line under it; at the right "n new" or when, and
// under it a tag such as the service. The whole row is the button.
static void kcRow(UInt16 id, Coord y, const char *name, const char *line, const char *when, UInt16 unread, const char *tag) {
  char t[24];
  const char *right = when;
  Coord rw, tw = tag && tag[0] ? kTextW(tag, stdFont) + 8 : 0;
  if (unread) { StrPrintF(t, "%u new", unread); right = t; }
  rw = right && right[0] ? kTextW(right, unread ? boldFont : stdFont) + 8 : 0;
  kAdd(id, "", 0, y, W, KC_ROW);
  if (rw) kText(right, W - 8 - (rw - 8), y + 6, unread ? boldFont : stdFont, false);
  if (tw) kText(tag, W - 8 - (tw - 8), y + 29, stdFont, false);
  kcFit(name, 8, y + 2, W - 16 - rw, unread ? boldFont : largeFont, false);
  kcFit(line, 8, y + 29, W - 16 - tw, stdFont, false);
  kFill(0, y + KC_ROW - 1, W, 1, true);
}
// the lines a text takes at this width, at most max; draws them when y >= 0
static UInt16 kcWrap(const char *s, Coord x, Coord y, Coord w, Boolean inv, UInt16 max) {
  UInt16 n = 0;
  FontID old = FntSetFont(stdFont);
  while (*s && n < max) {
    UInt16 k, len;
    if (n) while (*s == ' ') s++;   // no space at the start of a line
    if (!*s) break;
    k = FntWordWrap(s, w);
    if (!k) k = 1;
    len = k;
    while (len && (s[len - 1] == ' ' || s[len - 1] == '\n')) len--;
    if (y >= 0) { if (inv) WinDrawInvertedChars(s, len, x, y + n * KC_LINE); else WinDrawChars(s, len, x, y + n * KC_LINE); }
    s += k; n++;
  }
  FntSetFont(old);
  return n;
}
// one message, its lower edge at bottom: mine filled at the right, theirs framed at the left, "who - when" inside below.
// Returns its upper edge, or -1 without drawing when it does not fit under top.
static Coord kcBubble(const char *text, const char *foot, Boolean mine, Coord top, Coord bottom, UInt16 max) {
  Coord bw = W - 70, x = mine ? W - 8 - bw : 8;
  Coord h = 10 + kcWrap(text, 0, -1, bw - 20, false, max) * KC_LINE + KC_GAPH - 10, y = bottom - h;
  if (y < top) return -1;
  if (mine) kFill(x, y, bw, h - 6, true); else kFrame(x, y, bw, h - 6, 2);
  kcWrap(text, x + 10, y + 4, bw - 20, mine, max);
  kcFit(foot, x + 10, y + h - 32, bw - 20, stdFont, mine);
  return y;
}
