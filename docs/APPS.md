# Your own Palm apps

Palm OS on the Kindle can install Palm apps you bring yourself: the `.prc` files of the old Palm software,
and the `.pdb` databases that go with some of them (levels, dictionaries, e-books).

## Install

1. Connect the Kindle to a computer over USB. At the top of its drive there is a folder `palm`
   (Palm OS makes it on its first start, with a short README).
2. Copy the `.prc` files, and their `.pdb` files, into `palm`.
3. Eject the Kindle, open **App Shelf** and tap **USB** (bottom left).

App Shelf installs everything in the folder and says what it installed; the apps are in Home right away, no restart.
The files move to `palm/installed`, so the folder only ever holds what is still to come. To install one again,
move it back out of `installed`.

Over SSH: `cp MyApp.prc /mnt/us/palm/` and tap USB as above.

Removing an app you installed yourself isn't in Home yet; apps from App Shelf have Remove in Shelf.

## What runs

| Kind of app | Runs? |
|---|---|
| Classic Palm apps for 68k Palms (Palm III, V, m100 … Tungsten, most freeware and shareware) | Yes, in PumpkinOS's 68k emulator; many work as they did |
| Palm OS 5 apps with ARM parts (PNOlets) | Some |
| Apps built for PumpkinOS (everything in App Shelf) | Yes, when built for the Kindle (`armhf`) |
| Apps that need hardware: infrared, camera, phone, Bluetooth, sound recording | No |
| Apps that check for a particular device or ROM | Often not |

Old apps were made for 160 × 160 or 320 × 320 pixels. Some don't know the Kindle's tall screen and draw in a
corner or off to one side; Puzzles is one. Graffiti works in all of them; the on-screen keyboard too.

## Where to find Palm software

Collections of old freeware and shareware are archived on the web, for example on the
[Internet Archive](https://archive.org/search?query=palm+os+software) and at
[PalmDB](https://palmdb.net). Only install what you may use: much of it is freeware, but shareware and
commercial apps still belong to their makers.

## Behind the scenes

`shelf.sh` (request `usb`) copies the `.prc`, `.pdb` and `.pqa` files from `/mnt/us/palm` to
`PALM/Shelf/dl/usb/` and lists them in `PALM/Shelf/usb.txt`, then moves the originals to `palm/installed`.
App Shelf installs each with `VFSImportDatabaseFromFile` (an older version of the same database is replaced) and
deletes the copy. Copying a `.prc` straight into `pumpkin/vfs/app_install/` also works, but only takes effect
when Palm OS starts again.
