# Accounts, sync and online services

Helpers that talk to servers for the apps.

Made by `tools/spec_components.py` from the header comments of the files; change the text there.

## apps/NCSync/ncsync.sh

`apps/NCSync/ncsync.sh`

```text
ncsync.sh: network side of the Nextcloud app for PumpkinOS on Kindle.
Started in the background by run.sh. A "push" file (dropped by the Nextcloud app when Home finds Date Book or
Address Book changed) only does step 1. Waits for the Palm app to drop a "request" file, then:
  1. uploads out/*.ics (PUT) and sends out/*.del (DELETE) to Nextcloud CalDAV,
  2. downloads every calendar's events from 30 days ago to 180 days ahead, repeating events expanded,
     into in/<calendar>.xml,
  3. writes "status" and "done".
Unchanged collections are not downloaded again: calendars and address books by their CTag, Notes and Deck by
ETag (If-None-Match, HTTP 304). What was last downloaded is kept in state/. The Palm app only imports files
that are in in/, so an unchanged collection costs one small request and no import. Once a day everything is
downloaded anyway (the calendar window moves on; a missed change can't stay forever).
Settings: /mnt/us/sync.conf (shell syntax, outside the pumpkin folder so updates keep it; syncconf.sh says how an older
nextcloud.conf is taken over):
  SYNC_KIND=nextcloud
  SYNC_URL=https://cloud.example.com   SYNC_USER=yourname   SYNC_PASS=app-password-from-nextcloud
  NC_DEFAULT_CAL=personal              (optional: calendar for events created on the Kindle)
  NC_CALENDARS="personal work"         (optional: only these calendars; default all)
  NC_DEFAULT_AB=contacts               (optional: address book for contacts created on the Kindle)
  NC_ADDRESSBOOKS="contacts"           (optional: only these address books; default all)
  NC_NOTES=0 / NC_DECK=0                (optional: leave out Nextcloud Notes / Deck)
  NC_FILES=0                            (optional: don't copy sketches and expenses to Nextcloud Files)
  The Nextcloud app's "What to sync" (PALM/Nextcloud/settings) can turn off NC_CAL, NC_CONTACTS, NC_NOTES, NC_DECK, NC_FILES.
Notes and Deck changes made on the Kindle arrive as out/*.api: first line "METHOD /path", then a JSON body.
They are sent in name order; the answer to a POST is kept as in/r_<name>.json (the new item's id).
```

## bridge/bridge.py

`bridge/bridge.py`

```text
Claude bridge: your Mac's Claude Code, reachable from Palm OS on the Kindle.

Runs on the computer where Claude Code is signed in (Python 3, standard library only). It

- receives Claude Code's hooks (installed by install.py as http hooks in ~/.claude/settings.json) and keeps
  what your sessions do: running, needing you, done, their recent steps, and permission requests;
- holds a permission request for the Kindle to answer while you are "away from the desk" (the Kindle switches
  that); at the desk, Claude Code asks you on the screen as always;
- runs a chat with Claude for the Kindle, through the signed-in `claude` command (claude -p, streamed);
- answers the Kindle over HTTP, with a token: GET /feed waits until something changed (long poll) and returns
  the feed of docs/CLAUDE-APP.md plus the chat.

Nothing leaves your network but what Claude Code itself sends. Listen on your Tailscale address (or 0.0.0.0
for the home network); the token (in ~/.palm-claude/config.json) guards every request.
```

## bridge/create.py

`bridge/create.py`

```text
Describe an app, get a Palm database: a model writes it for the Create kit (apps/Create), it is checked, then packed.

  create.py "a tally counter for cups of coffee" -o out/            via Claude Code on this computer (your sign-in)
  create.py "..." --provider openai --base-url https://openrouter.ai/api/v1 --model <id>
                                                                    any OpenAI-compatible server; key in $CREATE_API_KEY
  create.py "add a button that undoes" --change out/app.lua -o out/ change an app made before
```

## bridge/install.py

`bridge/install.py`

```text
Set up the Claude bridge on this Mac: Claude Code's hooks, and a LaunchAgent that keeps the bridge running.

  python3 install.py            install (again: it replaces its own hooks, keeps everything else)
  python3 install.py --remove   take the hooks and the LaunchAgent out again

~/.claude/settings.json is backed up to settings.json.palm-backup before the first change. Only hooks whose
URL is this bridge's are added or removed.
```

## accounts.sh

`pumpkinos-kindle/accounts.sh`

