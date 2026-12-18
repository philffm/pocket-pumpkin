# Create

Describe an app, an AI writes it, it runs sandboxed and looks like Palm OS. Not yet tried on a device.

- On the Kindle: the Create app (`create.c`) installs what comes back; `pumpkinos-kindle/create.sh` and `create.lua` ask an AI:
  an account with the use `ai` (Accounts > AI server: server, model, key), else the Claude bridge (`POST /create`, own network only).
- A made app is a database `Create Zxxx` with one `LuaS` resource (the description plus `kit.lua`) and its title in `tAIN`.
- `kit.lua`: the sandbox and the widgets, the app's whole vocabulary. `guide.txt`: what the model is told (in the package as `lib/create_guide.txt`).
- On a computer: `bridge/create.py "what you want" -o dir` (or `--provider openai`), `mkprc.py`, `check.lua`. `examples/hostile.lua` has to stay harmless.
- System side, in `pumpkinos-kindle.patch`: every Lua state is capped at 32 MB; a Lua app runs on a normal launch only.

Only the bridge route checks a new app and has the model fix it; with an AI account a broken app says so when opened, and Change repairs it.
- The state is saved after every tap in `PALM/Create/data-Zxxx` (kit.lua; 16 KB at most) and deleted with the app.
- The icon is a few shapes in the app's `--|` lines; `create.c` and `mkprc.py` copy them into a `tISH` resource, and Home renders it in each icon style (`apps/Home/shapeicon.h`).

Open: the web demo, a device test (also repaint flashing). A pathological `string.find` pattern runs in C and is not stopped.
