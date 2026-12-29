# Power modes

System ▸ Settings ▸ Battery and sleep ▸ **Power mode** sets what the Kindle does when you stop touching it.

| Mode | Light dims | Locks after | Wi-Fi while locked | Sleep |
|---|---|---|---|---|
| Normal (also with no setting) | no | never | stays on | as set in Power saving |
| Balanced | after 30 s, if the light is above level 14 | 5 min | off after 2 min | as before |
| Saver | after 15 s, if the light is above level 7 | 1 min | off at once | as before |
| Maximum | as Saver | 1 min | off at once | the Kindle really sleeps (Power saving on) |

The mode only sets the values below; each can be changed on its own afterwards in the same group.

- **Dimming** is in libkindle: the light goes to a third of its level (not below 1) and comes back at the first touch or at unlock. Setting the light in Home while dimmed wins.
- **Lock after** is the existing setting (`PALM/autolock`, minutes).
- **Wi-Fi off while locked** is `power.sh`. It does not switch Wi-Fi off while music plays or in a quiet hour, and it only switches on again what it switched off itself. SSH, mail and sync need Wi-Fi: with it off they wait until the unlock.
- Maximum writes `PALM/powersave` (and removes `touchwake`): no clock on the lock screen, the power button unlocks.

Measured on the Kindle (screen on, no cable, 15 s each, ±20 mA between runs):

| Front light | Wi-Fi on | Wi-Fi off |
|---|---|---|
| 0 | 63 mA | 16 mA |
| 12 | 71 mA | 21 mA |
| 24 | 93 mA | 56 mA |

## Flight mode, and Wi-Fi that stays off

On the Kindle, `lipc-set-prop com.lab126.cmd wirelessEnable 0` is flight mode: the Kindle shows its plane icon afterwards, also outside Palm OS. The power mode and the quiet hour use it to switch Wi-Fi off, so they must also switch it on again.

- **Flight mode** (Quick settings ▸ **Flight mode**, filled when on) is the file `PALM/flightmode`. `power.sh` switches Wi-Fi off and asks `audio.sh` to switch Bluetooth off (the request System's Bluetooth tile sends). Tapping the tile again, or the Wi-Fi tile (it then says "Flight mode"), removes the file: Wi-Fi comes back, and Bluetooth only if it was on before (kept in `PALM/Radio/flight`). It lasts over a restart of Palm OS or the Kindle, and stays on when you leave Palm OS. While it is on, the power mode and the quiet hour switch nothing, and helpers that need the network just find none.
- **Healing**: when Palm OS starts and when it ends, `power.sh heal` looks at `wirelessEnable`. If it is 0 and you did not choose flight mode, it switches it on and writes one line to `pumpkin/radio.log` (the reason and who had it off; no network names). That repairs a Wi-Fi left off because Palm OS crashed or the Kindle restarted while the power mode or a quiet hour held it. It also turns on a Wi-Fi that you switched off with the Wi-Fi tile or in the Kindle's own settings: for Wi-Fi that stays off, use Flight mode. If the Kindle gives no clear answer (property missing or odd), nothing is switched, except that a marker of ours (`PALM/Radio/power`, `PALM/Radio/quiet`) says it was us. It asks up to three times, a second apart.
- Markers: `/tmp/power-wifi-off` and `/tmp/quiet-wifi-off` as before, and `PALM/Radio/power`, `quiet`, `flight`, which survive a restart. With encryption, `PALM` lives in the vault and a marker is kept only once the vault was sealed (at lock or exit); the heal does not need it.

Not yet tried on a Kindle: whether `wirelessEnable 0` also stops Bluetooth (flight mode asks for Bluetooth off on its own anyway, and power mode and quiet hour never touch it); whether `wirelessEnable` reads back as `0`/`1` on every firmware; how fast Bluetooth reports "enabled" in `PALM/Audio/bt`, which flight mode reads to remember it.

Test: `tools/power_test.sh` (power.sh and quiet.sh with stand-in `lipc-set-prop` and `lipc-get-prop`; `SH=dash` or `SH="busybox sh"` for other shells).
