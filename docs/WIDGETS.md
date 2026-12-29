# Widgets

**Status:** the session screen (the panel while the Kindle screen is off) and the Style pages are built; the Style pages are tried in the simulator only. The lock screen has the abstract clocks (below); lock widgets as cards are drawn, not built.

A widget is one line of text about one thing: the clock, the battery, the weather, a train, the next appointment, Mesh messages, what plays, your agents, a node, the session timer. `libkindle` (`pumpkinos-kindle/libkindle/widgets.h`) writes each line to `PALM/Widgets/lines/<id>` once a minute, only when it changed. A surface (today the session screen) reads the lines it is configured to show.

## Choose and order

**System ▸ Settings ▸ Home and lock screen ▸ Widgets**: a tick switches a widget on, `^` and `v` move it, **Update every** sets how often the panel is brought up to date (never, 5, 15 or 60 minutes). Done writes `PALM/Widgets/config`.

## Style

Some widgets have a **Style** button left of the arrows. It opens a page with the looks of that widget; the chosen one is black. A look changes only how the same facts are put into the line. The ones that are **quiet** leave the line empty until there is something to say.

| Widget | Looks |
|---|---|
| Clock and date | Exact (`07:12 MON 21 DEC`), Words (`ABOUT A QUARTER PAST SEVEN`, to the quarter), Part of the day (`EARLY MORNING`) |
| Weather | Line (`WEATHER 3 C  6 / 1  RAIN 2 H`), Today, Number, Only when it matters (rain, frost or heat) |
| Transit | Full, One line (without the arrival), Only when it matters (late or cancelled) |
| Agents | Compact (`AGENTS 2 NEED YOU`), Dots (`AGENTS *o-`: waits, runs, other), Number, Only when it needs me |

Agents is the widget that was called Claude. It still reads `PALM/Claude/feed.txt` (its id in the config stays `claude`); an agent that can write the feed's `s|name|state|percent|text` lines shows up the same way.

## The clock of the lock screen

**Widgets ▸ Clock and date ▸ Style** chooses what the lock screen shows instead of the big digits, which cost a redraw every minute: **Words** (about a quarter past seven), **Sun arc** (the sun on the day from 6 to 18, a ring at night), **One hand** (only the hour hand and three quarter dots), **Day bar** (24 blocks, the hours gone filled, stripes for the quarters), **Part of the day** (a sun or moon and a word), **No clock** (the date only) or **Exact digits** (the default). The word is kept in `PALM/Widgets/lockclock`. With any look but the digits the Lock app draws the screen again only when the picture would change (every 15 minutes, the sun arc every 30), so the e-ink panel rests. The rest of the lock screen (weather, next train, events) is still the fixed layout; lock widgets as cards are drawn, not built. Tried in the simulator only.

## The config

`PALM/Widgets/config` has one line per surface: `session 15 clock:words battery weather transit agenda mesh music claude:dots node timer`. After the surface name come the minutes, then the widgets in order. `id:style` names a look; the id alone is the first look. A widget that is switched off forgets its style. Other surfaces' lines (`lock`, `home`) are kept as they are.

## Test

`sh tools/widgets_style_test.sh` compiles `widgets.h` with a small `main` on this machine and checks each look against made-up weather and agent files.

## Add a look

1. In `widgets.h`, handle `wd_is("<id>", "<style>")` where the line is built.
2. In `apps/System/system.c`, add the look to `wdNsty`, `wdStyId`, `wdStyName` and `wdStyHelp` for that widget.
3. Add a check to `tools/widgets_style_test.sh`.

## The weather page

In **Today**, tap the weather. `weather.sh` writes `PALM/Weather/full` for it from Open-Meteo (forecast and air quality) and, for warnings, brightsky.dev (German Weather Service data; the place is sent rounded to about a kilometre). `now` and `days`, which other apps and the lock screen read, are unchanged.
