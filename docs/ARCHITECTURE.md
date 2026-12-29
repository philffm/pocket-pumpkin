# Architecture

How the port is put together, where each kind of change belongs, and the rules that keep it small and fast. Read this before adding a feature. INTERNALS.md has the details of individual mechanisms.

## Layers

```
 Kindle (FBInk, evdev, lipc, powerd)                     device, not ours
 ─────────────────────────────────────────────────────────────────────────
 run.sh            start/stop, KOReader hand-off, battery, Kindle launch,  shell
 bootui            boot screen until the first frame; `-q` adds the start question (BACK / START (QUIT KINDLE UI) / START),
                    the answer goes to /tmp/bootui.choice, run.sh acts on it (pumpkin/start sets the chip that starts chosen)
 vault             optional encrypted storage (own tmpfs)
 ncsync.sh         Nextcloud sync daemon (files in, files out)
 weather.sh        lock screen weather (Open-Meteo)
 shelf.sh          App Shelf downloads (store/ on GitHub, SHA-256 checked)
 ─────────────────────────────────────────────────────────────────────────
 libkindle         window provider: scale, gray, waveform, touch, power,  C, own file
                   hi-res dock composite, dark mode, light, touch wake
 ─────────────────────────────────────────────────────────────────────────
 PumpkinOS + patch libpumpkin (Palm OS API), libos, dia.c (Graffiti,      C, upstream + patch
                   dock, keyboard), Form/Window/Event fixes, ExgMgr beam
 ─────────────────────────────────────────────────────────────────────────
 apps/             Home, Lock, Intro, NCSync, Note Pad, Calc, Clock,      Palm OS apps (PRC)
                   Expense, games; shared kui.h / common.h
```

Each layer talks to the next through one narrow channel, and that is deliberate:

| From → to | Channel | Examples |
|---|---|---|
| apps → shell / libkindle | small files under `vfs/app_card/PALM/` | `light`, `dark`, `wake`, `touchwake`, `Kindle/launch`, `Nextcloud/settings`, `Weather/place`, `Shelf/request` |
| shell → apps | small files under `PALM/` | `battery`, `net`, `light_now`, `Kindle/programs`, `Nextcloud/status` |
| libkindle → PumpkinOS | window-provider events | touch, keys (F7 lock, F8 unlock), power FIFO |
| PumpkinOS → libkindle | textures | the app screen and the DIA texture (320 × 206, drawn inverted) |

No sockets, no shared memory, no new IPC. A new feature that needs to cross a layer uses a file in `PALM/` that one side writes and the other polls cheaply (stat, at most once a second), or an existing event.

## Screen geometry

The numbers here are those of *Larger* (Retro). The default, *More space* (Sharp), makes the logical screen exactly half the panel ([SHARP.md](SHARP.md)), and the dock is one row by default.

- Logical screen 402 × 544 (double density), so the 1072 × 1448 panel is filled at one uniform scale (S = 1072/402 ≈ 2.667, nearest neighbour).
- DIA: 320 wide. The Graffiti area (130 rows) is centered; the dock (76 rows: icon row 30, buttons 46) and the keyboard or light-and-sound panel (208 rows) are stretched to the full screen width by libkindle. The dock was 94 rows until 0.17.
- App area: 338 rows with Graffiti open, 468 with it closed. Apps learn the size from `winDisplayChangedEvent`; `FrmFitToDisplay` re-lays out forms, so no app may assume 160 or 320.
- The display bitmap of every task is allocated for the tall size at launch, so closing Graffiti never reallocates.

Changing any of these numbers touches: `dockgen/gen.py` (W, H, ROW and the panel-pixel sizes), `dia.c` (`DIA_GHEIGHT`, button height), `libkindle` (`DOCK_TEX_H`). Regenerate `dock_img.h` / `dock_hi.h` and copy them to libpumpkin, libkindle and libkindlesim.

## Where a change belongs