```text
accounts.sh: the helper of the Accounts app. Started by run.sh. Accounts are files in /mnt/us/accounts (see syncconf.sh).
  PALM/Accounts/request   one command a line, written by the app:
      list                 -> list: id|name|kind|uses  (one account a line), status
      probe                -> reads "new" (KEY=value lines: KIND NAME URL USER PASS BUCKET REGION), asks the server what
                              it offers -> found: "use|label" lines, offers, status ("ok" or "error: ...")
      save <id>            -> reads "new" and "uses" (words) and writes the account
      uses <id>            -> reads "uses": what this account is used for
      show <id>            -> detail: name|kind|url|user|uses|offers
      remove <id>
      code                 -> Kaivou in byPhil Cloud: mails a one-time code to USER (the e-mail address)
  A Kaivou library lies on WebDAV, S3 or byPhil Cloud (STORE=webdav|s3|cloud). For the cloud, PASS is the code from the
  mail; what is saved is the session token the server gives for it.
  PALM/Accounts/status     "ok", "busy", "error: ...", written last; the app waits for it.
  Passwords never go into a log. Nothing is sent anywhere but to the server the user typed.
```

## bluesky.awk

`pumpkinos-kindle/bluesky.awk`

```text
bluesky.awk: a Bluesky (AT Protocol) answer (JSON, UTF-8) -> one line per post for the Palm app, in the same form as
mastodon.awk (Windows-1252):
  id <TAB> handle <TAB> name <TAB> created <TAB> replies <TAB> reposts <TAB> likes <TAB> liked (0/1) <TAB> reposted (0/1)
  <TAB> reposted by (name, or empty) <TAB> text (\n for a new line)
The id is the post's record key. What the helper needs to answer, like or repost it goes to the file named by -v ids=:
  id <TAB> uri <TAB> cid <TAB> root uri <TAB> root cid <TAB> my like <TAB> my repost
The JSON reader is mastodon.awk's. Run with LC_ALL=C and -v mode=home or mentions, -f emoji.awk before this file.
```

## bluesky.sh

`pumpkinos-kindle/bluesky.sh`

```text
bluesky.sh: network side of the Bluesky app. Started by run.sh. The account is the one of the Accounts app that is used
for "bluesky" (server, handle, app password; mode 600, encrypted with the rest when the device is). Palm OS never sees
the password or the session: the session stays in /tmp.
The app writes lines to PALM/Bluesky/request:
  home | mentions    fetch the timeline or the mentions and replies into PALM/Bluesky/home or mentions (bluesky.awk)
  fav|unfav|boost|unboost <id>      like, repost and taking them back
  post [<id>]        send PALM/Bluesky/post.txt (Windows-1252) as a new post, or as a reply to <id>
  signout            forget the account
and reads PALM/Bluesky/status: "ok @handle", "setup", "busy ..." or "error ...".
```

## cast.lua

`pumpkinos-kindle/cast.lua`

```text
cast.lua: the Cast protocol, enough to show a web page on a Chromecast through the DashCast receiver (made by
others; it is told the page's address, code included). Speaks on stdin and stdout; cast.sh puts TLS around it.
  lua cast.lua show URL      lua cast.lua stop
```

## cast.sh

`pumpkinos-kindle/cast.sh`

```text
cast.sh find                prints "address|name" of the Chromecasts on this network (asks every address of it)
cast.sh show ADDRESS URL    the page on that Chromecast, through the DashCast receiver
cast.sh stop ADDRESS
```

## claude.sh

`pumpkinos-kindle/claude.sh`

```text
claude.sh: network side of the Claude app. Started by run.sh. Talks to the Claude bridge on your computer
(bridge/ in this repository), over Tailscale or the home network. The address and token live in
/mnt/us/claude.conf (CLAUDE_URL, CLAUDE_TOKEN; mode 600).
The app writes lines to PALM/Claude/request:
  setup <address> <token>   e.g. "setup 100.101.102.103:8765 Xy..."; checks it and saves claude.conf
  say                       send PALM/Claude/say.txt (Windows-1252) to the chat
  new                       start a new chat
  away 0|1                  at the desk / away: away, permission requests wait for the Kindle
and answers in PALM/Claude/answers/<id> ("allow" or "deny"). It keeps PALM/Claude/feed.txt current (the
bridge's feed, docs/CLAUDE-APP.md, plus "m|you|..." / "m|claude|..." chat lines) and PALM/Claude/status:
"ok", "setup", "busy ..." or "error ...". While the app is open (PALM/Claude/active) the feed is held open
(long poll: changes show at once); otherwise it is fetched once a minute.
```

## games.sh

`pumpkinos-kindle/games.sh`

