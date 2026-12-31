# Smart home: one layer for Listen and Home Control (design, not built yet)

Home Control should work with whatever is at home, and Listen should control radios and speakers. Both use one layer, so
a system is taught to it once.

## Shape

Palm apps do not talk to the network; a helper script does, through files (as `ha.sh` does today).

- `pumpkinos-kindle/smarthome.sh`: one helper with one **driver** per system. A driver does three things: find, read, act.
- `apps/smarthome.h`: reads the devices and writes the commands. Listen and Home Control include it.

Files in `PALM/SmartHome/`:

| File | Content |
|---|---|
| `sources` | systems found or set up: `driver\|address\|name\|state` (`ok`, `needs sign-in`, `no answer`) |
| `devices` | one line a device: `source\|id\|kind\|room\|name\|state\|value\|unit\|can` (Windows-1252) |
| `request` | commands from the apps: `set <source> <id> <what> <value>`, `find` |

`kind` is `light`, `switch`, `cover`, `sensor`, `scene`, `speaker` or `printer`; `can` lists what a device takes
(`power`, `volume`, `mute`, `mode`, `preset`, `run`). Apps draw from `kind` and `can` only, never from the driver's name.

## Drivers

| Driver | Found by | Needs | From |
|---|---|---|---|
| Home Assistant | mDNS `_home-assistant._tcp` | a long-lived token, typed once | `ha.sh` |
| SmartRadio server | address in a file (it announces nothing) | nothing on the home network | `smartradio.sh` |
| AirPlay speakers | mDNS `_raop._tcp` (`bin/raopsend -l`) | no password, no encryption | `audio.sh` |

Secrets stay outside the `pumpkin` folder, in `/mnt/us/*.conf`, as today.

## Order

1. The helper and `smarthome.h`, with the two drivers that exist.
2. Listen: a Radios tab for every `speaker`.
3. Home Control on the same layer; without Home Assistant it shows what the other drivers have.
4. Remove what the steps above replace (`ha.sh`, `smartradio.sh`, the separate SmartRadio app, which was never released).
