# Browser demo (WebAssembly)

The real PumpkinOS with this project's changes and apps, built for the browser with Emscripten. A static
page: copy `docs/demo/` to any web server (no server code, no database). It runs in a Kindle-shaped frame with the
same start screen as the device, the dock, and the apps Home, Date Book, Address Book, To Do, Memo Pad, Mail,
Clock, Calculator, Monitor, Search, Shelf, Sudoku, Crates, System and Preferences, with made-up data.
Shelf installs and removes the other store apps (not Puzzles, Vexed or the Unicode plug-in). Which apps are installed
is remembered in the browser; nothing else is stored.

- `docs/demo/` the finished page (about 8.6 MB, served by GitHub Pages from `docs/`). `index.html` registers `coi-serviceworker.js`, which gives the page the
  isolation WebAssembly threads need, so plain static hosting works (https or localhost).
- `pumpkinos-web.patch` the changes to the PumpkinOS source tree (apply to the tree that already has
  `pumpkinos-kindle/pumpkinos-kindle.patch`): the Kindle-style launcher runs in its own thread in the browser
  (`libos.c`), apps are linked into the page and found by creator (`pumpkin.c`, `webapps.c`), the dock is drawn
  as on the Kindle (`liblsdl2.c`), no IndexedDB (`main.c`), the page (`template.html`).
- Apps: copy `apps/*` into `src/`, and `apps/common.h` into the game folders that include it. Then, in that tree,
  `python3 genweb.py Home,Clock,... src` compiles the apps, renames global names two of them share and writes
  `webapps.c`, `webapps.mk` and `webren.mk` (it replaces the ones from the patch).
- `src/gendata.py <dir>` writes what Shelf installs from; copy `<dir>/PALM` into `src/emscripten/vfs/app_card/`.
- Build: `source ~/emsdk/emsdk_env.sh`, in `src/emscripten`: `make OSNAME=Emscripten pumpkin.html`. The file system
  (`vfs/`) holds the app PRCs from `store/` and the mock data, `vfs/app_card/PALM/setup_done` skips the first-start list.
- Not in the browser: anything that needs the device (Wi-Fi, Bluetooth, front light, the shell scripts behind
  Weather, Departures, Wiki and so on).