| You want to… | Put it in | Not in |
|---|---|---|
| change how something looks on e-ink (refresh, waveform, sharpness) | libkindle | apps |
| fix a Palm OS API bug or add an API | libpumpkin, in the patch | a workaround in each app |
| add a Kindle integration (light, power, launching) | run.sh or libkindle, plus a `PALM/` file | PumpkinOS |
| add a user feature | a Palm app in `apps/` using `kui.h`, offered in App Shelf (`store/`) unless everyone needs it | libpumpkin, the base package |
| change the dock or keyboard | `dockgen/`, `kbd/`, `dia.c`, `pumpkin_kbd_draw` in pumpkin.c | app code |
| sync something | `ncsync.sh`, with a switch in `PALM/Nextcloud/settings` | apps talking HTTP |

Everything must keep working without Nextcloud and without encryption.

## Rules

1. **One copy of each piece of code.** The repo keeps the patch, `libkindle.c`, `libkindlesim.c` and `apps/`. Shared app helpers go in `kui.h`/`common.h`, not copied into an app.
2. **Generated files stay generated.** `dock_img.h`, `dock_hi.h`, `kbd_font.h`, `intro_data.h`, `font8x16.h`, icons: edit the generator, never the header, and commit both.
3. **E-ink first.** Draw once, change only what changed. No animation loops in apps; timers at most once a second (Clock), sleep otherwise. Full-screen redraws are fine only on screen changes.
4. **Fast paths, not special cases.** Hot drawing goes through the fast span fill (`BmpFillSpan16`) and the dirty-rectangle refresh. Before adding a per-pixel loop, check callgrind (BUILDING.md); 12 Home page turns cost 3.1 G instructions today, and should not grow.
5. **Polling is cheap or absent.** stat() a file at most once a second; never read or parse in a tight loop.
6. **Secrets stay on the device.** The Nextcloud password is only in `/mnt/us/sync.conf` (mode 600; before 0.82.4 `nextcloud.conf`, which is still read when there is no `sync.conf`). Tests never touch it.
7. **Upstream-shaped patch.** Changes to PumpkinOS are small and marked `kindle-palmos:` in a comment, so the patch rebases and each hunk explains itself.
8. **Design first.** New screens get variants on the design canvas before code.

## Performance budget

| Path | Cost today | Notes |
|---|---|---|
| Home page turn | ≈ 0.26 G instructions | was 0.66 G before fast spans |
| hot spots left | `BmpGetSetCommonField` (per-pixel icon drawing), libkindle scaling ≈ 20 % | next candidates |
| keyboard | drawn once at start (3 pages) | presses invert one key |
| e-ink | GC16 for big areas, DU for small pen-down updates, A2 while scrolling | flash every 20 refreshes (8 in dark mode) or on a big change |

## Known debt

- The DIA is 320 wide, so the two-row compact dock uses 853 of the panel's 1072 px and the sides repeat the edge color (the keyboard and the one-row dock are stretched or drawn across the whole width). A wider DIA would need dia.c's texture, the dock artwork and the touch mapping changed together.
- Forms are stretched in height, not in width: Palm forms keep their 160-px design width.
- Keyboard glyphs are blended per pixel at start. Fine once; don't reuse that loop for anything drawn often.
- `KINDLE_LAYOUT=bar` is unmaintained.

## Diagrams

Four layers talk through one narrow channel each: the Palm apps and the shell scripts only exchange small files under `PALM/`, so no app ever holds a password or opens a network connection. The diagrams are UML in Mermaid (GitHub draws them).

**Components**

