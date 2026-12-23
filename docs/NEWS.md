# News (feeds, FreshRSS, Miniflux)

News shows headlines and opens articles as pages to turn. Get it from App Shelf (category Cloud). It works in two ways:

- **Feeds** (no server, the default): News reads RSS and Atom feeds itself. It starts with BBC News World, The Guardian World, NPR News, tagesschau.de and Phil Wornath's blog (English); **Menu ▸ Feeds...** lists them, adds one (type its address) or removes one. Read and starred items are remembered on the Kindle.
- **Your own server**: FreshRSS or Miniflux through the Fever API, set up as below. Then your server's subscriptions and read marks are used instead.

## Your own server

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

Without `/mnt/us/rss.conf`, `rss.sh` fetches each address in `PALM/News/feeds.txt` (20 newest items each, 60 in all), reads RSS 2.0 and Atom with awk, and writes the same JSON files a Fever server would give; `read.txt` and `saved.txt` keep the marks.

With a server: 
`rss.sh` (started by `run.sh`) waits for `PALM/News/request`. **Refresh** fetches the feeds, the newest 50 unread and 25 starred items into `feeds.json`, `unread.json` and `saved.json`; News reads them with a small JSON scanner and turns the articles' HTML into text (Windows-1252). Opening an article queues `read <id>`, the star `saved` / `unsaved`; they reach the server with the next request. Errors go to `pumpkin/rss.log`.

## Short names for popular feeds

In **Add a feed** you can type a short name instead of an address: `hn` (Hacker News front page), `hn/best`, `hn/newest`, `lobsters` (Lobsters) or `r/<subreddit>` (for example `r/kindle`). `rss.sh` turns them into the real addresses. Reddit limits how often it answers; if a subreddit stays empty, try again a few minutes later.
