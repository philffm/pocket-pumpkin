# Contributing: "I have a Kindle that is not on the list, where do I start?"

You do not need to know Palm OS or C to be useful. The most valuable thing anyone can do is **try it on a new device and report what happened**, also when it fails. Pick the line that fits you.

## I have a Kindle and want to try it

1. **Jailbreak it**: [docs/JAILBREAK.md](docs/JAILBREAK.md). One way for every model; the wizard on kindlemodding.org chooses the method for your serial number and firmware.
2. **Set up SSH** before anything else. It is your rescue line if the screen freezes.
3. **Run the check** (it only reads, it changes nothing): `sh tools/device-report.sh`. It says hard-float or soft-float, the screen, the memory and the input devices.
4. **Hard-float** (firmware 5.16.3 or later): install the package ([README](README.md#install)) and start it. **Soft-float**: the package does not run as it is; see [docs/PORTING.md](docs/PORTING.md).
5. **Report** with the [device report](https://github.com/philffm/pocket-pumpkin/issues/new?template=device-report.md): model, the jailbreak you used, the output of step 3, what worked and what did not. Look through logs before you post them; they can contain file and place names.

The list of what is known is [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md). Under 512 MB of RAM is untried: your report would be the first.

## I want to add my device to the code

1. Do the steps above, so you have a device report.
2. Add `pumpkinos-kindle/devices/<model>.conf` (copy `generic.conf` or the closest model; [docs/DEVICES.md](docs/DEVICES.md) explains every key). Take values from the report and the device, never from the model name; leave a key out when you do not know it.
3. If the screen is a different size, look at it in the simulator first ([docs/BUILDING.md](docs/BUILDING.md), [docs/SCREEN.md](docs/SCREEN.md)).
4. Check that nothing changes on a tested device (the notes at the end of [docs/PORTING.md](docs/PORTING.md)).
5. Update the row in `docs/COMPATIBILITY.md`. **Tested** means someone ran it on that device; say who reported it and on which firmware.
6. Open a pull request.

## I want to write an app

[docs/NEW-APP.md](docs/NEW-APP.md) goes from an empty folder to an app on the Home screen, and [docs/APPS.md](docs/APPS.md) lists what exists. Apps are small C programs against the Palm API; the simulator runs them on a Mac or Linux PC without a Kindle.

## I want to fix or improve something

- **Releases and version numbers:** [docs/VERSIONING.md](docs/VERSIONING.md).
- **Build and test:** [docs/BUILDING.md](docs/BUILDING.md). Host tests exist for the games server (`pumpkinos-kindle/games/test_*.py`) and for Family's merge (`apps/Family/test_famsync.c`); add one where you can.
- **Design:** [docs/DESIGN.md](docs/DESIGN.md) and the tokens in `design/tokens.json` (colors come from there, never typed into an app).
- **Docs:** a wrong or old sentence is a good first pull request. The jailbreak page ages fastest.
- Keep a change to one thing, say what you tested and on which device, and do not commit logs, keys, Wi-Fi names or anything personal.

## Be careful with other people's devices

Anything that restarts, deletes or writes to a Kindle needs the owner's clear yes. The disclaimer in the [README](README.md#disclaimer) applies to you too.