```text
The games table: the Kindle hosts multiplayer games, phones on the same Wi-Fi play on a web page (docs/GAMES.md).
Off unless switched on (the Games app); off again when Palm OS ends, and after 3 hours with nobody at the table.
Reads PALM/Games/request ("on" / "off" / "game NAME LANG": start a game for the table from the Kindle). Writes PALM/Games/state: "off", or "on", the page address, the Wi-Fi name.
Words for Tilewords: the Dict packs eng-deu / deu-eng if installed, else PALM/Games/words.txt, else every word counts.
```

## games/chess.h

`pumpkinos-kindle/games/chess.h`

```text
chess.h: the rules of chess for the games server (games.c includes it). Two players, seat 1 is white; the others
watch. The server alone decides what is legal: castling, en passant, promotion, check, mate and stalemate, and the
draws by the fifty move rule and by too few pieces. Repetition is not counted: the lead can end the game.
The board is 8 x 8 characters, row 0 is black's back rank; white is in capitals, '.' is empty.
```

## games/games.c

`pumpkinos-kindle/games/games.c`

```text
pumpkin-games: the multiplayer server. The Kindle hosts the game, the phones play on a web page (no app), the
Kindle's own screen (a Palm app, later) shows the board. One small static program, like pumpkin-screen:

  pumpkin-games PORT [wordlist.txt] [en=DICTPACK] [de=DICTPACK] [out=TABLEFILE] [radio=PALMDIR] [clip=FILE]

Phones open  http://<kindle>:PORT/  , type a name, join. The first two to join play Four in a Row; Tilewords takes
2 to 4. Everything is plain HTTP: GET /api/state?id=..&v=N waits (long poll) until the game changed since version N.
There is one game at a time; the lead (see lead()) starts games, moves rounds on and removes others.
Words for Tilewords are checked against the word list (one word a line); without a list every word is accepted
(the players agree among themselves: see README in docs/GAMES.md).
```

## games/juke.h

`pumpkinos-kindle/games/juke.h`

```text
juke.h: the party jukebox. Guests on the same Wi-Fi search the songs of this Kindle and queue them in Listen's
player. Included by games.c; on only while PALM/Audio/party exists (audio.sh, "party on"). Written by audio.sh:
  PALM/Audio/catalog    "id<TAB>title<TAB>artist" (UTF-8): what guests see
  PALM/Audio/.catalog   "src|path", line = id: stays on the Kindle, never sent
A guest sends a number and nothing else; "add <number>" is appended to PALM/Audio/request.
```

## games/mkpage.py

`pumpkinos-kindle/games/mkpage.py`

```text
page.html -> page.h: the phone page as a C string (static const char PAGE[]). Run before building games.c.
```

## games/mkparty.py

`pumpkinos-kindle/games/mkparty.py`

```text
party/*.txt -> party.h: the prompts of "Most likely to" (one line each), the pairs of "Would you rather" (A|B) and the word pairs of
"Imposter" (category|word|close word), in English and German. Run:  python3 mkparty.py
```

## games/mktalk.py

`pumpkinos-kindle/games/mktalk.py`

```text
talk/en.txt and talk/de.txt (four decks of 50 questions, "# Name" starts a deck) -> talk.h, the questions of "Tell me more".
Run:  python3 mktalk.py      Add questions by editing the text files; every deck must keep exactly 50.
```

## games/page.h

`pumpkinos-kindle/games/page.h`

```text
Generated from page.html by mkpage.py. Do not edit.
```

## games/party.h

`pumpkinos-kindle/games/party.h`

```text
generated by mkparty.py from party/*.txt: do not edit
```

## games/talk.h

`pumpkinos-kindle/games/talk.h`

```text
generated by mktalk.py from talk/en.txt and talk/de.txt: do not edit
```

## games/test_pack.py

`pumpkinos-kindle/games/test_pack.py`

```text
Builds a small Dict pack (format 1, docs/DICT.md) and checks that pumpkin-games takes its headwords as the word
list (Tilewords). Usage: python3 test_pack.py PATH_TO_pumpkin-games   (a computer, port 8813)
```

## games/test_server.py

`pumpkinos-kindle/games/test_server.py`

```text
Regression tests for pumpkin-games, from the bugs found by an adversarial test (2026-12-24).
Usage: python3 test_server.py PATH_TO_pumpkin-games   (a computer, port 8816; build with -fsanitize=address,undefined to see more)
```

## ha.sh

`pumpkinos-kindle/ha.sh`

