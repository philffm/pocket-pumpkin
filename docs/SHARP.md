# Pixel style: Retro and Sharp

**Status:** built and tried in the simulator (1072 × 1448, 1264 × 1680 and 758 × 1024 panels). Not yet tried on a Kindle.

Palm OS draws on a small logical screen that libkindle scales up to the panel. **Retro** (the default until 1.4.1; **Sharp is the default now**: easier on the eyes, because the picture is not scaled by a fraction) is the screen Palm OS has always had here: 402 × 544 on the KT5's 1072 × 1448 panel, scaled by 2.667. Because 2.667 is not a whole number, some logical pixels become 2 panel pixels and others 3, so strokes and letters are a little uneven: the "pixelly" look. **Sharp** uses a logical screen of 536 × 724, where every logical pixel is exactly 2 × 2 panel pixels. Lines and letters are even; everything is **25 % smaller on the glass**, and every app shows **more** (Home 7 rows of icons instead of 5, App Shelf 7 apps instead of 4, a Wiki article on one page instead of two).

Sharp is "smaller and more on screen", not "the same, but sharper". It is not for people who want large touch targets.

## How to switch

**System ▸ Settings ▸ Look ▸ Resolution**: *Larger* (Retro) or *More space* (Sharp). The list says: "More space: smaller controls, more on screen. Applies after the next start. Turned screens are Larger." The grid is chosen once, when Palm OS starts, so the row shows "More space, next start" (or "Larger, next start") until Palm OS has been started again (Home menu ▸ Exit, then start it again, or restart the Kindle).

On a 480-high Retro screen the Look page has more rows than fit above the bar; they go on a second part, reached with `<` and `>` at the bottom right. In Sharp they all fit on one.

## How it works

1. System writes one word to `PALM/pixelstyle` (`pumpkin/vfs/app_card/PALM/pixelstyle`): `retro` or `sharp`.
2. The start script (`script/pumpkin_kindle.lua`; `pumpkin_sim.lua` in the simulator) reads it before Palm OS starts, with `PALM/rotate`, and picks the grid in `pixel_grid()`:
   - `retro`: **Retro**, exactly the numbers of before (`width = (544 * panel width) // panel height`, `height = 480`)
   - a missing file, an empty one, `sharp` or any other word (**Sharp, the default**): `width = panel width // 2`, `height = panel height // 2 - 64` (the 64 is the dock and input area), unless
     - the screen is turned 90° or 270° at start: Retro (see "Turned screens" below)
     - the app area would be lower than 480 (Palm apps need that much): Retro
   - It prints the choice (`pixel style: sharp, 536x660`, or why it is Retro) to `pumpkin.log`.
3. `pixelstyle.patch` (on top of the other PumpkinOS patches, see BUILDING.md): libos keeps a height other than 480 and adds the input area's 64; dia.c puts the input area at the bottom of the window's full height (`dia_set_height`). With Retro's 480 neither does anything.
4. libkindle needs nothing for the scale: its "largest uniform scale that fits" gives exactly 2 (`logical 536x724 scale 2048/1024 at 0,0`).

**With encryption on.** The Palm data is only readable after the passphrase. That is no problem here: `run.sh` asks for the passphrase and opens the data (`vault_unlock`, then `cd` into the unlocked copy) before it starts Palm OS, and the start script reads `vfs/app_card/PALM/pixelstyle` relative to that folder, the same way libkindle already reads `PALM/rotate`. No plain copy outside the encrypted data is needed, and `run.sh` is unchanged. The screens before Palm OS (start screen, passphrase) draw at the panel's own pixels and don't use the grid.

## Panel sizes

| Panel | Retro | Sharp |
|---|---|---|
| 1072 × 1448 (KT5) | 402 × 544, scale 2.661 | 536 × 724, scale 2 |
| 1264 × 1680 (Paperwhite, simulator) | 409 × 544, scale 3.09 | 632 × 840, scale 2 |
| 758 × 1024 (simulator) | 402 × 544, scale 1.88 | Retro (1024 / 2 − 64 = 448 is lower than 480) |
| odd sizes | | rounded down (`// 2`); the scale is then a hair above 2 |

## Turned screens

Turning (Quick settings ▸ Turn, `PALM/rotate`) changes only the logical **width** while Palm OS runs; the height is fixed when it starts. So:

