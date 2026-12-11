# Design system

One look for everything drawn on the Kindle: PumpkinOS's own apps, the apps written for this port (`apps/`, with `kui.h`) and the dock. The design canvas (artifact "Kindle Palm OS") holds the variants; this page holds the rules they share. Sizes are in double-density points (the 402-wide logical screen; 1 point ≈ 2.67 panel pixels) unless they say "std" (standard Palm coordinates, half of that).

## Principles

1. **Black on white, one gray.** Ink is black, the paper white; the dock and the keyboard sit on light gray (#E6E6E6). Gray text or lines only for secondary rules (the dotted separators). Dark mode inverts everything, nothing is designed separately for it.
2. **Palm first.** Where Palm OS has a control (round-frame button, push button, check box, popup trigger, title tab), use it or draw it the way Palm does. New controls only where Palm has none (dock, keyboard, chips).
3. **Round means "tap me".** Every tappable thing has a rounded outline; plain text and square boxes are never buttons.
4. **Pressed = filled.** A pressed or selected control is the same shape filled black with white content. Never invert a square around a round shape.
5. **E-ink calm.** No animation, no hover; change only what changed; full redraws only when a screen changes.

## Tokens

| Token | Value | Where |
|---|---|---|
| Title tab | black tab, bold white text, 4-point rule under the full width, height 34 (`KTITLE`) | every screen |
| Button | Palm round frame (std corner 4), 2-point outline, bold label; filled black when on | `kDrawButton`, Palm's own |
| Button height | 34 (list rows), 30 (tabs), 46 (dock row) | |
| Chip / tab | rounded pill, bold, filled black when selected | Shelf categories, News tabs |
| Dock button | circle Ø 37, outline 1.9, icon 23; pressed: filled circle, white icon | `dockgen/gen.py`, `dia.c` |
| Dock icon row | 30 high, line icons 24, stroke 2 | home, menu, find, keyboard, light, chevron |
| Keyboard key | rounded rect (corner 5), 2-point outline, white key on light gray; letters DejaVu Sans Bold 19 anti-aliased | `pumpkin_kbd_draw` |
| Separator | dotted line, one dot every 6 points | lists, footers |
| Text | Palm fonts at double density: std for body, bold for labels and values, largeBold for titles, large for reading text | |
| Big numbers | seven-segment digits (`kDigits`) | clock, calculator, temperature |
| Icons | line icons, round caps and joins, stroke 2 on a 24 grid, black; weather icons anti-aliased (`wx_icons.h`) | |
| Margins | 12–16 at the screen edge, 8 between buttons | |
| Touch targets | at least 34 × 34 (≈ 8 mm) | |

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
