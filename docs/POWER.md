# Power modes

Settings ▸ Lock and power ▸ **Power mode** sets what the Kindle does when you stop touching it.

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

Test: `tools/power_test.sh` (power.sh with a stand-in `lipc-set-prop`).
