# pocket-pumpkin

**A PalmOS reimplementation on your E-Reader.** Same system, new body: the apps of 1996, a finger instead of a stylus, your own Nextcloud instead of a cable. It runs [PumpkinOS](https://github.com/migueletto/PumpkinOS), an open-source reimplementation of Palm OS, so no Palm ROM is needed.

**[Try it in your browser](https://philffm.github.io/pocket-pumpkin/)** (live, with made-up data) · **[Watch the film](https://www.youtube.com/watch?v=2U1GoJCUU5Y)** (3:43) · [Install](#install) · [Docs](docs/README.md) · [Changelog](CHANGELOG.md)

![Photos: Palm OS on a Kindle in a teal case, running Claude, FreeCell, MineHunt, Phone, App Shelf and a software update](docs/photos/collage.jpg)

| 2 | 59 | 9 MB | 13–45 KB | 0 |
|---|---|---|---|---|
| devices tested so far, honestly | apps and packs in App Shelf | the download, Palm OS and its apps | what most apps weigh | Palm ROMs needed |

| Tested on | Screen | Palm OS draws at | Firmware |
|---|---|---|---|
| Kindle 11th gen (2022, basic) | 1072 × 1448 | 536 × 660 (Sharp) | 5.17 |
| Kindle Paperwhite 12th gen (2024) | 1272 × 1696 | 632 × 776 (Sharp) | 5.17.0 |

## Before you try it

- **Tested on two devices:** the Kindle 11th gen (2022, the basic model) and the Paperwhite 12th gen (2024, firmware 5.17.0). A user reports that Palm OS also runs on a Paperwhite 10th gen (2018), after editing a config file for the screen size; a user runs their own port on a Kindle 10th gen (2019, [ports by others](docs/DEVICES.md#ports-by-others)); no other model has been tried ([compatibility table](docs/COMPATIBILITY.md), [porting notes](docs/PORTING.md)).
- **You need a jailbroken Kindle** with KUAL ([which jailbreak for which Kindle: docs/JAILBREAK.md](docs/JAILBREAK.md), the wizard is at [kindlemodding.org](https://kindlemodding.org)), or on Véra, which has no KUAL, the scriptlets under [Start and stop](#start-and-stop) on **firmware 5.16.3 or later**, Wi-Fi, and about 35 MB free (more for apps and music). On older firmware Palm OS does not start; `pumpkin/kual.log` says why. Install at your own risk; see the [disclaimer](#disclaimer).
- **New releases are often not yet tried on a device**; the [changelog](CHANGELOG.md) says what changed.
- **Experimental:** Phone (SIP calls) and everything that uses a Bluetooth headset's microphone. Our own Bluetooth program `kbt` is in the package and does sound, a keyboard and mouse, calls and the link to a mesh node; the headset's microphone also needs two kernel modules built for your firmware, which are not shipped ([docs/BLUETOOTH.md](docs/BLUETOOTH.md)).

## What's in it

| | |
|---|---|
| **Organizer** | Home · Date Book · Address Book · To Do · Memo Pad · Today · Lock screen · Emergency pass · Family |
| **Reading** | Reader (with free books) · Wiki · Wikivoyage · Videotext · Web · News · Highlights · Knowledge · Dict |
| **Services** | Nextcloud · Mail · Chat · Mastodon · Bluesky · Mesh · Home Assistant · Phone · Transit · Weather · Claude |
| **Sound** | Listen: music · internet radio · podcasts · Bluetooth speakers and headphones · Alarm |
| **Games** | NoBoredGames (games on your friends' phones, the Kindle is the table) · Backspin · Mahjong · Mainhattan · Synergy · FreeCell · Sudoku · Nonogram · 2048 · MineHunt · Vexed · Lights Out and more |
| **Tools** | Calculator · Clock · Note Pad · Expense · Offgrid · Desk and Mac · Graffiti teacher · learning apps · Settings |
| **Your own** | **Create**: describe an app, an AI writes it, it runs sandboxed · **Community**: apps sent in as [pull requests](community/README.md) · your old Palm `.prc` files |

The organizer comes with the package; most of the rest is one tap away in **App Shelf**, the built-in store. All of it, one by one: [docs/FEATURES.md](docs/FEATURES.md).

| Lock screen | Quick settings | Settings | Mahjong |
|---|---|---|---|
| ![Lock screen](docs/shots/lock.png) | ![Quick settings](docs/shots/quick.png) | ![Settings](docs/shots/settings.png) | ![Mahjong](docs/mahjong.png) |

*Simulator pictures with sample data.*

## A few things it can do

- **A Bluetooth headset microphone on a Kindle.** The Kindle has no microphone and Amazon's Bluetooth only plays to headphones. A small kernel module and our own hands-free program get the earbuds' microphone working, for voice input and calls. Experimental ([docs/BLUETOOTH.md](docs/BLUETOOTH.md)).
- **Claude from the sofa.** Chat, and follow your Claude Code sessions: what runs, what needs you, permission requests to allow or deny. It talks to a [bridge on your computer](bridge/README.md).
- **Your own cloud.** Two-way sync of calendars, contacts, notes and Deck boards with Nextcloud, set up by scanning a QR code ([docs/NEXTCLOUD.md](docs/NEXTCLOUD.md)).
- **Apps in a few dozen kilobytes.** The music player's screen, with radio, offline library and animated "now playing" pictures, is 42 KB.

## Palm got a lot right

Ideas from the 1990s that fit e-ink remarkably well:

- **Cost follows frequency.** What you do every hour takes one tap.
- **No save button, no file manager, no quit.** What you write is kept; you switch apps and come back.
- **One screen, one job.** Few menus, few dialogs, nothing that moves.
- **Leaving things out is a feature.** Pick the few things that matter and do those well.

## How it got smooth

| What | Before | After | Measured |
|---|---|---|---|
| Turning ten Wiki pages and back (CPU ticks) | about 4,500 | 726 | Kindle, one run each |
| The same, compiled for the chip | 718 | 520 | Kindle, one hand-run |
| Programs started per second by the idle USB watcher | 15 to 20 | about 0.4 | after: in a VM |
| Drawing the whole dock strip | 21.6 ms | 4.0 ms | simulator |

Single hand-run tests, not benchmarks. The milestones are on the [project page](https://philffm.github.io/pocket-pumpkin/), the longer story in [docs/STORY.md](docs/STORY.md).

## Install

**Just jailbroken? Pick your way:**

| You have | Do this |
|---|---|
| **KUAL** (most jailbreaks) | Copy the package over USB, then KUAL ▸ **Pocket Pumpkin ▸ Start Pocket Pumpkin** (below, "Over USB") |
| **KOReader** | Turn on its SSH server (Tools ▸ Network ▸ SSH server, port 2222) and use the "Over SSH" lines below |
| **Paperwhite 2024 with Jobman** (SpiderCat, no KUAL) | Jobman starts an SSH server; follow [docs/INSTALL-PAPERWHITE-2024.md](docs/INSTALL-PAPERWHITE-2024.md), it is step by step |
| **Nothing yet** | Jailbreak first ([kindlemodding.org](https://kindlemodding.org)); on firmware below 5.16.3 Palm OS does not start |

You need what [Before you try it](#before-you-try-it) lists. SSH is optional; KOReader has a server for it (Tools ▸ Network ▸ SSH server, port 2222).

**Over SSH** (on the Kindle):

```sh
cd /mnt/us && { curl -fL -o p.tgz https://raw.githubusercontent.com/philffm/pocket-pumpkin/main/dist/pumpkin-kindle-armhf.tar.gz || curl -fLk -o p.tgz https://raw.githubusercontent.com/philffm/pocket-pumpkin/main/dist/pumpkin-kindle-armhf.tar.gz; } && sha256sum p.tgz
```

The checksum it prints has to be the one in [`dist/latest.txt`](dist/latest.txt) (the second try is for Kindles that cannot verify GitHub's certificate, so this check matters). If it is, unpack:

```sh
cd /mnt/us && tar xzf p.tgz && rm p.tgz
```

**Over USB**: download [`dist/pumpkin-kindle-armhf.tar.gz`](dist/pumpkin-kindle-armhf.tar.gz), unpack it, and copy `pumpkin` to the root of the Kindle drive and `extensions/palmos` **into** the `extensions` folder that is already there.

**Merge, never replace.** Replacing the Kindle's `extensions` folder removes your other KUAL extensions, and replacing `pumpkin` removes all your Palm data. (The Mac's Finder replaces a folder instead of merging it.) Eject the drive before unplugging.

Either way you get `/mnt/us/pumpkin` (Palm OS) and `/mnt/us/extensions/palmos` (the KUAL menu).

**Kindle Paperwhite 12th generation (2024)** without KUAL (SpiderCat and Jobman): [docs/INSTALL-PAPERWHITE-2024.md](docs/INSTALL-PAPERWHITE-2024.md).

## Start and stop

- **Start**: open KUAL and choose **Pocket Pumpkin ▸ Start Pocket Pumpkin** (the menu was called PumpkinOS before 1.4.1). Over SSH, run `/mnt/us/pumpkin/run.sh` instead. A start question follows with three chips at the bottom: BACK, START (QUIT KINDLE UI) and START (see [docs/INSTALL-PAPERWHITE-2024.md](docs/INSTALL-PAPERWHITE-2024.md)).
- **Start from the library, as a book** (works with KUAL too, and is the way where there is no KUAL: Véra and other jailbreaks that do not bring it; works on a WinterBreak Kindle with the Hotfix, where the library runs `.sh` books itself; **not yet tried on one without KUAL**): copy `PocketPumpkin.sh` from `pumpkin/scriptlets` into the `documents` folder of the Kindle. It carries a title and a cover (the same header Jobman's own script has) and shows up in the library like a book; open **Pocket Pumpkin** to start Palm OS. There is no Stop book: while Palm OS runs the library is not on screen, and the Home key in Palm OS (or the book Back to Kindle in Reader) gives the Kindle back. If nothing happens, `pumpkin/kual.log` says why, and a report in the [issues](https://github.com/philffm/pocket-pumpkin/issues) helps a lot.
- **Stop**: in Home, open the menu (the ☰ icon in the dock) and choose **Exit to Kindle**, or open the book **Back to Kindle** in Reader and tap TAP TO QUIT. This returns you to KOReader if it was running, otherwise to the Kindle home screen. KUAL also has **Stop Pocket Pumpkin**.

While Palm OS runs, the Kindle's own UI is paused. KOReader is closed (it holds the touchscreen for itself) and started again when you exit Palm OS; its SSH server keeps running.

Then: [how to use it](docs/USING.md) (Graffiti, locking, settings, Nextcloud set-up, troubleshooting).

## Update and uninstall

**Update** on the Kindle: open **System** and install the new release there; it needs only Wi-Fi ([docs/UPDATES.md](docs/UPDATES.md)). Your data, in `pumpkin/vfs`, is kept. By hand: choose **Exit to Kindle** first, then use the same command as for installing; over USB, back up `pumpkin` and copy the new files into it, do not replace the folder.

**Uninstall:** Choose **Exit to Kindle**, then delete `pumpkin/` and `extensions/palmos/` from the Kindle, and if you no longer want them `palm/` (your own apps and offline music), any `*.conf` files you or Palm OS put at the top of the drive (they hold app passwords and tokens: revoke those too) and `pumpkin-update.tgz`. To keep your data, copy `pumpkin/vfs` first (with encryption on, also `pumpkin/vault.enc`).

## Build and contribute

- Send in a small app: [community/README.md](community/README.md).
- Build it yourself: [docs/BUILDING.md](docs/BUILDING.md), [a new app step by step](docs/NEW-APP.md), [architecture](docs/ARCHITECTURE.md), [design system](design/README.md).

## Support the project

[Buy my Kindle notebook case as a 3D file](https://byphil.eu/case).

## Disclaimer

This is an unofficial hobby project. You use it **at your own risk**.

- **No warranty.** The software and documentation are provided "as is", without warranty of any kind, express or implied, including fitness for a particular purpose (see sections 15 and 16 of the [GPL-3.0](LICENSE)).
- **No liability.** To the extent permitted by applicable law, the authors and contributors are not liable for any damage or loss arising from installing or using it. That includes a bricked or damaged device, data loss or leaked data, battery drain, lost warranty or account restrictions, costs from calls or online services, and missed alarms, appointments or connections.
- **Your device, your decision.** Jailbreaking and modifying an e-reader may breach the maker's terms of use and may void your warranty. Check what applies to you, and back up your data first.
- **Don't rely on it where it matters.** It is not a medical device: the Body cards and the Emergency pass are no substitute for professional help. Phone is experimental and must not be counted on for emergency calls. Alarm, timetables and travel information can be wrong or fail.
- **Third parties.** Not affiliated with, endorsed by or supported by Amazon, Palm, Kobo, PocketBook, reMarkable, Anthropic or any other company named here. Names and trademarks belong to their owners.

Palm and Palm OS are trademarks of others. This is an independent project.

## Licenses

PumpkinOS is GPL-3.0, and so are the PumpkinOS changes and Kindle modules here ([LICENSE](LICENSE)). Bundled apps keep their own licenses, which are listed in `pumpkin/licenses/`:

- Vexed: GPL-2.0
- Simon Tatham's Puzzles: MIT
- qrcodegen by Nayuki: MIT
- FBInk: GPL-3.0
- DejaVu Sans (the font of the encryption screens and of the larger reading text, `apps/readfonts`): Bitstream Vera license

The Bluetooth kernel module in `tools/btmic/kmod` is GPL-2.0. `kbt` (`tools/kbt`) and `meshd` (`tools/mesh`) are our own code, statically linked with musl (MIT), and go into the package. The older `btphone` and `btmusic` in `tools/btmic` are built on [BTstack](https://github.com/bluekitchen/btstack), which is free for personal, non-commercial use only and not included here; they are not needed with `kbt`, and no ready-made binaries of them are distributed.

The games written for this port (Mainhattan, Synergy, 2048, Four in a Row, Lights Out), Home, Nextcloud, Deck, Claude, Calculator, Note Pad, Expense, Clock, Transit, Emergency, Travel, Wiki, Body, Intro and Lock are GPL-3.0. Transit uses timetables from [Transitous](https://transitous.org/sources/) (address data © OpenStreetMap contributors) and map outlines from Natural Earth (public domain). Body's health texts contain public sector information licensed under the Open Government Licence v3.0 ([docs/BODY.md](docs/BODY.md)). Wiki shows text by the Wikipedia and Wikivoyage authors (CC BY-SA 4.0). The Claude app is a fan project, not made by Anthropic. The Intro's pictures are drawn in the project's design canvas (pixel font: Press Start 2P, SIL OFL); `apps/Intro/tools` renders and packs them.
