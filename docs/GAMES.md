# NoBoredGames: games for several players

The Kindle hosts the game, the phones play on a web page. No app on the phones, no internet needed, only the same Wi-Fi.

| File | What it is |
|---|---|
| `pumpkinos-kindle/games/games.c` | `pumpkin-games PORT [wordlist.txt]`: a small static web server with the rules of the games |
| `pumpkinos-kindle/games/page.html` | the page the phones open (a little colour, otherwise plain); `mkpage.py` turns it into `page.h` before building |

**Games:** Four in a Row (2 players), Chess (2 players, rules in `games/chess.h`, tested by `tools/chess_test.c`), Tilewords and Tell me more (2 to 4 players), Most likely to and Would you rather, Imposter (3 to 4 players) and Backspin, a music timeline game with live radio. The text games are in English and German. Everybody opens the address, types a name and joins. More people than seats can watch.

**Who leads:** the Kindle starts and ends the games. Moving a round on, picking the deck, Play again and removing other players belong to the *lead*: a player who joined on the table's own device (in the browser version, Fun Tabletop, the host's phone), otherwise whoever sat down first (seat 1), which is always so on the Kindle. Everybody may remove themselves and the players added on their own phone. The server checks all of this, not only the page.

**Tell me more** is not a game to win but a deck of questions that start a conversation. Four decks of 50 questions in each language: Funny, Family, Friends and Save the world, or a mix of all four. The Kindle shows the card, big, and whose turn it is; the phone of the one who is up has Next person and Swap card (one swap each per evening); the lead picks the deck. A card does not come twice in one evening. The questions are the plain text files `pumpkinos-kindle/games/talk/en.txt` and `de.txt` (a line starting with `#` begins a deck, every deck keeps exactly 50); `python3 mktalk.py` turns them into `talk.h`.

**Tilewords** checks every word. Order: the headwords of an installed Dict pack (English: `eng-deu`, German: `deu-eng`, read straight from the pack's index, nothing is copied; a lookup is instant), else a list in `PALM/Games/words.txt` (one word per line), else every word counts and the players agree among themselves. A dictionary lists base forms, so plurals and verb forms are often missing as headwords (`TEAS` is refused, `CATS` is there): a real Scrabble word list would be better, and is a download that needs a yes. German needs the `deu-eng` pack (Dict app > download); without it German words are not checked. The board has A-Z only, so words with umlauts are not possible yet. Test: `python3 pumpkinos-kindle/games/test_pack.py ./pumpkin-games`, or `pumpkin-games check en=PACK -- WORD...`.

**Protocol (plain HTTP):** `GET /api/state?id=..&v=N` waits until the game changed since version N, `POST /api/join`, `/api/new`, `/api/move`, `/api/pass`.

**Build:** `python3 games/mkpage.py`, then `zig cc -target arm-linux-musleabihf -mcpu=cortex_a8 -Os -static -I../apps/Mastodon -o pumpkin-games games/games.c ../apps/Mastodon/qrcodegen.c`. On a computer: `cc -o pgames games/games.c && ./pgames 8799 words.txt`, then open `http://127.0.0.1:8799/` in two browser windows.

**On the Kindle:** `pumpkinos-kindle/games.sh` (started by `run.sh` when `bin/pumpkin-games` is there) switches the server on and off, opens the firewall port 8765 and writes `PALM/Games/state`. The app `apps/Games` (NoBoredGames) is in App Shelf; it shows the join QR code, who is at the table and the games with their votes, each with Start. **Wi-Fi code:** the Kindle does not keep the Wi-Fi password where it can be read, so the app asks for it once (a small dialog). It stays in `PALM/Games/wifi` on this Kindle only; the menu entry "Forget the Wi-Fi password" removes it. The code is the standard `WIFI:T:WPA;S:..;P:..;;`, a phone camera offers to join. The codes are drawn dark on light also in dark mode.

**On this Kindle alone:** joining with phones stays the main way, but nobody needs a phone. **On this Kindle** on the start screen, or **Here** in the lobby when too few phones are at the table, plays without Wi-Fi, the Kindle passed around: Tell me more (the card, the deck can change), Most likely to and Would you rather (the question; everybody points or raises a hand), Imposter (3 to 8 players look at their word one after the other, then talk, then the Kindle shows who it was) and Bingo, my year (one card for everybody; a drawn question somebody tells about is ticked). Four in a Row and Backspin start their own apps from App Shelf. Chess and Tilewords need the phones. The questions are the server's: `tools/docker/app.sh` copies `party.h` and `talk.h` next to `apps/Games/games.c` when it builds.

**Tests:** the server rules on a computer, the page in headless Chrome, `games.sh` with a fake ifconfig and the Games app in the simulator; which changes were tried where is in the [changelog](../CHANGELOG.md).