- **Turned at start** (90 or 270 in `PALM/rotate` when Palm OS starts): Sharp falls back to Retro, which turned is 736 × 544 at 1.97, almost even.
- **Turned while running in Sharp**: the screen becomes 976 × 724 at 1.48, uneven, until the next start (which then picks Retro, as above). Upside down (180) keeps Sharp.

An exact 2× landscape grid (1448 × 1072 → 724 × 536) was looked at and not built, for two reasons: (1) it would leave 536 − 64 = **472** for apps, below the 480 that Palm apps need and that Sharp never goes under; (2) PumpkinOS would have to change the logical height of a running system (the window, the input area and every open form), not only the width as `rotate.patch` does today. That is a much larger change than the rest of Sharp together.

## Dock

- **Compact dock** (the default): in Sharp it is the 16-level strip at exactly 2×, 640 px wide instead of 853: clean, a little softer than Retro's panel-resolution art (`dock_hi.h` is made for Retro's scale only).
- **Full-width dock** (`PALM/dockfull`): the sharp art was chosen by the panel width only and drawn at Retro's vertical scale in Sharp (home icon outside its box, circles cut off). libkindle now also checks the scale (`abs((DOCK_H * S) / 1024 - DOCK_HI_H) <= 2`, the same check as the compact path); at any other scale the stretched strip is drawn. Retro is unchanged (202 against 203 passes).

## Apps that grow with the screen

Most apps place things from `W` and `H` and simply show more. Two had fixed blocks that left big gaps in Sharp; they now grow, and are pixel for pixel the same in Retro (`H` is 468 there, 544 at most; both only change when `H > 544`, so Sharp with the keyboard open keeps Retro's sizes):

- **Offgrid ▸ Compass**: the box takes the extra height (224 → 404 across in Sharp, as far as the width allows), the arrow with it; the lines under it move down by as much.
- **Clock**: the clock and timer digits and the five time chips scale by `W / 402` (1.33 in Sharp), their rows by `H / 468`.

Left as they are (they only show empty space): System's app list for the dock (`AROWS 11`), Quick settings (a lot of room below the tiles).

## Sizes on the glass (KT5, 300 ppi)

| Measure | u | Retro px / mm | Sharp px / mm |
|---|---|---|---|
| `KT_ROW`, `KT_TARGET_MIN` | 48 | 128 / 10.8 | 96 / 8.1 |
| `KT_BUTTON_H` | 40 | 107 / 9.0 | 80 / 6.8 |
| most bottom-row buttons | 34 | 91 / 7.7 | 68 / 5.8 |
| row buttons ("Connect", "Turn on") | 30 | 80 / 6.8 | 60 / 5.1 |
| `KT_CHECK_BOX` | 28 | 75 / 6.3 | 56 / 4.7 |
| std font line | 22 | 59 / 5.0 | 44 / 3.7 |

DESIGN.md asks for touch targets of at least 34 × 34 (about 8 mm). Sharp makes that 5.8 mm: accepted for this optional mode only, and the setting says "smaller controls". Rows (48 u, 8.1 mm) stay fine; a checkbox's whole row is its target.

## Limits and what is left

- **Not tried on a Kindle**: the e-ink refresh, the speed (the logical screen has 1.77 × as many pixels to draw and convert), and touch at 5.8 mm buttons. The refresh logic works in panel pixels and doesn't care about the grid; in the simulator Quick settings sent one refresh more in Sharp.
- **Turned while running** stays at 1.48 until the next start (above).
- **Same physical size as Retro, but sharp** would need every size in 41 apps to scale by 4/3 (453 of 526 `kAdd` sizes are literals) and a 4/3 font set: 15–20 days, and the result shows no more than Retro does. Not planned.
- **On-screen keyboard and the BT keyboard bar** are stretched to the panel width as in Retro, at 75 % of Retro's height.
- Every new screen should be looked at in both styles (and on the 1264 × 1680 Paperwhite).

## Testing

- `sh tools/pixelstyle_test.sh` runs both start scripts under a desktop Lua with fake `PALM/pixelstyle` and `PALM/rotate` files and three panel sizes, and checks the grid handed to Palm OS (Retro exactly as before; Sharp; turned; too small; unknown words).
- In the simulator: write `sharp` to `vfs/app_card/PALM/pixelstyle` and start `pumpkin_sim.lua`; `SIM_PANEL=WxH` for other panels.
