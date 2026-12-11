# Claude app

The Claude app shows your Claude sessions on the Kindle in three views:

- **Sessions**: what is running, what needs you, what is done, with progress.
- **Usage**: how much of your plan is used (session window, weekly limits) and the last 7 days.
- **Activity**: the recent steps of one session, and a pending permission request with **Allow** and **Deny**.

The app doesn't talk to the internet. It reads a text file that something else writes, so you decide where the data comes from. Without that file it shows demo data, marked "Demo" in the title.

## The feed

`/PALM/Claude/feed.txt` on the card volume, which on the Kindle is `pumpkin/vfs/app_card/PALM/Claude/feed.txt`. The app checks it every 30 seconds and redraws only when it changed. One item per line, fields separated by `|`:

| Line | Meaning |
|---|---|
| `updated\|17:12` | time shown in the title |
| `plan\|Pro` | plan name, shown on Usage |
| `s\|name\|state\|percent\|text` | a session. `state` is `running`, `needs`, `done` or `idle`; `percent` draws a progress bar for running sessions |
| `u\|label\|percent\|note` | a usage meter, for example `u\|Session (5 h)\|64\|Resets in 1 h 48 min` |
| `d\|label\|value` | one bar of the 7-day chart (up to 7, oldest first) |
| `f\|name` | the session the Activity view is about |
| `e\|time\|kind\|text` | an activity line, newest first, for example `e\|17:12:40\|Bash\|make ARM release` |
| `a\|id\|session\|question` | a pending permission request |

Example:

```
updated|17:12
plan|Pro
s|kindle-palmos|running|72|Building the ARM release
s|Trip research|needs|0|Waiting for your answer
u|Session (5 h)|64|Resets in 1 h 48 min
u|Week, all models|38|Resets Monday 9:00
d|M|30
d|T|52
f|kindle-palmos
e|17:12:40|Bash|make ARM release
a|push-17|kindle-palmos|Push 3 commits to main?
```

Text is Windows-1252 (plain ASCII is safest).

## Answers

**Allow** and **Deny** write `/PALM/Claude/answers/<id>` containing `allow` or `deny`. The feed writer picks the file up (for example over SSH), acts on it and drops the `a|` line. Until then, the app doesn't ask again for an id it has an answer file for.

## Writing the feed

Over SSH from your computer, for example:

```sh
scp -P 2222 feed.txt root@<kindle-ip>:/mnt/us/pumpkin/vfs/app_card/PALM/Claude/feed.txt
```

Where the numbers come from is up to you. This project doesn't ship a feed writer, because it depends on how your sessions and plan data can be reached.