```text
ha.sh: network side of Home Control (Home Assistant on the Kindle). Started by run.sh; does nothing until
/mnt/us/homeassistant.conf exists (outside the pumpkin folder, so updates keep it; mode 600):
  HA_URL=http://homeassistant.local:8123
  HA_TOKEN=<a long-lived access token: Home Assistant > your profile > Security > Long-lived access tokens>
While the app is open (PALM/HomeAssistant/active exists) it writes PALM/HomeAssistant/states every 30 s:
  area|entity_id|name|state|unit   (Windows-1252), lights, switches, fans, covers, scripts and the
  temperature, humidity and power sensors of every area, then the scenes under "Scenes".
The app's commands arrive as PALM/HomeAssistant/request, one a line: "toggle <entity_id>" or "on <entity_id>".
```

## kaivo-dec.c

`pumpkinos-kindle/kaivo-dec.c`

```text
kaivo-dec: opens the records of an encrypted Kaivou sync place (kindle-palmos, read-only phase 1).

  kaivo-dec key SALT ROUNDS KEYFILE [CHECK]   passphrase on stdin (one line, already in Kaivou's spelling: kaivo.lua
                                               canon). master = PBKDF2-HMAC-SHA256(passphrase, salt, ROUNDS); encKey
                                               and nameKey by HKDF-SHA256 (empty salt, infos "aish-sync-enc-v1" and
                                               "aish-sync-name-v1"). With CHECK (meta.json "check", base64) the key
                                               must open it first: exit 2 = wrong passphrase, and no KEYFILE is written.
                                               SALT is meta.json's base64, or hex:<hex>.
  kaivo-dec check KEYFILE CHECK               the gzip inside meta.json's check to stdout (exit 2: the key does not open it)
  kaivo-dec open KEYFILE FILE                 one record file (FILE or - for stdin) to stdout, still gzipped
                                               (pipe it through gzip -dc). Exit 2: bad tag (wrong key or damaged file),
                                               3: not a sync file of version 1. Nothing is written before the tag checked out.
  kaivo-dec name KEYFILE TYPE:ID ...          the opaque file name of each record (hex of HMAC(nameKey, "type:id"));
                                               "-" reads one TYPE:ID a line from stdin
  kaivo-dec selftest                          FIPS-197, GCM, RFC 6070-style PBKDF2, RFC 5869 and the extension's sync-vector.json

A file of the place = version byte 1 | nonce[12] | AES-256-GCM ciphertext | tag[16] (Web Crypto's layout, no AAD).
KEYFILE (text, mode 600): "kaivo-key 1" / "salt <SALT as given>" / "enc <hex>" / "name <hex>". The passphrase and the
keys never go to stdout, stderr or a command line; only into KEYFILE.
SHA-256, HMAC and PBKDF2 come from vault/vault.c (the PBKDF2 inner loop works on whole blocks here, 600,000 rounds).
```

## kaivo.lua

`pumpkinos-kindle/kaivo.lua`

```text
kaivo.lua: the JSON, XML and HTML side of kaivo.sh (Kaivou library, read-only).
  lua kaivo.lua canon PASSFILE               the passphrase in Kaivou's spelling to stdout (six list words: lower case,
                                             single spaces; anything else exactly as typed), as code.canonicalPassphrase
  lua kaivo.lua enc TEXT                     TEXT for a URL: every byte but A-Z a-z 0-9 - . _ ~ / as %XX
  lua kaivo.lua meta FILE                    meta.json -> three lines: salt, iterations, check. Exit 1: not an encrypted place
  lua kaivo.lua list cloud|dav|s3 FILE DIR   one listing answer -> "name etag size" lines of the record files directly in
                                             DIR (s3 adds "#next <token>" when the listing goes on)
  lua kaivo.lua plan LIST STATE OUT MAX [want]
                                             what to download: "name etag size" lines. Without "want": the files that are
                                             new or changed since STATE. With "want": the articles that should get a file
                                             (newest MAX neither read nor archived) and have none yet
  lua kaivo.lua chunks PLAN DIR              PLAN in pieces DIR/chunk.N of at most 50 files and 1 MB (a larger file alone),
                                             so /tmp and the memory hold one piece at a time; prints N
  lua kaivo.lua body CHUNK ROOTDIR           byPhil Cloud: the JSON body of POST /v1/cloud/files for one piece
  lua kaivo.lua split ANSWER ROOTDIR DIR     a POST /v1/cloud/files answer -> DIR/<name> for every file in it
  lua kaivo.lua apply STATE LIST PLAN JDIR OUT MAX KEYFILE learn|write
                                             reads the decrypted records JDIR/<name>.json of one piece and keeps what it
                                             needs in STATE (learn); write also writes OUT/kv-<id>.html for those of them
                                             that are among the newest MAX unread, unarchived articles and have no file
                                             yet. Prints "<written> <failed>".
A record is taken only when its file name is the one its key gives (kaivo-dec name): a file copied or swapped on the
server is refused, as the KOReader plugin does. Nothing is ever deleted here; the passphrase is never printed but by canon.
```