```mermaid
flowchart TB
  subgraph Kindle["Kindle (not ours)"]
    FB[FBInk / e-ink panel]
    EV[evdev touch and keys]
    LIPC[lipc, powerd, KOReader, KUAL]
  end
  subgraph Shell["Shell layer (pumpkin/*.sh)"]
    RUN[run.sh: start, stop, update, hand-off]
    BOOT[bootui: boot and update screens]
    VAULT[vault: optional encryption]
    D["daemons: ncsync, weather, shelf,<br/>ha, rss, mpd, mastodon"]
  end
  subgraph Native["Native layer (C)"]
    LK[libkindle: scaling, waveforms,<br/>dark mode, dock, touch, power]
    PO[PumpkinOS + patch:<br/>Palm OS API, Graffiti, keyboard]
  end
  subgraph Apps["Palm apps (PRC)"]
    CORE[Home, Lock, System, PIM apps]
    STORE[App Shelf apps: games, Deck,<br/>News, Mastodon, Mahjong ...]
  end
  CONF[("/mnt/us/*.conf<br/>tokens, mode 600")]
  NET(("Nextcloud, GitHub store,<br/>Mastodon, Home Assistant,<br/>Open-Meteo, RSS, MPD"))
  PALM[("vfs/app_card/PALM/<br/>request and status files")]

  RUN --> BOOT & VAULT & D & PO
  PO --> LK --> FB
  EV --> LK
  RUN --> LIPC
  CORE & STORE -->|Palm OS API| PO
  CORE & STORE <-->|write request, read status| PALM
  D <-->|poll| PALM
  D --> CONF
  D <-->|HTTPS| NET
```

**An app asks for something from the network** (Mastodon here; News, Home Control, App Shelf and the Nextcloud sync work the same way)

```mermaid
sequenceDiagram
  actor You
  participant App as Mastodon app (Palm OS)
  participant Files as PALM/Mastodon/
  participant Daemon as mastodon.sh
  participant Conf as /mnt/us/mastodon.conf
  participant Server as Mastodon server
  You->>App: tap Refresh
  App->>Files: append "home" to request
  App->>Files: read status (busy)
  loop every 2 s
    Daemon->>Files: request there?
  end
  Daemon->>Conf: read token
  Daemon->>Server: GET /api/v1/timelines/home
  Server-->>Daemon: JSON
  Daemon->>Files: write home (one line per post), status "ok"
  App->>Files: status changed: read home
  App-->>You: draw the timeline
```

**A software update** (System app)

```mermaid
sequenceDiagram
  actor You
  participant Sys as System app
  participant Shelf as shelf.sh
  participant GH as GitHub (dist/)
  participant Run as run.sh
  participant Boot as bootui
  You->>Sys: Install 0.32
  Sys->>Shelf: PALM/Update/request "install"
  Shelf->>GH: download package, check SHA-256
  Shelf-->>Sys: state "ready"
  Sys->>Run: PALM/Kindle/launch = update, close Palm OS
  Run->>Boot: bootui -u 0.32 (floppy, progress bar)
  Run->>Run: unpack over pumpkin/, data stays
  Run->>Run: exec the new run.sh
  Run-->>You: Palm OS starts again, new version
```

**What runs on the Kindle**

```mermaid
stateDiagram-v2
  [*] --> KindleUI
  KindleUI --> PalmOS: KUAL or SSH starts run.sh
  KOReader --> PalmOS: KUAL (KOReader is closed, remembered)
  PalmOS --> PalmOS: lock screen while the Kindle sleeps
  PalmOS --> Updating: System > Install
  Updating --> PalmOS: new run.sh
  PalmOS --> KOReader: Home > Kindle > KOReader, or back where you came from
  PalmOS --> KindleUI: Exit to Kindle
  PalmOS --> KUAL: Home > Kindle > KUAL
```

**A turn in Mahjong** (the engine runs the computer players until you are needed)

```mermaid
stateDiagram-v2
  [*] --> Draw
  Draw --> YourTurn: you drew
  Draw --> AITurn: a computer player drew
  Draw --> HandOver: the wall is empty
  AITurn --> HandOver: self-drawn win (3 faan or more)
  AITurn --> Draw: kong, replacement tile
  AITurn --> Resolve: discard
  YourTurn --> Resolve: discard
  YourTurn --> Draw: kong
  YourTurn --> HandOver: Mahjong!
  Resolve --> Claim: you may win, pung, kong or chow
  Claim --> HandOver: Mahjong!
  Claim --> YourTurn: pung or chow
  Claim --> Resolve: Pass
  Resolve --> HandOver: a computer player wins
  Resolve --> AITurn: a computer player pungs or chows
  Resolve --> Draw: nobody claims, next player
  HandOver --> Draw: Next hand
  HandOver --> [*]: last round played
```
