# Usage log (screen time and reading)

PumpkinOS writes a few small logs of what you do on the device, for a "Wrapped" page and, later, for questions to Claude (an MCP server in the bridge, read only). **Nothing leaves the device from here**; the files are in `vfs/app_card/PALM/Usage` and are inside the encrypted data when encryption is on. Not tried on a device yet.

| File | One line each | Written by |
|---|---|---|
| `apps.log` | `<seconds> app <creator>`: this app came to the front. The lock screen is an app (`Klck`), so the time it was locked shows | libpumpkin (`pumpkin_front_app`) |
| `reading.log` | `<seconds> open <book key> <title>` and `<seconds> page <book key> <position> <total>` | Reader |

- The clock is the device's own (seconds since 1904 on its local time, what `TimGetSeconds` counts; Unix time is that minus 2082844800 and the zone's offset).
- Screen time of an app = the time between its line and the next one, without the time locked.
- Reading time = the time between the `page` lines of a book, left out where two are more than a few minutes apart.
- A file over 1 MB is kept as `.old` (apps.log) or starts again (Reader).
- **Off:** make an empty file `PALM/Usage/off` and nothing is recorded; the old lines stay until you delete them.
- Not logged: mail, calls, routes, training, anything you type.

Planned: highlights and notes, music, news and wiki reading, device (battery, storage, Wi-Fi time), a Wrapped page, and the MCP tools (`device_usage`, `device_reading`, `device_wrapped` ...).
