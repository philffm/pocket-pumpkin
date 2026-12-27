# A new app, step by step

Most apps here are the same shape: a small native Palm app that draws and asks, and a helper script on the Kindle that talks to the network. `apps/Template` is a working example; this page says what to change.

## 1. The app

1. Copy `apps/Template` to `apps/<Name>`. Rename `template.c`, then in the `Makefile` set `PROGRAM`, `SOURCE`, `APPNAME` and a new four-letter `APPID` (check `store/apps.txt` so it is not taken).
2. In the `.c` file change `BASE` (`/PALM/<Name>`), the title and the strings. Follow the design language in `design/LANGUAGE.md` (tokens in `apps/ktokens.h`) and add the app to `design/apps.json`. Draw with the helpers in `apps/kui.h` (`kText`, `kDrawButton`, `kAdd`, `kHit`, `kTitle`; double coordinates, 536 by 724 points). A choice at the right of the title is `kViewButton` and `kViewList` (pattern 6), never drawn by hand.
3. Draw only when something changed: the screen is e-ink and every redraw is a refresh. Compare a signature of the model file (`changed()` in the template) and for numbers that tick along, round them, as Ride does.
4. Replace `icon_large.bmp` and `icon_large_x2.bmp` (25 by 22 and 50 by 44 pixels, 2 colours, green 0,255,0 is transparent).

## 2. The helper

- A shell script `pumpkinos-kindle/<name>.sh`, started in `run.sh` like `ha.sh` (see the lines with `HAPID`; add its pid to both `kill` lines and a `pkill -f`) and listed in `monitor.sh`.
- It does nothing while `vfs/app_card/PALM/<Name>/active` is missing. While the app is open it writes `model` (one `a|b|c` line per row, Windows-1252) and `status` (`ok HH:MM`, `setup`, `error ...`), and takes lines from `request`.
- Use `pause N` instead of `sleep N` (`pause.sh`), and `PAUSE_LOCKED=1` if it only answers the app.
- Passwords and tokens live in a file in `/mnt/us/<name>.conf`, mode 600, outside the `pumpkin` folder so updates keep it. Never on a command line, never in a log.
- JSON: `package.path = "./lib/?.lua;" .. package.path; local json = require("json")` (`pumpkinos-kindle/lib/json.lua`, Lua 5.1; test with `lua lib/json_test.lua`).

## 3. Build and try

- Simulator: put the folder in the sim tree (`P/src/<Name>`), add it to `BASE_MODULES`, feed the model file by hand or with a fake server (see `tools/mailtest`).
- ARM: `/tmp/dk/arm_<Name>.sh` pattern (a copy of the script of another app). Then `store/apps/<Name>.prc`.

## 4. Ship

1. `store/apps.txt` line: `id|Name|Category|<Name>.prc|<APPID>|one short line`; a line in `store/changes.txt`; `python3 store/make_index.py store`.
2. `CHANGELOG.md`: new first section. A new app is a minor version (0.x), a small change a patch (0.x.y).
3. Add the helper and the lib folder to the staging folder and run `python3 pumpkinos-kindle/release.py <staging>`.
4. If the app needs a helper newer than the one on the Kindle, put "(needs 0.xx)" in its description in `store/apps.txt`.
5. Say "not tried on a device" in the changelog until it has been.
