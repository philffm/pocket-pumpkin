# Changes to PumpkinOS

Patches to the Palm OS reimplementation underneath, applied at build time.

Made by `tools/spec_components.py` from the header comments of the files; change the text there.

## crashtrace.patch

`pumpkinos-kindle/crashtrace.patch`

A crash leaves the call stack and the code mappings in crash.log.

## homekey.patch

`pumpkinos-kindle/homekey.patch`

Several Home presses no longer quit Palm OS; crashes leave more behind.

## kbdbar.patch

`pumpkinos-kindle/kbdbar.patch`

With a real keyboard connected, typing shows only a slim bar; light keys; Tab on Home.

## kbdclosed.patch

`pumpkinos-kindle/kbdclosed.patch`

The on-screen keyboard is closed at start unless asked for (Accessibility).

## kbdfit.patch

`pumpkinos-kindle/kbdfit.patch`

The keyboard strip is stretched across the whole screen; wider keys.

## kbdhid.patch

`pumpkinos-kindle/kbdhid.patch`

Key presses from a Bluetooth keyboard and the power button reach Palm OS.

## kbdhold.patch

`pumpkinos-kindle/kbdhold.patch`

How long a key is held before its variants show (PALM/holdms).

## kbdholdnear.patch

`pumpkinos-kindle/kbdholdnear.patch`

The variants of a held key open above that key.

## kbdrepeat.patch

`pumpkinos-kindle/kbdrepeat.patch`

A held delete key repeats.

## keyfx.patch

`pumpkinos-kindle/keyfx.patch`

Feedback on the key under the pen, switched by PALM/keyfx.

## keyfxdefault.patch

`pumpkinos-kindle/keyfxdefault.patch`

The outline is the default key feedback.

## keyoutline.patch

`pumpkinos-kindle/keyoutline.patch`

Key press shown as an outline, an inverted key or nothing (System menu).

## keys.patch

`pumpkinos-kindle/keys.patch`

Holding Cmd or the Windows key shows the shortcuts sheet.

## landdock.patch

`pumpkinos-kindle/landdock.patch`

The dock on a screen turned on its side.

## lefthand.patch

`pumpkinos-kindle/lefthand.patch`

Mirrored dock for the left hand (PALM/lefthand).

## menutouch.patch

`pumpkinos-kindle/menutouch.patch`

Pull-down menu rows tall enough for a finger.

## pagekeys.patch

`pumpkinos-kindle/pagekeys.patch`

Tall page keys in the gap of the split dock row.

## pixelstyle.patch

`pumpkinos-kindle/pixelstyle.patch`

Sharp pixel style: a taller app area and screen.

## pumpkinos-kindle.patch

`pumpkinos-kindle/pumpkinos-kindle.patch`

The base: Palm input area at panel width, collapsible Graffiti, inverted for e-ink, simulator, database fixes.

## puzzles.patch

`pumpkinos-kindle/puzzles.patch`

Window bounds are right whatever coordinate system the caller uses (fixes Puzzles).

## readbar.patch

`pumpkinos-kindle/readbar.patch`

A slim bar in place of the dock while a book is open.

## rotate.patch

`pumpkinos-kindle/rotate.patch`

The picture can be turned by 90, 180 or 270 degrees (PALM/rotate).

## sharpalt.patch

`pumpkinos-kindle/sharpalt.patch`

Sharp keyboard: one picture per page at the panel resolution.

## sharpkbd.patch

`pumpkinos-kindle/sharpkbd.patch`

libkindle draws panel-resolution keyboard textures one to one.

## shortcuts.patch

`pumpkinos-kindle/shortcuts.patch`

Shortcuts on a real keyboard; copy and paste.

## splitrow.patch

`pumpkinos-kindle/splitrow.patch`

Split icon row at the full dock width.
