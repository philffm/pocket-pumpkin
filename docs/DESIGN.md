# Design system

> **Single source of truth: [`design/`](../design/README.md).** The current language ("Palm OS, redirected": principles, tokens in code units, 22 patterns, where each app stands) lives there, versioned. This page keeps the background: Palm's own guidelines, light and dark, the token layers. Where the two differ, `design/` wins.

One look for everything drawn on the Kindle: PumpkinOS's own apps, the apps written for this port (`apps/`, with `kui.h`) and the dock. The design canvas (artifact "Kindle Palm OS") holds the variants; this page holds the rules they share. Sizes are in double-density points (the 402-wide logical screen; 1 point ≈ 2.67 panel pixels) unless they say "std" (standard Palm coordinates, half of that).

## Principles

1. **Black on white, one gray.** Ink is black, the paper white; the dock and the keyboard sit on light gray (#E6E6E6). Gray text or lines only for secondary rules (the dotted separators). Dark mode inverts everything, nothing is designed separately for it (see *Light and dark* below).
2. **Palm first.** Where Palm OS has a control (round-frame button, push button, check box, popup trigger, title tab), use it or draw it the way Palm does. New controls only where Palm has none (dock, keyboard, chips).
3. **Round means "tap me".** Every tappable thing has a rounded outline; plain text and square boxes are never buttons.
4. **Pressed = filled.** A pressed or selected control is the same shape filled black with white content. Never invert a square around a round shape.
5. **E-ink calm.** No animation, no hover; change only what changed; full redraws only when a screen changes. The one exception is Listen's *now playing* pictures: something may move there, a small patch every few seconds at most.

6. **Palm's own rules come first.** The Palm OS guidelines below are the base; the points above only add what e-ink and a 6-inch touch screen need.

## Palm OS guidelines

Palm (later PalmSource) published its interface rules in the *Palm OS Programmer's Companion* ("Good Design Practices") and in the booklet *Zen of Palm*. Paraphrased, with what they mean here:

**Philosophy**

- **Speed is the feature.** People judge a handheld by how fast they get from switching it on to their information, not by the processor. Here: the lock screen and Today show the day at once; no app waits on the network before it draws.
- **Cost follows frequency.** What people do every hour takes one tap; daily things one tap plus writing in place; weekly things may take a few taps and a dialog. Design for what happens 80 % of the time and leave rare cases out or behind a menu.
- **Few features, done well.** Past a sweet spot, every extra feature makes the product worse. Solve the need behind a request, not the request (Palm's example: Graffiti instead of full handwriting recognition). Heavy work belongs on another machine (here: the shell scripts and the servers, not Palm OS).
- **Short, frequent sessions.** A handheld is used in many brief bursts, so a PC layout is the wrong model.
- **Learn once, use everywhere.** Follow the platform's patterns so a new user finds their way in about five minutes. Hide advanced power quietly (Palm's example: writing a time in the Date Book makes an appointment) and put risky actions such as deleting behind an extra step.

**Screens and navigation**

- Most apps open on a **list view** (the overview); tapping a record opens it for editing with the cursor in place, and **Details…** holds the settings of one record.
- The **title** names the app and the screen (or what matters most there). PIM apps and modal dialogs have black titles. The **category** popup sits in the top-right corner of a list.
- Use the **screen edges**; no frame around the whole screen.
- No double taps. Don't gray out what can't be used now: leave it out. Buttons big enough for a finger.
- Lists: the up/down hardware keys turn a **page**; on-screen arrows move a line. A scroll bar is optional.

**Commands**

- Frequent commands are **buttons along the bottom edge**; everything else goes into the **menu** (tap the title or the menu icon), with a shortcut letter where possible, unique among the commands shown at that moment.
- **One way per function**: not a button and a menu item for the same thing.
- A **pager arrow** with nothing further in its direction is grey and does nothing (`KButton.off`), as Palm dims a scroll arrow.
- **Highlighting** is the same in every reading screen (`apps/ksel.h`), as in KOReader: hold marks a word (a second hold on it marks its sentence), hold-and-drag or a drag along a line marks exactly the words passed, a hold on a kept passage marks it whole. Another tap or drag, or the Start and End arrows in the bar, stretches or shortens it. When the finger lifts, a small menu opens at the marked text: one word: **Look up** (filled; opens Dict on it, see `docs/DICT.md`), Highlight, Copy; more than a word: **Highlight** (Save when a kept one was changed), Copy; a kept passage: **Remove**, Copy; always a close cross. It sits above a one-line marking when there is room, else under the end of the marking (where the finger lifted), else above its start; never over the marking, inside the margins, above the bar. The bar keeps Start ‹ ›, End ‹ › and Cancel. A kept passage is underlined; all of them are listed in Highlights.
- Text fields get the keyboard, Graffiti, and cut, copy, paste and undo.

**Dialogs and alerts**

- Avoid dialogs inside dialogs; switch forms instead.
- Labels are **bold**, editable values plain. In a Details dialog labels are right-aligned, values left-aligned.
- At least 3 pixels (std) between a dialog's edge and its buttons; buttons need room for their round corners.
- Alerts come in four kinds, told apart by the icon: **information** (i, OK: something can't be done but nothing is lost), **confirmation** (?, a question), **warning** (!, OK/Cancel before something dangerous, like deleting) and **error** (stop sign, OK). The first button is the one that does it.

**Where this port differs, and why**

- Dialogs sit in the middle of the screen, not at the bottom: the bottom belongs to the dock and the keyboard.
- There are no hardware keys: the dock's ▲▼ and the `<` `n/m` `>` buttons stand in for the page keys, and the menu is in the dock.
- Some apps repeat a frequent button in the menu (Refresh, Write) so its shortcut works with the keyboard. Keep that to the few commands that need a shortcut.

## Light and dark

Dark mode is one switch for the whole system (System ▸ Settings ▸ Display ▸ Dark mode): libkindle draws every pixel inverted, including the dock, the keyboard and the lock screen. Apps don't ask which mode is on (one exception below), and nothing is drawn twice. That works only if every screen follows these rules:

| | Light | Dark |
|---|---|---|
| Paper | white #FFFFFF | black #000000 |
| Ink | black #000000 | white #FFFFFF |
| Surface (dock, keyboard) | light gray #E6E6E6 | near black #191919 |
| Selected / pressed | filled black, white content | filled white, black content |
| Separator | black dots | white dots |
| Cleaning flash | after ~5 screens of small changes | after ~2 (dark ghosts more) |

- **Meaning by shape and fill, never by gray level.** Mid grays look almost the same in both modes, so a gray can't mean "off" or "disabled". Selected is filled, unselected is outlined; unavailable is left out (Palm's rule anyway).
- **One light gray only, for surfaces.** It becomes a near-black surface in dark mode, which still reads as "a different layer".
- **Strokes of 2 points or more.** On e-ink, thin white lines on black look thinner than black lines on white; hairlines vanish in dark mode.
- **Few large black areas.** In light mode they ghost when they go away; in dark mode the large area is the background, which is why the panel cleans itself more often there. Title tabs, filled buttons and seven-segment digits are fine; whole-screen black panels are not.
- **Pictures are inverted too.** Line icons and pixel art are made to work both ways. Photos, album art and maps would show as negatives, so apps don't show photos; weather icons are drawn as lines. A picture that has a light and a dark side (Listen's record and night) checks for `PALM/dark` and draws itself inverted, so it comes out right. So does a QR code: scanners expect dark on light, so an app that shows one checks for `PALM/dark` and draws it inverted, with its white quiet zone, so it comes out right in both modes (Mastodon's sign-in does this).
- **Check both.** The design canvas shows light; every new screen is also checked once in the simulator with `vfs/app_card/PALM/dark` present.

## Token layers

Three layers, with short English names. The middle one is the one apps think in, and it lines up with Palm OS's own semantic colours: since Palm OS 3.5 an app doesn't ask for "black" but for an entry of the **UI colour table** (`UIColorGetTableEntryIndex(UIObjectFrame)` and so on), and PumpkinOS implements that table.

**1. Primitives**: the raw values, never used directly in an app.

| Token | Value |
|---|---|
| `ink` | #000000 |
| `paper` | #FFFFFF |
| `gray-90` | #E6E6E6 |
| `gray-10` | #191919 |
| `space-4`, `space-8`, `space-12`, `space-16` | points |
| `radius-4` (std), `radius-14` (chips) | |
| `stroke-2` | 2 points |

**2. Semantic**: what a value means. Light and dark differ only here (dark is drawn by inverting, so code always uses the light mapping).

| Token | Light | Palm OS UI colour table |
|---|---|---|
| `bg` | paper | `UIFormFill`, `UIFieldBackground`, `UIDialogFill` |
| `fg` | ink | `UIObjectForeground`, `UIFieldText` |
| `border` | ink | `UIObjectFrame`, `UIFormFrame`, `UIDialogFrame` |
| `selected-bg` / `selected-fg` | ink / paper | `UIObjectSelectedFill` / `UIObjectSelectedForeground` |
| `surface` / `on-surface` | gray-90 / ink | `UIMenuFill` / `UIMenuForeground` (and the dock, the keyboard) |
| `separator` | ink, dotted | |
| `margin-screen` | 12–16 | |
| `gap-button` | 8 | |
| `target-min` | 34 | |

There is no accent colour: on e-ink, *filled* is the only emphasis.

**3. Components**: each refers to semantic tokens only.

| Component | Tokens |
|---|---|
| Title tab | `title.bg = fg`, `title.fg = bg`, `title.height = 34` |
| Button | `button.border = border`, `button.bg-on = selected-bg`, `button.height = 34` |
| Chip | like the button, `radius-14` |
| Dock | `dock.bg = surface`, `dock.button = border` |
| Keyboard key | `key.bg = bg`, `key.border = border`, on `surface` |
| Mahjong tile | `tile.bg = bg`, `tile.border = border`, lifted or newest: `stroke-2` |

Palm's own controls (buttons, lists, fields, menus) already draw from the UI colour table, so they follow the semantic layer by themselves. The apps written for this port (`kui.h`, which names the sizes above as `KTITLE`, `KGAP` and so on) still draw in black and white directly; moving them onto the same table entries is the next step, and would also let dark mode come from the table instead of from inverting the whole screen (so pictures and QR codes would stay as they are).

## Tokens

| Token | Value | Where |
|---|---|---|
| Title tab | black tab, bold white text, 4-point rule under the full width, height 34 (`KTITLE`) | every screen |
| Button | Palm round frame (std corner 4), 2-point outline, bold label; filled black when on | `kDrawButton`, Palm's own |
| Button height | 34 (list rows), 30 (tabs), 46 (dock row) | |
| Chip / tab | rounded pill, bold, filled black when selected | App Shelf categories, News tabs |
| Dock button | circle Ø 37, outline 1.9, icon 23; pressed: filled circle, white icon | `dockgen/gen.py`, `dia.c` |
| Dock, one row (default) | Home, Menu, Find, two page keys, the apps behind one key, Settings, keyboard; drawn by libkindle for the size at hand | `onerow.patch` |
| Dock icon row (two rows) | 30 high, six equal cells; the dock is 853 of 1072 px wide, centred (PALM/dockfull: the whole screen); what is open is filled black | home, menu, find, keyboard, adjust (three sliders), chevron |
| Quick settings | full screen over the app in front: light and volume with − and +, six tiles, sound output; Done or the icon again goes back | behind the adjust icon, `SystemMgr.c` and `apps/System` |
| Keyboard key | rounded rect (corner 5), 2-point outline, white key on light gray; letters DejaVu Sans Bold 19 anti-aliased | `pumpkin_kbd_draw` |
| Separator | dotted line, one dot every 6 points | lists, footers |
| Text | Palm fonts at double density: std for body, bold for labels and values, largeBold for titles, large for reading text | |
| Big numbers | seven-segment digits (`kDigits`) | clock, calculator, temperature |
| Icons | line icons, round caps and joins, stroke 2 on a 24 grid, black; weather icons anti-aliased (`wx_icons.h`) | |
| Margins | 12–16 at the screen edge, 8 between buttons | |
| Touch targets | at least 34 × 34 (≈ 8 mm) | the default pixel style Sharp makes every unit 25 % smaller, so 34 is 5.8 mm there: accepted, and the setting says so ([SHARP.md](SHARP.md)) |

## Layout

- Apps use the whole screen: 402 wide, 338 high with Graffiti open, 468 closed; the lock screen and other dock-less screens 544 (`StatHide`).
- Palm forms made for 160 × 160 are stretched by `FrmFitToDisplay`: in height (lists, tables, fields grow; the bottom button row moves down) and in width (lists, tables and fields grow; controls on the right edge, with the row they belong to, move right; the bottom button row stays left).
- Dialogs sit in the middle of the screen.
- Lists page with `<` `n/m` `>` at the bottom right; actions sit at the bottom left.

## Where it lives

- `apps/kui.h`: title tab, buttons, chips, segment digits, text helpers for the apps written here.
- `pumpkinos-kindle/dockgen/`: the dock (low-res `dock_img.h` and sharp `dock_hi.h`).
- `libpumpkin` (patch): keyboard, dock pressed states, form fitting.
- The design canvas: every screen before it is built.

## Sources

- [Palm OS Programmer's Companion: Good Design Practices](https://users.fuw.edu.pl/~michalj/palmos/Design.html) (navigation, commands, layout, dialogs, data entry)
- [Palm OS SDK Reference: Palm OS Resources](https://www.fuw.edu.pl/~michalj/palmos/UIResources.html) (alert types)
- [Zen of Palm](https://ia804601.us.archive.org/33/items/zen-of-palm/zenofpalm.pdf), PalmSource, 2003 (philosophy)
- [Palm OS Programming, 2nd ed., ch. 3](https://www.oreilly.com/library/view/palm-os-programming/1565928563/ch03s01.html) (alerts)

## Refresh thresholds (libkindle)

The numbers that decide how the e-ink panel is refreshed are named settings at the top of `pumpkinos-kindle/libkindle/libkindle.c`, each with a comment, and can be set with `-D` when building. The defaults:

| Name | Default | What it does |
|---|---|---|
| `REFRESH_OVERLAP_MS` | 600 | wait for a refresh still running when the next one overlaps it |
| `BAND_GAP_ROWS` | 24 | changed rows closer than this are one band |
| `MAX_BANDS` | 6 | more bands than this are drawn as one |
| `BIG_CHANGE_PERCENT` | 40 | a change over this share of the screen is drawn as a whole |
| `DU_MAX_DIVISOR`, `GL16_MAX_DIVISOR` | 12, 8 | the screen share up to which the fast (DU) or the grey (GL16) waveform is used |
| `FLASH_AFTER_SCREENS`, `FLASH_AFTER_SCREENS_DARK` | 5, 2 | whole-screen changes before one cleaning flash (dark pages sooner) |
| `FLASH_QUIET_MS` | 600 | the flash waits for this much quiet |
| `TYPE_WINDOW_MS`, `TYPE_CLEAN_MS` | 1500, 700 | while typing, text above the keyboard is drawn fast; one clean pass follows after a pause |

The empty file `PALM/typeslow` turns the fast typing path off. The simulator (`libkindlesim.c`) does not have the typing path. Not judged on the panel yet.