## kaivo.sh

`pumpkinos-kindle/kaivo.sh`

```text
kaivo.sh: brings the unread articles of a Kaivou library to the Kindle as files the Reader app opens (read-only).
The account is the one of the Accounts app used for "readlater" with SYNC_KIND=kaivou; where the library lies is
ACC_STORE: cloud (byPhil Cloud, SYNC_PASS is the session token), webdav (SYNC_URL, SYNC_USER, SYNC_PASS) or s3
(SYNC_URL = endpoint, ACC_BUCKET, ACC_REGION, SYNC_USER = key, SYNC_PASS = secret). The folder is ACC_ROOT when the
account has one, else kaivo-sync, else aish-sync (libraries made before the rename), else the address itself.
  kaivo.sh           the loop: answers PALM/ReadLater/request "sync" when the readlater account is a Kaivou one
  kaivo.sh once      one sync, then exit (readlater.sh calls this for a Kaivou account)
  PALM/ReadLater/pass     the passphrase, written by the app; read once and deleted at once, whatever happens
  PALM/ReadLater/status   "ok N new", "setup" (no account), "needpass", "busy ...", "error: ...", written last
The passphrase becomes two derived keys in $ACC_DIR/kaivo.key (mode 600, beside the accounts, so with encrypted data it
is encrypted too); the passphrase itself is never kept, never on a command line, never in a log. kaivo.state there
remembers which record files were read (name, ETag, a few article marks), so a sync downloads only what changed.
The articles: ROOT/ReadLater/kv-<id>.html (ROOT is /mnt/us/documents), the newest 40 neither read nor archived; a file
that is there is left alone, so a book you are in the middle of never changes.
```

## lib/json_test.lua

`pumpkinos-kindle/lib/json_test.lua`

```text
lua json_test.lua   (from pumpkinos-kindle; needs no extra files)
```

## mail.lua

`pumpkinos-kindle/mail.lua`

```text
mail.lua: the mail parts of mail.sh that a shell can't do. Plain Lua (5.1 to 5.4, no libraries).
  lua mail.lua hdr FILE...        index lines "uid|name|address|date sortable|subject" from header files named <uid>.hdr
  lua mail.lua body FILE          a message (RFC 822) as flat text, Windows-1252, for the app; attachments listed at the end
  lua mail.lua savebook FILE N DIR   the Nth EPUB of a message into DIR ("ok|name" or "error|why")
  lua mail.lua rsvp FILE FROM NAME yes|no|maybe   the answer to the invitation in a message, as a mail to the organizer (iCalendar METHOD:REPLY)
  lua mail.lua build FROM NAME    the message to send in send.txt on stdin ("To:", "Subject:", "In-Reply-To:", blank line, text; Windows-1252) -> RFC 822 on stdout
Everything handed to the Palm side is Windows-1252, as the app reads it. Passwords never come here.
```

## mail.sh

`pumpkinos-kindle/mail.sh`

```text
mail.sh: network side of the Mail app (IMAP and SMTP through curl). Started by run.sh. The account is an account of the
Accounts app (accounts/mail.conf, mode 600, encrypted with the rest when the device is: see syncconf.sh); older versions kept it in
/mnt/us/mail.conf and mail.netrc, which the first start takes over. Palm OS never sees the password, and it is never on a
command line: a netrc file made from the account (accounts/.mail.netrc) is what curl reads (--netrc-file).
The app writes lines to PALM/Mail/request:
  setup              read PALM/Mail/setup.txt (address, password, IMAP server[:port], SMTP server[:port], "ssl" or "none"), keep it, sign in once
  check [<box>]      the newest 40 messages of a folder into PALM/Mail/index (uid|flag|name|address|date|subject|id|in-reply-to), flag column: N unread or -, then F flagged or -
  folders            PALM/Mail/boxes: the folders of the account, one per line: name|flags (the server's, e.g. \Archive \All \Trash)
  open <box> <uid>   the message as flat text into PALM/Mail/msg (Windows-1252), marks it read
  read|unread <box> <uid>        flag it
  star|unstar <box> <uid>        the follow-up flag (\Flagged); in index the second letter of the flag column is F when it is set
  trash|archive <box> <uid>[,<uid>...]   move it (a list of UIDs goes in one request) to the Trash or the archive folder (the one in PALM/Mail/archive, else the server's \Archive or \All (Gmail: All Mail), else Archive)
  send               PALM/Mail/send.txt ("To:", "Subject:", "In-Reply-To:", blank line, text) goes out; a copy is kept in Sent
  signout            forget the account
  rsvp <uid> <yes|no|maybe> <box>   answer the invitation in the message (a mail with an iCalendar REPLY goes to the organizer); the result is one line
                     in PALM/Mail/rsvpres: "<uid> <answer> ok" or "<uid> <answer> error <why>"
  book <uid> <n> <box>   the n-th EPUB of the message into the books folder (BOOK_DIR, else /mnt/us/documents), where Reader finds it;
                     the answer is one line in PALM/Mail/bookres: "<uid> <n> ok <name>" or "<uid> <n> error <why>"
and reads PALM/Mail/status: "ok <address>", "setup", "busy ...", "error ...".
```

