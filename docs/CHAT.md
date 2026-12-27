# Chat

Every message in one list, in `apps/Chat`: XMPP, Matrix, bitchat places and your radio mesh. The app only reads and writes `PALM/Chat`; `chat.sh` and
its helpers talk to the servers, and only while the app is open and the screen is not locked.

| Service | Helper | Account | Encryption |
|---|---|---|---|
| XMPP | `bin/pumpkin-chat` (`chat/chat.c`) | Accounts, under Communication | TLS to the server only |
| Matrix | `curl` and `matrix.lua` | Accounts, under Communication | TLS only; nothing is sent into encrypted rooms |
| bitchat | `bin/pumpkin-bitchat` (`chat/bitchat.c`) | none | none: channels are public |

## The radio mesh and bitchat's places

Two more services are in the same list:

- **Mesh** (Meshtastic or MeshCore through your own node, [MESH.md](MESH.md)): set up in the Mesh app. Chat reads and
  writes the files of `PALM/Mesh` (`apps/Chat/meshsvc.h`) and keeps `meshd` running while it is open. Mesh shows the same
  messages itself; with its "Messages in Chat" switch on, a tap there opens the chat here instead, through the note
  `PALM/Chat/open` (`mesh|KEY|NAME`).
- **bitchat's places**, below.

**Quick** under a chat puts a ready-made line into the field (`PALM/Mesh/quick`, one a line); in mesh chats also emoji.

## The files

Each service has a folder, `PALM/Chat/xmpp`, `matrix` and `bitchat`:

- `status`: `ok me|show|note`, `setup`, `busy ...` or `error: ...`
- `convs`: `id|name|when|unread|room|show|last|seconds`, newest first
- `roster`: `id|name|group|show|status|unread`
- `chat`: a head line `id|name|room|show|status`, then `when|i or o|who|text`, newest last
- `request`: `open ID`, `close`, `send ID TEXT`, `add ID`, `join ID`, `leave ID`, `status o|a|d`, and for bitchat `nick NAME`

## bitchat location channels

Compatible with the location channels of [bitchat](https://bitchat.free/) (public domain).

- **A channel is a place**, written `#` and a geohash: `#u33d`. Join it under Contacts, "Join room". Contacts also
  offers the areas round the places saved in Transit (about 40 km and 5 km across). Five channels at most.
- **Transport:** Nostr events of kind 20000 with the tag `g`, over WebSockets (TLS, certificate checked), on the five
  relays of bitchat's `relays/online_relays_gps.csv` closest to the channel's centre. The list is fetched from the
  bitchat repository and renewed after a week.
- **Identity:** a new random key for each channel, so two channels cannot be linked. The name is shown with the last
  four characters of the key. Leaving a channel deletes its key.
- **Sent messages** carry the tag `t teleport`: the Kindle has no GPS and cannot say that it is there.
- **Signatures** (BIP-340) of received messages are checked; others are dropped.
- **Kept:** the joined places and the name with the app's files; keys and the last 100 messages of a channel in the
  cache (with encryption on, the cache is gone after a restart, and a new key is made).

Not included: the Bluetooth mesh, private messages, presence ("who is here"), proof of work.

The mesh would need the Kindle's Bluetooth chip to scan and advertise at the same time, a GATT server and client, and
the Noise protocol. None of that is written, and the chip has not been asked whether it can.

## Building and tests

`pumpkin-chat` and `pumpkin-bitchat` link OpenSSL statically (built like the phone's, [BUILDING.md](BUILDING.md)):

```sh
zig cc -target arm-linux-musleabihf -O2 -s -static -o pumpkin-bitchat bitchat.c -I$OPENSSL/include -L$OPENSSL/lib -lssl -lcrypto -lm
python3 tools/chat_test.py ./pumpkin-chat
python3 tools/chat_bitchat_test.py ./pumpkin-bitchat
python3 tools/chat_matrix_test.py
./pumpkin-bitchat bip340 test-vectors.csv   # the vectors of BIP-340
```

Both binaries go to `bin/` on the Kindle. Without one, its service stays unused.
