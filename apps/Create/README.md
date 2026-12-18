# Create (experiment, not released)

Describe an app, a model writes it, it runs sandboxed and looks like Palm OS.

- `kit.lua`: the sandbox and the widgets (the app's whole vocabulary).
- `mkprc.py Name Crtr app.lua out.prc`: packs kit and app into a database with one `LuaS` resource.
- `check.lua out.prc`: opens it with stand-in drawing and taps around (needs `lua`).
- `../../bridge/create.py "what you want" -o dir`: generates with Claude Code, or `--provider openai --base-url ... --model ...` with the key in `$CREATE_API_KEY`.
- `examples/`: `tally.lua`, and `hostile.lua` which has to stay harmless.

Needs two C changes, so far only in the simulator tree and not yet in `pumpkinos-kindle.patch`:

- `pumpkinos-create.patch`: every Lua state is capped at 32 MB (one big `table.concat` gets past the kit's own check).
- libpumpkin `script.c`, `pumpkin_script_main`, before `pumpkin_script_create`:

      if (code != sysAppLaunchCmdNormalLaunch) return 0;   // Lua apps only run when opened

The database is named `Create <creator>` (installing replaces by name, so a title must never be the name); Home shows the `tAIN` title.
`check.lua` runs on the computer's Lua (5.5 here) without the 32 MB cap; the device has Lua 5.3 with 32-bit integers.

Open: the Create app on the device (text input, install, change, delete), the bridge endpoint (to be refused over Funnel, like Allow), repaint flashing on e-ink, saving an app's data, an app icon, the changes above in the patch and an ARM build, the web demo, a device test. Limits of the sandbox: instructions and memory are bounded per call, but a pathological `string.find` pattern runs in C and is not.