## mastodon-cb.sh

`pumpkinos-kindle/mastodon-cb.sh`

```text
mastodon-cb.sh: answers ONE request on the sign-in port (nc -e runs it with the connection on stdin and stdout).
The phone's browser arrives here after "Authorize" with ?code=...&state=...; a code with our state is left in
$MASTO_CODE for mastodon.sh. Anything else gets "not found" and changes nothing.
```

## mastodon.awk

`pumpkinos-kindle/mastodon.awk`

```text
mastodon.awk: a Mastodon API answer (JSON, UTF-8) -> one line per post for the Palm app (Windows-1252):
  id <TAB> acct <TAB> name <TAB> created (Unix time) <TAB> replies <TAB> boosts <TAB> favs <TAB> favourited (0/1)
  <TAB> boosted (0/1) <TAB> boosted by (name, or empty) <TAB> text (\n for a new line)
The first line is "#now <Unix time>". Run with LC_ALL=C; -v mode=home (a list of statuses) or mode=mentions
(notifications: the mentions among them). Written for busybox awk and mawk: no gawk extensions.
```

## mastodon.sh

`pumpkinos-kindle/mastodon.sh`

```text
mastodon.sh: network side of the Mastodon app. Started by run.sh. The account is an account of the Accounts app
(accounts/mastodon.conf: MASTO_SERVER, MASTO_CLIENT_ID, MASTO_CLIENT_SECRET, MASTO_TOKEN; mode 600, encrypted with the rest
when the device is); older versions kept /mnt/us/mastodon.conf, which the first start takes over. Palm OS never sees the token.
The app writes lines to PALM/Mastodon/request:
  setup <server>     register the app on the server, write the sign-in address to PALM/Mastodon/auth_url. On Wi-Fi that
                     address sends the phone back to the Kindle with the code (a listener for 10 minutes, one port open
                     in the firewall meanwhile); auth_url_code is then the address that shows the code to type instead
  code <code>        trade the code shown after signing in (on a phone, via the QR code) for a token
  home | mentions    fetch the timeline or the mentions into PALM/Mastodon/home or mentions (mastodon.awk)
  fav|unfav|boost|unboost <id>
  post [<id>]        send PALM/Mastodon/post.txt (Windows-1252) as a new post, or as a reply to <id>
  signout            forget the account
and reads PALM/Mastodon/status: "ok @user@server", "setup", "auth", "busy ..." or "error ...".
```

## message.sh

`pumpkinos-kindle/message.sh`

```text
message.sh: a message.pdf in the Kindle's documents folder (or in PALM/Intro) becomes the last page of the intro.
run.sh calls it at every start; it does nothing when the file is the same as last time (size and date), and removes the page when
the file is gone. The text and the pictures come from pdftext.lua and imgdither, like a PDF in Reader; the result is in
PALM/Intro/message/: text (Windows-1252, one paragraph a line, "\3id w h" for a picture), i<id> (the pictures, KIM1) and stamp.
```

## phone.sh

`pumpkinos-kindle/phone.sh`

