# Games for several players (prototype)

The Kindle hosts the game, the phones play on a web page. No app on the phones, no internet needed, only the same Wi-Fi.

| File | What it is |
|---|---|
| `pumpkinos-kindle/games/games.c` | `pumpkin-games PORT [wordlist.txt]`: a small static web server with the rules of the games |
| `pumpkinos-kindle/games/page.html` | the page the phones open (a little colour, otherwise plain); `mkpage.py` turns it into `page.h` before building |

**Games so far:** Four in a Row (2 players) and Tilewords (2 to 4 players, English or German). Everybody opens the address, types a name and joins; whoever sat down first starts the games. More people than seats can watch.

**Tilewords** checks every word. Order: the headwords of an installed Dict pack (English: `eng-deu`, German: `deu-eng`, read straight from the pack's index, nothing is copied; a lookup is instant), else a list in `PALM/Games/words.txt` (one word per line), else every word counts and the players agree among themselves. A dictionary lists base forms, so plurals and verb forms are often missing as headwords (`TEAS` is refused, `CATS` is there): a real Scrabble word list would be better, and is a download that needs a yes. German needs the `deu-eng` pack (Dict app > download); without it German words are not checked. The board has A-Z only, so words with umlauts are not possible yet. Test: `python3 pumpkinos-kindle/games/test_pack.py ./pumpkin-games`, or `pumpkin-games check en=PACK -- WORD...`.

**Protocol (plain HTTP):** `GET /api/state?id=..&v=N` waits until the game changed since version N, `POST /api/join`, `/api/new`, `/api/move`, `/api/pass`.

**Build:** `python3 games/mkpage.py`, then `zig cc -target arm-linux-musleabihf -mcpu=cortex_a8 -Os -static -o pumpkin-games games/games.c`. On a computer: `cc -o pgames games/games.c && ./pgames 8799 words.txt`, then open `http://127.0.0.1:8799/` in two browser windows.

**On the Kindle:** `pumpkinos-kindle/games.sh` (started by `run.sh` when `bin/pumpkin-games` is there) switches the server on and off, opens the firewall port 8765 and writes `PALM/Games/state`. The app `apps/Games` shows the join QR code and has the on/off button. **Wi-Fi code:** the Kindle does not keep the Wi-Fi password where it can be read, so the app asks for it once (a small dialog). It stays in `PALM/Games/wifi` on this Kindle only; the menu entry "Forget the Wi-Fi password" removes it. The code is the standard `WIFI:T:WPA;S:..;P:..;;`, a phone camera offers to join. The codes are drawn dark on light also in dark mode.

**State:** tested on a computer (server rules with curl, the page in headless Chrome, games.sh with a fake ifconfig) and the Games app in the simulator (light, dark, Wi-Fi page). Not on a Kindle yet, not in the Home list or the release build yet; no hub, no likes queue.
