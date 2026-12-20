# bluetooth/

`kbt` is the Kindle's Bluetooth in one small program (source: `tools/kbt`, started by `kbt.sh`). It speaks HCI to the chip itself, with no Bluetooth library.

It does, over the one radio at the same time:

- sound to a speaker or headphones (A2DP), with the speaker's own volume keys
- a Bluetooth keyboard (HID), and the media keys of a keyboard or remote
- calls and voice input through a headset (hands-free)
- scanning for Bluetooth Low Energy devices (Monitor app, Sensors, Bluetooth)
- a link to a MeshCore node for the Mesh app: connect, pair with the number the node shows, and carry its messages

Files here:

- `kbt`: the program
- `kbt.log`: what it did (states and counts; never keys, numbers or message text)
- `kbt.off`: create this file to go back to Amazon's Bluetooth

Its state is in `/var/local/kbt` (state, the pairing keys, the LE key for a node). More in `docs/BLUETOOTH.md` and `docs/MESH.md`.