```text
phone.sh: the Phone app's network side (experimental): SIP calls with baresip (BSD), fetched from the store on
first use like ffmpeg. Started by run.sh; does nothing until there is an account with the use "voip" (accounts/voip.conf,
made by the app or by the Accounts app; older versions kept /mnt/us/sip.conf, which the first start takes over). The file has:
  SIP_USER=phil  SIP_DOMAIN=sipgate.de  SIP_PASS=...  [SIP_SERVER=sipconnect.sipgate.de]  [SIP_NAME=Phil]
TLS: SIP_SERVER=tls (the address's own server), tls:host:port, or host:port;transport=tls. The call's sound is
then encrypted too (SRTP; end it with ;srtp, or SIP_MEDIAENC=srtp, for a server with TLS but no encrypted audio).
You hear the call over Bluetooth (baresip writes the call's sound to a FIFO, ffmpeg turns it into what mixersink
plays). You speak with a USB-C headset or audio dongle (ALSA), or with a Bluetooth headset through btvoice.sh
(experimental, "mic bt"); without either the other side hears silence.
The app writes lines to PALM/Phone/request:
  setup <user@domain> <password> [server] [name]   write sip.conf (the line is deleted at once)
  dial <number or sip address> | accept | hangup | mute | dtmf <digits> | signout
and reads PALM/Phone/status ("off", "setup", "registering", "ready <user@domain>", "error ..."), call
("state idle|incoming|calling|ringing|talking", "peer <number or name>", "since <unix time>", "mic usb|bt|none",
"muted 0|1") and recent ("<unix time>|in|out|missed|<peer>|<seconds>|<local dd.mm. HH:MM>" lines, newest first).
```

## readlater.lua

`pumpkinos-kindle/readlater.lua`

```text
readlater.lua: the JSON side of readlater.sh.
  lua readlater.lua token FILE              prints the access token of Wallabag's /oauth/v2/token answer
  lua readlater.lua entries FILE DIR [MAX]  writes one HTML file wb-<id>.html into DIR for each entry of
                                            /api/entries.json that is not there yet; prints how many it wrote
The HTML is what Reader already knows how to open (books.lua turns it into pages). Nothing is deleted here.
```

## readlater.sh

`pumpkinos-kindle/readlater.sh`

```text
readlater.sh: brings the articles saved in Wallabag to the Kindle as files the Reader app opens. Started by run.sh.
The account is the one of the Accounts app that is used for "readlater" (kind wallabag: server, user, password, and the
API client's id and secret from Wallabag > API clients management, kept as ACC_BUCKET and ACC_REGION). Nothing but the
server the user typed is asked. The password and the token never go on a command line or into a log.
  PALM/ReadLater/request   "sync", written by the Reader app (or anything else)
  PALM/ReadLater/status    "ok N new", "setup" (no account), "busy ...", "error: ...", written last
The articles: ROOT/ReadLater/wb-<id>.html (ROOT is /mnt/us/documents). Unread ones only, newest 40; one that is already a
file is left alone, so a book you are in the middle of never changes.
```

## ride.lua

`pumpkinos-kindle/ride.lua`

```text
ride.lua: what Velin sends (JSON) -> the lines the Ride app draws, through velin-nav's navstate.lua
(ride/navstate.lua, an unchanged copy of koreader/ridedisplay.koplugin/navstate.lua: tools/sync-palmos.sh).
  lua ride.lua model STATE.json [age=seconds] [skip=id]   -> "key|value..." lines, Windows-1252
  lua ride.lua error TEXT                                 -> the same for "no phone"
  lua ride.lua gateway < /proc/net/route                  -> the phone's address on its hotspot
```

## ride.sh

`pumpkinos-kindle/ride.sh`

```text
ride.sh: the Ride app's helper (started by run.sh): a bike display for Velin, the phone app of
velin-nav. While PALM/Ride/active exists it asks the phone every 2 s and writes PALM/Ride/model (ride.lua).
  PALM/Ride/config    two lines: phone address (empty: the hotspot's gateway), pairing code. Left empty, what
                      KOReader's Velin plugin was given is used (its settings are only read)
  PALM/Ride/request   commands from the app, one a line: media/toggle, call/answer, place/7, skip/7 ...
Meanwhile "Lock after" is held off (the screen must not lock on a ride); it is put back afterwards.
```

## ride/navstate.lua

`pumpkinos-kindle/ride/navstate.lua`

Keeps the navigation state the Ride app shows.

## rss.sh

`pumpkinos-kindle/rss.sh`

```text
rss.sh: network side of News. Two modes:
 - Your own reader server (FreshRSS, Miniflux, anything with the Fever API), when there is an account for it in the Accounts app
   (accounts/rss.conf, mode 600; an older /mnt/us/rss.conf is taken over):
     RSS_URL=https://freshrss.example.org/api/fever.php     (Miniflux: https://miniflux.example.org/fever/)
     RSS_USER=you
     RSS_PASS=the API password (FreshRSS: profile > API password; Miniflux: settings > integrations > Fever)
 - Otherwise plain feeds: the RSS and Atom addresses in PALM/News/feeds.txt (one a line; News adds and removes
   them; a few to start with). Read and starred items are remembered here, in read.txt and saved.txt.
The News app drops PALM/News/request, one command a line:
  refresh               fetch: the feeds, up to 50 unread and 25 starred items
  read|unread|saved|unsaved <item id>
Both modes write the same files: feeds.json, unread.json, saved.json (Fever's JSON), status ("ok HH:MM" or
"error ..."), then touch done.
```

