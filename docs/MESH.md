# Mesh: Meshtastic and MeshCore

Messages over LoRa through your own node. The Kindle has no LoRa radio, so the node does the radio and the Kindle talks to it **over Wi-Fi**, or (MeshCore) **over Bluetooth**. Not part of either project; "Meshtastic" and "MeshCore" belong to their owners.

**Experimental: tested against simulated nodes only, not yet with a real one. Bluetooth especially: the pairing is written from the Bluetooth specification and checked against an independent implementation, not yet against a real node.**

| Network | What the node needs | Port |
|---|---|---|
| Meshtastic | a board with Wi-Fi (ESP32) or Ethernet, Wi-Fi switched on (which switches its Bluetooth off) | 4403 |
| MeshCore | a companion radio build with Wi-Fi or Ethernet | 5000 |

**Messages are read and written in Mesh, and in [Chat](CHAT.md)** beside the other services while Mesh is on there. The menu's
"Messages in Chat on/off" leaves them to Chat alone. Mesh is also the radio itself: nodes, map,
sensors and setup. Chat keeps the link up while it is open.

Open **Mesh**, choose the network, enter the node's address (`192.168.1.40`, or `address:port`) and tap Connect. `.local` names are not found.

- A node takes **one** network client at a time. While Mesh is connected, a phone using the same node over Wi-Fi is dropped, and the other way round.
- The link stays up while Mesh or Chat is open and for ten minutes after.
- Messages are kept in `PALM/Mesh` (the last 200), in the encrypted data when encryption is on.
- Channel messages have no delivery confirmation: Meshtastic shows "heard" when another node repeated it, MeshCore only "sent". Direct messages show "delivered".
- Nodes: tap the square for a star (favourites sit at the top), tap the dots for the node's page: what is known about it, a name of your own for it (shown in the list and the chats), Star and Hide. Hidden nodes leave the list; "Show hidden" brings them back. These marks stay on the Kindle (PALM/Mesh/marks) and are never sent to the mesh.
- Not there yet: Meshtastic over Bluetooth, USB links, setting up the node, traceroute, waypoints, remote admin.

## Map

**Map** (on the Nodes page, or the menu) shows the nodes that have told their position on an offline map, with their short names; your own node is the ring with a dot. It uses Offgrid's map packs (`PALM/Offgrid/maps/<name>/`, made with `tools/osmpack`): the pack that holds the nodes, centred on your node when it knows its position, else on the middle of the nodes. `+` and `-` at the bottom right of the map zoom (the same buttons as in Transit), `Me` and `All` centre again, a drag moves the map. Tap a marker for its name, the distance from you and when it was last heard, and **Write** to open a chat with it. Where no pack holds your node, **Get map** fetches one, as in Transit. When no node has told its position, Mesh says so.

- `meshd` writes `PALM/Mesh/positions`: `key|lat|lon` for each node with a position, `me|lat|lon` for yours. Meshtastic: the position in a node's info and position packets (nodes that keep their position private have none). MeshCore: the position in a contact's advert, yours from the node's own info or its GPS.
- `meshd` also writes `PALM/Mesh/fix` (`when got lat lon alt`) each time your own node reports its position: Meshtastic from its own position packets (with the fix's time and height), MeshCore from its GPS report while asked (`sense on`). Offgrid records tracks from it.
- Positions are what the nodes last sent: they can be old or rough (Meshtastic can round them on purpose).
- The map drawing is shared with Offgrid in `apps/map.h`, the zoom buttons and Get map with Transit and Offgrid in `apps/mapui.h`. Map data (c) OpenStreetMap contributors, shown on the map.

## MeshCore over Bluetooth

Switch the node's Bluetooth on (on a T-Echo: long press until the blue LED blinks). In **Set up**, choose MeshCore and Bluetooth: the nodes with the serial service (Nordic UART) that `kbt` hears nearby are listed, strongest first. Pick yours and tap Connect. A node with a screen shows a six-digit number: type it on the next screen and tap Pair (a node without a screen uses 123456 unless you set another). The key is kept in `/var/local/kbt/lekeys` (only root can read it, never logged), so the next connection needs no number. If the node was paired with something else meanwhile and refuses, Mesh forgets the key and asks again.

- `kbt` (the Bluetooth program of the Kindle) does the Bluetooth part: connect, legacy pairing with a typed number, encryption, finding the service, carrying one frame per write or notification. `meshd` talks to it through a local socket (`/var/local/kbt/mesh.sock`) with the same framing as the network port, so the MeshCore code is the same for both.
- A MeshCore node takes one Bluetooth client at a time: disconnect the phone app first.
- Speaker and keyboard stay connected while this runs; the radio shares its time, so sound can stutter while messages come in.

`apps/Mesh` is the app, `tools/mesh/meshd` the link (`build.sh`, static, both wire formats written from their field numbers and byte layouts), `pumpkinos-kindle/mesh.sh` starts it. `tools/mesh/fake_node.py` stands in for either node: `fake_node.py test ./meshd`.
