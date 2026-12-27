# Design language changelog

Versions follow the language, not the Kindle release: minor for a new pattern or token, patch for wording, major when an existing token changes (every app needs a re-check). The version lives in `tokens.json`; `check.py` fails if `apps/kui.h` and the tokens disagree.

## 1.3.0 (2026-12-27)

Pattern 6 now names the **title drop-down** apart from the value drop-down, and it is one piece of code: the Calculator's, moved into `apps/kui.h` as `kTriangle`, `kViewButton`, `kListFrame`, `kListRow` and `kViewList`. Why: ten apps had five different looks (plain "All v", square boxes with the triangle on the left, typed ">" and "v", own lists). How it was done: every app's menu was photographed open in the simulator, the Calculator was converted first and had to stay pixel for pixel the same, then App Shelf, Listen, Offgrid, Mail, Travel, Transit, Dictionary and System followed and were photographed again. A button can now take taps over the whole title height (`tall` in `KButton`) while its frame and pressed ring keep the button's shape. Re-check: the apps named here.

## 1.2.0 (2026-12-22)

The switch of 1.1.0 is replaced by Palm's own checkbox. Why: it is the Palm original (Palm OS had no sliding switch, only checkboxes and push buttons), and it is familiar. The label stays at the left, the box sits at the right edge where the switch was, so a settings list keeps its labels aligned and its states in one column. Pattern 5 is now "Checkbox row". Look: a square 28 × 28 u, 2 u frame, sharp corners; on: a bold tick of 3 u strokes (short leg (4,13)→(10,19), long leg →(21,8), inside the box), off: empty; top at +10 in the 48 u row, right edge at W - 12. Tokens: `toggle` is replaced by `check` (`KT_TOGGLE_*` by `KT_CHECK_*`). `kui.h` has `kCheck`, `kCheckRow`, `kCheckSet`; the 1.1.0 names `kToggle`, `kToggleRow`, `kToggleSet` stay as aliases, so no app had to change. The lists that drew their own boxes (System: Widgets, Sounds) now use `kCheck` (box at the left, as in Palm's lists); Listen's episode list still has its own 22 u box. The unit note in `tokens.json` and `LANGUAGE.md` is corrected: 1 u = 8/3 px of the panel (4/3 px of the design canvas). Re-check: the same apps as 1.1.0.

## 1.1.0 (2026-12-22)

New tokens `toggle` and `size.corner_std` (Palm's round corner, 4 in standard coordinates, for buttons and toggles), and the look of pattern 5: a toggle row is a 48 u row with a toggle at the right, a pill 64 × 32 u with the buttons' round frame and a square 20 u knob (off: outlined, knob left; on: filled, white knob right). `kui.h` has `kToggle`, `kToggleRow`, `kToggleSet` and `kDotRule`, and now includes `ktokens.h`; `check.py` also ties `KRADIUS` to the tokens. Checkboxes stay for picking items of a list. Moved to toggles: System (Settings rows, Quiet hours, Buttons on the TV), Listen, Offgrid, Mail. Re-check: apps with "On"/"Off" values or buttons (see `toggles` in `apps.json`).

## 1.0.0 (2026-12-18)

First version of "Palm OS, redirected": seven principles with a test each, tokens in code units (48 u rows and targets, 56 u bottom bar, 12 u margin), 22 patterns (KEPT from Palm, ADAPTED, NEW), a compliance list for 15 apps, and the later boards: Quick settings, the merged Settings screen, global search, the accessibility group. Source: the design canvas page "Palm OS, redirected" and a read of `apps/kui.h` and 20 apps.
