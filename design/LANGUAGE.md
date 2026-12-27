# Palm OS, redirected: the design language (v1.3.0)

**This folder is the single source of truth** for how every app of this port looks and behaves. `tokens.json` holds the numbers, this file the rules and patterns, `apps.json` where each app stands, `check.py` keeps code and tokens from drifting apart. `docs/DESIGN.md` keeps the background (Palm's own guidelines, light and dark, token layers); where the two differ, this folder wins.

Units: **u** is the code unit of `apps/kui.h` (double-density coordinates, screen 402 × 468 u, with the keyboard open 338 u). 1 u = 8/3 px of the 1072 × 1448 panel and 4/3 px of the design canvas, which shows the same screens in px.

## How to use it

1. Building or changing an app: read the principles and patterns below, use the tokens (`apps/ktokens.h`, generated), follow `docs/NEW-APP.md`.
2. In the app's entry in `apps.json` record the language version you checked against and what still deviates and why.
3. Changing the language: edit `tokens.json` or this file, add a line to `CHANGELOG.md`, bump the version, run `python3 design/check.py --write`, and say in the commit which apps need a re-check.
4. `python3 design/check.py` prints the compliance list and fails if `apps/kui.h` and the tokens disagree.

## Seven principles, each with its test

1. **Palm first, then the panel.** Is there a Palm control or rule for it? Draw it Palm's way. If not, it must be one of the NEW patterns.
2. **One thumb, one bar.** Can every frequent action be reached in the bottom 56 u without moving the hand?
3. **A finger, not a stylus.** Is every target at least 48 × 48 u, with 6 u between targets?
4. **Every tap answers at once.** Within one refresh, does the tapped thing show it heard (filled, a new label, a status)? Network work comes later, behind a status line.
5. **Change little, flash rarely.** Does it redraw only what changed, with no animation and no key highlight?
6. **One way, one word.** Same word, same place, same helper in every app: Back, Loading…, the error line, the ellipsis.
7. **Shape carries the meaning.** Does it read in dark mode? Filled means on or primary, outlined means available, absent means unavailable.

## Tokens (see `tokens.json`)

| Token | Value |
|---|---|
| screen | 402 × 468 u (keyboard open 338, no dock 544) |
| title tab / rule | 34 u / 4 u |
| margin | 12 u |
| gap between buttons | 8 u, at least 6 between any targets |
| target minimum | 48 u |
| button, visual | 40 u high; the hit area is the bar |
| row, one or two lines | 48 u |
| row, rich | 64 u (News, Shelf, mail threads) |
| section head | 24 u, bold, no hit area |
| bottom bar | 56 u, 2 u rule on top, buttons at +8 |
| dotted rule | 2 × 2 dot every 6 u, from 12 to W-12 |
| strokes | 2 u; title rule 4 u; selected = filled |
| checkbox | Palm's square box 28 × 28 u, frame 2 u, sharp corners; tick of 3 u strokes, short leg (4,13)→(10,19), long leg →(21,8) inside the box; in a row: top at +10, right edge at W - 12 |
| type | large bold title, bold labels and values, std secondary; std is the smallest |
| grays | ink, paper, #E6E6E6 surface; #AAAAAA only for dimmed pager arrows; pictures 16 grays |
| safe area | content from title + 4 to H - 56; the dock is outside H; dialogs inside 12 … W-12 |

## Patterns (KEPT from Palm, ADAPTED, NEW)

1. **Title tab and view name** (adapted). The tab holds the app name; the right slot is the view name, a drop-down when there are several. Never a status or a hint: those go to the status line.
2. **List row** (adapted). 48 u, one or two lines (bold title, std subtitle); optional value at the right or a trailing action. The whole row is the target.
3. **Bottom bar** (new). Fixed at 56 u. Back or Done at the left, one filled primary. Lists end above it. Exit to Kindle is a bar button.
4. **Buttons** (kept). Round frame, one filled primary per screen. Pressed = the focus ring round the button while the pen is down (a fill ghosts on e-ink). Busy = the label shows progress. Unavailable = left out.
5. **Checkbox row** (kept, placed anew). A setting that is on or off: a 48 u row, the label at the left, Palm's checkbox at the right, the whole row the target (`kCheckRow` in `kui.h`; the 1.1.0 names `kToggleRow`, `kToggleSet`, `kToggle` still work). One tap, one result: the box is drawn in its new state at once and nothing else redraws (`kCheckSet`). A checkbox row never also opens a page; a row with a chevron says its state in a word ("Off >").
   - Look: Palm's own checkbox, a square 28 × 28 u with a 2 u frame and sharp corners (not the stepped corners of the buttons). **On**: a bold tick inside, 3 u strokes, drawn pixel for pixel with no smoothing. **Off**: the empty box. A settings row also names the state in bold ("On" / "Off") left of the box, ending at `kValueRight` (the right edge minus the box column and a gap); a drop-down row's value word ends at the same x and its sign is centred in the box's column, so "Off", "On" and "Normal" line up. No animation; dark mode is the system's inversion, nothing of its own.
   - Palm put the label right of the box; here the label is at the left and the box at the right edge, so the labels of a settings list line up with the other rows and the states form one column.
   - Unavailable = left out, as with buttons; no gray checkbox. While a helper has not answered yet, the row shows "…" in place of the box.
   - Lists where you pick items (which widgets, which sounds) use the same checkbox (`kCheck`), at the left of each item as in Palm's lists. Three or more choices are a drop-down. The Quick settings tiles stay tiles (filled = on).
6. **Drop-down** (adapted). Every list that drops down has a 2 u black frame, 48 u rows, bold left-aligned text and the chosen row filled black. A tap elsewhere closes it and changes nothing. Two places:
   - **Title drop-down** (which view, category or place): at the right of the title a round-frame button with the current choice, centred, and a small filled triangle at its right. The button is 26 u high and takes taps over the whole title height (34 u, the one target below 48 besides what it opens). The list is as wide as its entries need (about 200 u), starts under the title and ends 6 u from the screen edge. Build it with `kViewButton(id, label)` and `kViewList(first, names, n, selected, width)` from `apps/kui.h`; rows of another kind with `kListFrame` and `kListRow`. No app draws its own.
   - **Value drop-down** (a settings row with three or more choices): the row carries the value and `kTriangle`; the list is full width inside the margins, six per page with `‹ n / m ›`.
   - Where the choice needs a page of its own (countries, places), the title still has the same button and it opens the page. Exceptions today: Reader's button opens a panel of segmented choices; the Dictionary's list of dictionaries is full width, under its row.
   - A status text that shares the title ends left of the button.
7. **Dialog** (kept). Palm's modal with a round frame; buttons inside it with 3 u room.
8. **Status line** (new). One line above the bar. Fixed words: Loading…, Looking…, Sending…. An error names its cause.
9. **Empty, loading, error** (new). Same bar, same line in all three states; an empty list says what to do next ("Tap Refresh to fetch the news.").
10. **Search** (adapted). A field-looking row at the top opens the shared text dialog, pre-filled. Results show under it.
11. **Paging** (adapted). `‹ 2 / 5 ›` in the bar; a pager arrow with nothing further is dimmed (#AAAAAA) and does nothing.
12. **Reading view** (adapted). Reading size (Aa), margins 12 u, the bar reduced to Back, Aa and the pager. Marking as in `apps/ksel.h`.
13. **Detail page before an action** (new). Install, update, delete: first a page that says what happens, then a second tap does it. Progress shows in the bar label.
14. **Facts block** (new). Section head, then label/value rows of 48 u.
15. **Pictures** (new). Setting Off, Black and white, 16 gray; centred in the flow, pre-inverted in dark mode.
16. **Mixed scripts** (new). The Kindle font first, Unifont and Unscii for what it lacks, centred in the 16 px cell; one shared fit with a UTF-8 safe cut.
17. **Undo instead of a toast** (new). The status line says what happened and the bar's left slot turns into Undo until the next action.
18. **Handedness mirror** (new, not built). One switch in System: the pager cluster and the primary button swap sides; text, the title tab and the dock never mirror.
19. **Now playing** (adapted). One 48 u row above the bar on Home and Lock, fitted, Play/Pause at the right; hidden when nothing plays.
20. **Graph nodes** (new). Octagon = a note, rounded square = another source; typed shapes, never colour.
21. **Text input** (new). (1) A short field writes at its end, no cursor moves. (2) A long text keeps a still, non-blinking caret. (3) Arrows jump by word. (4) Redraw pauses 300 ms after the last key. (5) One shared dialog, always pre-filled. Setting: Cursor blinks, off by default.
22. **Global search** (adapted). The magnifier in the dock opens Search: grouped results (Apps, Settings, Memo Pad, Address Book, Date Book, Knowledge), at most six per group with "+N more", a tap opens the app. Inside an app its own results come first with a chip *Everywhere (N)*. Results come from apps that offer themselves as providers (`PALM/Search/request`, `found`).
23. **Menu at the marked text** (new; `apps/ksel.h`). After marking text a small menu opens where the finger lifted: a white box with a 3 u frame rounded like the buttons, 6 u room inside, one row of buttons (the first filled: the likely action), a close cross at the end, a short tail pointing at the marking. Above the marking when there is room, else below; never over it, inside the margins, above the bar. It appears at the pen-up, not while the finger drags (no refresh per step). Its buttons are added first, so Tab reaches them first.
24. **Trail** (new, proposed; first in Listen). In a list you go down into (folders, a podcast's episodes, a search under a list), Back leaves the bar and becomes a trail on the section head, 44 u high: the places above in std, each a target (at least 44 u wide) that goes straight there, `›` between, the place you are in in bold and not a target. Too long: the nearest places stay, `…` at the left is a target for the one before them. A Play for what the page shows may sit at the trail's right end. The bar then appears only when it holds something (actions, or the pager when there is more than one page), so the list gets its height. Screens without a way up keep their head as it was.

### Screens built from the patterns

- **Settings** (merged with System): six groups (Look, Battery and sleep, Privacy, Connections, Sound and typing, About this device), 48 u rows, a chevron where a row opens a page, bar *Done · Quick · Exit to Kindle*. An update card sits on top only when there is an update.
- **Quick settings**: full screen so it refreshes cleanly. Light and Volume as steppers, tiles in four rows of two (Wi-Fi, Bluetooth; Flight mode, Quiet hour; Dark mode, Bold text; Power saving, Sound output where our own Bluetooth stack is installed), 56 u high, 6 u apart, so they fit above the bar with the dock.
- **Accessibility and typing** (drawn, not built): text size, bold, touch size 48 or 56, handedness, less flashing, long press, keyboard page.

## Keyboard and accessibility

With a keyboard, every action can be reached without touching the screen.

1. **Tab** goes through the targets in the order they are drawn (the `kAdd` order). Arrows and Space stay with lists, reading and games.
2. **The focus is visible**: a ring `focus.width` thick, `focus.offset` outside the target. It inverts what is under it, so it shows on paper and on black.
3. **Enter** does what a tap would. **Esc**, typing or a finger on the screen lets the focus go.
4. A text field and an open menu keep their own keys. A screen that opens in its field (Search) still lets Tab go on to the results, and typing comes back to the field.
5. A popup takes the focus from what lies under it.
6. Never tell a state by gray alone; targets keep the minimum size.

`apps/kui.h` does 1 to 5 for every button added with `kAdd`. An area the app hit-tests itself is **not** reachable: add it as a button (it need not be drawn as one). Apps that do not use `kui.h`, and Palm dialogs, are not covered yet.

Shortcuts show themselves only while a keyboard is connected: a key cap in the menu, and one sheet while ⌘ is held. An app adds a line to that sheet by giving its menu item a command letter (not A, C, X or V, which edit text).

## Do / do not

| Do | Do not |
|---|---|
| 48 u rows, the whole row tappable | status words in the title |
| `kViewButton` for a choice in the title | a typed "v" or ">", a square box, or an app's own triangle |
| one filled button per screen | a Back button or a pager at the top (a trail, pattern 24, is not one) |
| status above the bar | a typed ">" for a chevron |
| one ellipsis character | 1 px dots |
| the shared fit for every cut | drop-down rows under 48 |
| Back in the bar, or a trail (pattern 24) where you go down into lists | "Server error" without the cause |
| a checkbox for on or off, a drop-down for three or more | "On" / "Off" as a button label for a setting (beside a checkbox it is the state word, nothing else) |
| | toasts or animation, key highlight by default |

## Open decisions (default in brackets)

1. Row height 48 everywhere (yes; dense lists get two-line rows).
2. Left hand: pager and primary swap sides; does Back mirror too? (Back stays left.)
3. Dimmed pager arrows stay gray, as the one exception (yes).
4. The ellipsis is one character (yes).

## Order of work to bring the apps in line

1. Shared parts in `kui.h`: fit, text dialog, rule, bar, status line, 48 target.
2. Small apps first (size S in `apps.json`): Shelf, Mail, Reader, Wiki, News, Mastodon, Phone, Highlights, HomeCtl, Knowledge, Departures.
3. Then System (finish) and Ride (M). (Music was replaced by Listen.)
4. Home moves from the old helpers to `kui.h` (L).
5. Handedness, the accessibility group.
