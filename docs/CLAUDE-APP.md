# Claude app

Claude on the Kindle, through the **Claude bridge** on your computer ([bridge/](../bridge/README.md)): `python3 bridge/install.py` there, then **Claude ▸ Connect...** on the Kindle with the address and token it shows. Four views, tabs at the bottom:

- **Chat**: talk with Claude. Tap **Write to Claude...**, write, **Send**. The answer comes from Claude Code on your computer, with your sign-in, and grows a sentence at a time. The page keys scroll. **Menu ▸ New Chat** starts over.
- **Speaking** (experimental): tap **Mic** (or send the single word `mic`). After the beep in your Bluetooth headset you have about 9 seconds; the computer turns it into text with [whisper.cpp](https://github.com/ggml-org/whisper.cpp) (`brew install whisper-cpp ffmpeg`, and `ggml-small.bin` in `~/.palm-claude/`; nothing leaves the computer for this) and sends that to the chat. Music stops meanwhile. Needs the files of `tools/btmic` on the Kindle.
- **Call** (experimental, not yet tried end to end): a conversation by voice. Two rising beeps: connected. Speak and pause; a beep, and Claude's answer is read into your headset by the computer's voice (macOS `say`; set `"voice"` in the bridge's config). Then speak again. **Hang up** ends it, as does closing the app or two minutes of silence. Music stops meanwhile.
- **Looking things up and handing over work**: ask "what's open on my board?" or "run the tests in kindle". See [bridge/README.md](../bridge/README.md#looking-things-up-and-handing-work-over).
- **Models**: typed and Mic messages use the latest Sonnet, calls the latest Haiku (`chat_model`, `call_model`).
- **From outside your network** (Tailscale Funnel): chat, watch and deny; no Allow, no Away. **Connect...** again to switch addresses, with `-` as the token for one you used before.
- **Sessions**: your Claude Code sessions: what runs, what needs you, what is done. **At the desk / Away from the desk**: away, permission requests come to the Kindle.
- **Activity**: a pending permission request with **Allow** and **Deny**, and the recent steps of one session.
- **Usage**: steps per day, the last 7 days (and meters, if a feed brings them).

| Chat | On a call |
|---|---|
| ![chat](claude-voice.png) | ![call](claude-call.png) |

`claude.sh` (started with Palm OS) does the network: while the app is open it keeps the feed open, so changes show at once; otherwise it looks once a minute. Address and token live in `/mnt/us/claude.conf`.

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
| `away\|0` or `1` | at the desk or away (from the bridge) |
| `busy\|0` or `1` | Claude is writing a chat answer |
| `m\|you\|text`, `m\|claude\|text` | the chat, oldest first; newlines written as `\n` |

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

**Allow** and **Deny** write `/PALM/Claude/answers/<id>` containing `allow` or `deny`; claude.sh sends it to the bridge. The app doesn't ask again for an id it has an answer file for.

The feed can also come from something else than the bridge: write `feed.txt` yourself (over SSH, say) and leave out the chat lines.
