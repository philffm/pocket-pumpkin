# Browser demo (WebAssembly)

The real PumpkinOS with this project's changes and apps, built for the browser with Emscripten. A static
page: copy `docs/demo/` to any web server (no server code, no database). It runs in a Kindle-shaped frame with the
same start screen as the device, the dock, and the apps Home, Date Book, Address Book, To Do, Memo Pad, Mail,
Clock, Calculator, Monitor, Search, Shelf, Sudoku, Crates, System and Preferences, with made-up data.
On a first visit these store apps are installed too: Reader (two made-up books), Note Pad, Graffiti, Emergency,
Expense, Travel, Knowledge, Wiki, Highlights, Body, 2048, FreeCell, MineHunt and Nonogram.
Shelf installs and removes the other store apps (not Puzzles, Vexed, the Unicode plug-in, Mesh, Bluesky, Listen,
Offgrid, Create, Games or the community apps: they need a node, a server, an AI or a runtime the browser build lacks).
Which apps are installed is remembered in the browser; nothing else is stored.

- `docs/demo/` the finished page (about 10 MB, served by GitHub Pages from `docs/`). `index.html` registers `coi-serviceworker.js`, which gives the page the
  isolation WebAssembly threads need, so plain static hosting works (https or localhost).
- The page answers in place of the device's helper scripts: Shelf (`shelf.sh`), Reader (`books.sh`: the books come
  converted in `vfs/app_card/PALM/Reader/demo/<key>/`, made with `books.lua split`) and Read later (no account).
- Default apps: `DEFAULTS` in `index.html`, by version. A new set goes under the next number with `DEFAULTS_V` raised;
  a returning visitor gets each newer set once (`pocket-pumpkin.apps.defaults` holds the version they have), so what
  they removed afterwards stays removed.
- `pumpkinos-web.patch` the changes to the PumpkinOS source tree (apply to the tree that already has
  `pumpkinos-kindle/pumpkinos-kindle.patch`): the Kindle-style launcher runs in its own thread in the browser
  (`libos.c`), apps are linked into the page and found by creator (`pumpkin.c`, `webapps.c`), the dock is drawn
  as on the Kindle (`liblsdl2.c`), no IndexedDB (`main.c`), the page (`template.html`).
- Apps: copy `apps/*` into `src/`, the shared headers (`apps/*.h`, among them `kui.h`, `tz.h`, `readfont.h`) into
  `src/` and over the copies some app folders keep (`common.h` in the game folders). Search, like Departures, needs
  Date Book's `DateDB.c` and its headers beside its source. Then, in that tree,
  `python3 genweb.py Home,Clock,... src` compiles the apps, renames global names two of them share and writes
  `webapps.c`, `webapps.mk` and `webren.mk` (it replaces the ones from the patch).
- `src/gendata.py <dir>` writes what Shelf installs from; copy `<dir>/PALM` into `src/emscripten/vfs/app_card/`.
  Every store app it lists must be linked by `genweb.py` (its `NOT_HERE` leaves out the rest).
- Build: `source ~/emsdk/emsdk_env.sh`, in `src/emscripten`: remove `pumpkin.html`, `.js`, `.wasm` and `.data`
  (the rule does not see changes in `vfs/`), then `make OSNAME=Emscripten pumpkin.html`. Copy `pumpkin.js`, `.wasm`
  and `.data` together and raise the `?v=` in `index.html` (two places). The file system (`vfs/`) holds the app PRCs
  from `store/` and the mock data, `vfs/app_card/PALM/setup_done` skips the first-start list.
- Not in the browser: anything that needs the device (Wi-Fi, Bluetooth, front light, the shell scripts behind
  Weather, Departures, Monitor's measurements and so on).
