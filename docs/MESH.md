# Mesh: Meshtastic and MeshCore

Messages over LoRa through your own node. The Kindle has no LoRa radio, so the node does the radio and the Kindle talks to it **over Wi-Fi**, or (MeshCore) **over Bluetooth**. Not part of either project; "Meshtastic" and "MeshCore" belong to their owners.

**Experimental: tested against simulated nodes only, not yet with a real one. Bluetooth especially: the pairing is written from the Bluetooth specification and checked against an independent implementation, not yet against a real node.**

| Network | What the node needs | Port |
|---|---|---|
| Meshtastic | a board with Wi-Fi (ESP32) or Ethernet, Wi-Fi switched on (which switches its Bluetooth off) | 4403 |
| MeshCore | a companion radio build with Wi-Fi or Ethernet | 5000 |

Open **Mesh**, choose the network, enter the node's address (`192.168.1.40`, or `address:port`) and tap Connect. `.local` names are not found.

- A node takes **one** network client at a time. While Mesh is connected, a phone using the same node over Wi-Fi is dropped, and the other way round.
- The link stays up while the app is open and for ten minutes after.
- Messages are kept in `PALM/Mesh` (the last 200), in the encrypted data when encryption is on.
- Channel messages have no delivery confirmation: Meshtastic shows "heard" when another node repeated it, MeshCore only "sent". Direct messages show "delivered".
- Not there: Meshtastic over Bluetooth, USB links, setting up the node, maps, positions on a map.

## MeshCore over Bluetooth

Switch the node's Bluetooth on (on a T-Echo: long press until the blue LED blinks). In **Set up**, choose MeshCore and Bluetooth: the nodes with the serial service (Nordic UART) that `kbt` hears nearby are listed, strongest first. Pick yours and tap Connect. A node with a screen shows a six-digit number: type it on the next screen and tap Pair (a node without a screen uses 123456 unless you set another). The key is kept in `/var/local/kbt/lekeys` (only root can read it, never logged), so the next connection needs no number. If the node was paired with something else meanwhile and refuses, Mesh forgets the key and asks again.

- `kbt` (the Bluetooth program of the Kindle) does the Bluetooth part: connect, legacy pairing with a typed number, encryption, finding the service, carrying one frame per write or notification. `meshd` talks to it through a local socket (`/var/local/kbt/mesh.sock`) with the same framing as the network port, so the MeshCore code is the same for both.
- A MeshCore node takes one Bluetooth client at a time: disconnect the phone app first.
- Speaker and keyboard stay connected while this runs; the radio shares its time, so sound can stutter while messages come in.

`apps/Mesh` is the app, `tools/mesh/meshd` the link (`build.sh`, static, both wire formats written from their field numbers and byte layouts), `pumpkinos-kindle/mesh.sh` starts it. `tools/mesh/fake_node.py` stands in for either node: `fake_node.py test ./meshd`.