## screen.sh

`pumpkinos-kindle/screen.sh`

```text
System > Connections > Screen in browser: shows the Kindle's screen as a web page on this network; with control
switched on as well, clicks and typing on the page work on the Kindle.
Off unless switched on there; off again when Palm OS ends, and after 30 minutes with nobody looking.
Reads PALM/Screen/request ("on" / "off" / "control on" / "control off" / "cast find" / "cast show ADDRESS"), writes
"display off" / "display on": PALM/Screen/headless (libkindle then leaves the panel alone; the power button removes it again).
"keep on" / "keep off": PALM/Screen/keep. With it, sharing goes on after Palm OS restarts: PALM/Screen/resume (code, and the Chromecast
shown on) is kept while it runs, the server comes back with the same code, and the Chromecast gets the page again. Control comes back off.
Switching off yourself (or 30 minutes with nobody looking) forgets it.
PALM/Screen/casts (Chromecasts: "s|looking/ready/sending/sent/failed", "c|address|name") and PALM/Screen/state: "off", or "on",
the address, the code and "control" or "view".
```

## screen/screen.c

`pumpkinos-kindle/screen/screen.c`

```text
pumpkin-screen: the Kindle's screen as a web page on the local network (System > Connections > Screen in browser).
With SCREEN_CONTROL set, clicks and typing on the page go to the Kindle through the pipe libkindle reads.
Usage: SCREEN_CODE=123456 pumpkin-screen port [picture.pgm]   (the picture file stands in for /dev/fb0 in tests)
"Sound" on the page: while somebody listens, audio.sh plays into a pipe (44.1 kHz, 16 bit, stereo) that is
passed on to the page instead of the speaker.
A new picture is sent only when the screen changed. After 30 wrong codes nothing is served any more, and after
30 minutes with nobody looking it ends. GPL-3.0.
```

## share.sh

`pumpkinos-kindle/share.sh`

```text
share.sh: Wi-Fi sharing for System > Wi-Fi > Share. It drives the "Wi-Fi repeater" KUAL extension (the kindle-repeater
project: the Kindle joins your router and shares it as a hotspot on the other band) if that is installed in
/mnt/us/extensions/repeater; nothing of it ships here. Started by run.sh.
  PALM/Share/active    exists while the page is open
  PALM/Share/request   written by the app: "start auto|2437|5180", "stop" or "band auto|2437|5180"
  PALM/Share/status    "key value" lines from the extension's "status", and "ext present|absent"
```

## weather.sh

`pumpkinos-kindle/weather.sh`

```text
weather.sh: today's weather for the lock screen, from Open-Meteo (free, no account, no key).
Started in the background by run.sh. Every 30 minutes, and soon after the place changes:
  reads  PALM/Weather/place     the town typed in Home > Menu > Weather... (Windows-1252, as Palm writes it)
  writes PALM/Weather/location  "<lat> <lon>" found for it (looked up once per place)
         PALM/Weather/now       "<code> <temp> <max> <min> <rain hour or -1> <HHMM fetched>"
         PALM/Weather/days      three lines "<code> <max> <min>": today, tomorrow, the day after (Today app)
                                code: WMO weather code; temperatures in whole °C; rain hour: the first hour
                                from now on with 50 % rain chance or more, today
         PALM/Weather/full      for Today's weather page, one line each: "c|feels|wind km/h|from degrees|UTC offset s",
                                7 x "d|yyyy-mm-dd|code|max|min|rain chance|mm|sunrise|sunset", "a|air index|grass|
                                birch|alder|mugwort|ragweed pollen", up to 2 "w|warning|until (UTC)" (German Weather
                                Service through brightsky.dev: Germany only), "u|HHMM fetched"
         PALM/Weather/hours     for the Weather app, the next 48 hours: "HH|temp|rain chance|mm|pressure hPa"
No place: nothing is fetched and the lock screen shows no weather.
```

## wifi.sh

`pumpkinos-kindle/wifi.sh`

```text
System ▸ Wi-Fi: which network the Kindle is on, the ones it has saved, and switching between them. New networks
are joined on the Kindle's own screen. Passwords are never read.
  PALM/Wifi/active    exists while the page is open
  PALM/Wifi/connect   written by the app: the number of a saved network in PALM/Wifi/state
  PALM/Wifi/state     "now|name|address|signal 0-5" and one "n|<number>|<1 in range>|name" per saved network
```
