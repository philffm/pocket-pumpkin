# Tailscale on the Kindle (optional)

Reach the Kindle from your own devices, also away from home: `ssh` to it, and programs on it reach your tailnet.
This is an add-on. Nothing of it is in the Pocket Pumpkin package, and without the program nothing runs.

**Unofficial:** this is the Tailscale client built from its published source. Pocket Pumpkin is not made or endorsed
by Tailscale Inc. Tailscale is a trademark of Tailscale Inc.

## What you need

- A Kindle with `/dev/net/tun`. Seen on the 11th generation (kernel 4.9.77); other models are not checked
  (`sh tools/tunprobe.sh` on the Kindle tells, and changes nothing).
- A [Tailscale](https://tailscale.com) account.
- A Pocket Pumpkin from the release after 1.7.1, and the **Tailscale** app from App Shelf.

## Set up

1. Lock SSH first (see below).
2. Open **Tailscale** and tap **Download**. The Kindle fetches Tailscale's own ARM build from
   [pkgs.tailscale.com](https://pkgs.tailscale.com/stable/) (about 36 MB, 70 MB unpacked), checks its SHA-256 and puts
   `tailscale` and `tailscaled` into `pumpkin/tailscale/` on the drive. Pocket Pumpkin does not ship or re-host it.
3. Switch **Tailscale** on.
4. Scan the QR code with your phone's camera and sign in. The Kindle shows up in your tailnet as `kindle`.

**How to set up** in the app says the same. No key is typed or stored by hand. In the Tailscale admin console you can
turn off key expiry for the Kindle, so that it does not ask again after some months. The app's menu has
**Sign out of the tailnet**.

### Without the download button

Get `tailscale_<version>_arm.tgz` from [pkgs.tailscale.com](https://pkgs.tailscale.com/stable/) on a computer, unpack
it and copy `tailscale` and `tailscaled` into `pumpkin/tailscale/` over USB.

### A smaller one (optional)

`sh tools/tailscale/build.sh` (needs Docker) builds client and daemon as one file of about 15 MB from Tailscale's
published source. Copy `combined` to `pumpkin/tailscale/combined`; it is then used instead of the two files. Its
BSD-3-Clause license is written next to it.

## Before you sign in: lock SSH

Every device your tailnet's rules let through reaches the Kindle's SSH server. A server without a password is then
open to all of them. Put your public key into `koreader/settings/SSH/authorized_keys` and set **System > Privacy and
security > SSH sign-in** to **Key**.

## What it does and does not

| | |
|---|---|
| Off | the daemon ends and its memory is free again |
| Start with Palm OS | on again at the next start; otherwise it ends with a reboot |
| Memory | about 20 MB with the small build; the official one is not measured yet |
| Names | the Kindle does not use MagicDNS: programs on it reach other devices by their 100.x address |
| Sleep | a sleeping Kindle has no Wi-Fi and cannot be reached |
| State and keys | `/var/local/tailscale` on the Kindle, not on the drive |

Left out of the build, among others: Tailscale SSH (the Kindle has its own), file sending, the web client and log
upload. The list of what is in is in `tools/tailscale/build.sh`.

Tried on one Kindle in the home network: sign-in, SSH over the tailnet, off and on. Not yet tried: from another
network, and after days of sleeping and waking.

## Remove

Switch it off, delete `pumpkin/tailscale/` from the drive and `/var/local/tailscale`, and remove the device in the
Tailscale admin console.
