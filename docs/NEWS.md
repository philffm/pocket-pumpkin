# News (FreshRSS, Miniflux)

News shows the headlines of your own reader server and opens articles as pages to turn. It speaks the Fever API, which FreshRSS and Miniflux both offer. Get it from Shelf (category Cloud).

## Set up

1. Turn on the Fever API on your server:
   - **FreshRSS**: Settings ▸ Authentication ▸ allow API access; then your profile ▸ API password.
   - **Miniflux**: Settings ▸ Integrations ▸ Fever: a user name and password.
2. Over SSH, write `/mnt/us/rss.conf` and `chmod 600` it:

   ```
   RSS_URL=https://freshrss.example.org/api/fever.php
   RSS_USER=you
   RSS_PASS=the API password
   ```

   For Miniflux, `RSS_URL` ends in `/fever/`.
3. Open News; it fetches the news the first time.

## How it works

`rss.sh` (started by `run.sh`) waits for `PALM/News/request`. **Refresh** fetches the feeds, the newest 50 unread and 25 starred items into `feeds.json`, `unread.json` and `saved.json`; News reads them with a small JSON scanner and turns the articles' HTML into text (Windows-1252). Opening an article queues `read <id>`, the star `saved` / `unsaved`; they reach the server with the next request. Errors go to `pumpkin/rss.log`.
