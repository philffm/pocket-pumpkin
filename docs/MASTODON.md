# Mastodon

![The Mastodon app: the home timeline](mastodon.png)

Mastodon shows your home timeline and your mentions, opens a post in full, and lets you favourite, boost, reply and write short posts with the keyboard or Graffiti. It works with any server that speaks the Mastodon API (Mastodon, GoToSocial, Akkoma, Pleroma and others). Get it from App Shelf (category Cloud).

## Signing in

No SSH needed, and your password never touches the Kindle:

1. Open Mastodon and tap **Sign in…**. Type your server, for example `mastodon.social`.
2. The Kindle shows a QR code. Scan it with your phone, sign in there and tap **Authorize**. The phone sends the sign-in back to the Kindle over your Wi-Fi (the Kindle listens for it for up to 10 minutes).
3. For a phone on another network, tap **Type a code instead**: the server shows a code to type on the Kindle. Codes are case-sensitive.

The Kindle keeps only the token the server hands out, in `/mnt/us/mastodon.conf` (mode 600), outside Palm OS. **Menu ▸ Sign Out** deletes it; you can also revoke "Palm OS for Kindle" in your server's settings under Authorized apps. The app asks for `read write`: reading the timeline, and posting, favouriting and boosting.

## Using it

- **Home / Mentions** switches between the two lists; each holds the latest 40 posts. **Menu ▸ Refresh** fetches again.
- The arrows at the bottom (or the page buttons) turn pages. Tap a post to read it in full, with **Reply**, **Boost** and **Fav**. A filled button means you already did it; tap again to undo.
- **Write** opens a box for up to 500 characters. A reply starts with the author's handle.
- Boosts show who boosted, and posts with a content warning start with "CW:".
- Pictures and polls aren't shown; links show as text, and the usual emoji as short text such as :) or <3. Letters outside Windows-1252 (most non-Latin scripts) are dropped, because the Palm fonts don't have them.

## Behind the scenes

`mastodon.sh` (started by `run.sh`) does all the network work. The app writes one-line requests to `PALM/Mastodon/request` and reads `PALM/Mastodon/status`, `home` and `mentions`. `mastodon.awk` turns the server's JSON into one line per post and converts the text to Windows-1252. Errors go to `/mnt/us/pumpkin/mastodon.log`.

QR codes are drawn with [qrcodegen](https://github.com/nayuki/QR-Code-generator) by Project Nayuki (MIT).
