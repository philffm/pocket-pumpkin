# Claude bridge

Claude on the Kindle talks to this small service on your computer, where Claude Code is signed in. It needs Python 3 and nothing else.

- **Chat**: what you write in the Claude app goes to `claude -p` on your computer (your Claude Code sign-in, no API key) and the answer streams back, a sentence at a time. The chat may search and read the web; anything else it would need asks you.
- **Sessions**: your Claude Code sessions report to the bridge through Claude Code's hooks: what runs, what needs you, what is done, and each session's recent steps.
- **Away from the desk**: switch it on in the app, and a session's permission requests wait for **Allow** or **Deny** on the Kindle (up to 10 minutes; after that Claude Code asks on the screen). At the desk, Claude Code asks on the screen as always.

## Install

On the Mac:

```sh
cd kindle-palmos/bridge
python3 install.py
```

It adds the bridge's hooks to `~/.claude/settings.json` (backed up to `settings.json.palm-backup` first; your other settings and hooks stay), starts the bridge as a LaunchAgent so it runs after every login, and prints an **address** and a **token**. On the Kindle: **Claude ▸ Connect...** and type both.

Sessions that already run don't have the hooks yet: restart them. `python3 install.py --remove` takes everything out again.

On Linux, run `python3 bridge.py` yourself (or as a systemd user service); `install.py` still sets up the hooks.

## Looking things up, and handing work over

The chat (typed, Mic and Call) may also **read**: your Nextcloud's Deck, calendar and tasks (if Claude Code has the Nextcloud connector), and the project folders you name in the config, e.g. `"projects": {"kindle": "~/dev/kindle-palmos"}`. Ask "what's open on my board?" or "what is left to do in kindle?".

"Run the tests in kindle" hands the work to a separate Claude in that folder. Whatever needs permission is asked **on the Kindle** (Activity), at the desk or away; ask later "is it done?". Handing over works only in your own network unless `delegate_from_outside` is true. The project's own Claude Code permission rules apply.

Note that anyone who has the token can ask these things too, from anywhere if Funnel is on.

## Making apps

The **Create** app on the Kindle sends a description here (`POST /create`), Claude Code writes the app with no tools, it is checked (with `lua` on this computer, if installed) and sent back. Only in your own network, one at a time; `"create_model"` picks the model (default `sonnet`). See [apps/Create](../apps/Create/README.md).

## The network

The Kindle needs to reach the computer. At home, the computer's address on the Wi-Fi works. From anywhere: **Tailscale** on both (`install.py` shows the Tailscale address when Tailscale runs). The bridge listens on all addresses by default; to listen only on Tailscale, set `"listen"` in `~/.palm-claude/config.json` to the Mac's Tailscale address.

**From anywhere without Tailscale on the Kindle**: `tailscale funnel --bg 8765` on the computer, then use the `https://....ts.net` address it shows (off again: `tailscale funnel --https=443 off`). The address is then on the public internet, so requests that come through it (or any proxy) may chat, watch and deny, but not **Allow**, not switch to **Away** and not send hooks: a stolen token can't run things on your computer. Allow works in your own network. To switch, use **Claude ▸ Connect...**: for an address the Kindle has connected to before, type `-` as the token.

Every request needs the token. It lives in `~/.palm-claude/config.json` on the computer and in `/mnt/us/claude.conf` on the Kindle (mode 600), never in Palm OS.

## Settings

`~/.palm-claude/config.json`:

| Key | Default | |
|---|---|---|
| `port` | 8765 | |
| `listen` | `0.0.0.0` | an address to listen on |
| `hold` | 600 | seconds a permission request waits for the Kindle while you are away |
| `claude` | found on PATH | the `claude` command |
| `chat_model` | `sonnet` | the model for typed and Mic messages (an alias means the latest one) |
| `call_model` | `haiku` | the model for calls, where a quick answer matters |
| `projects` | `{}` | name → folder the chat may read and hand work to |
| `read_tools` | Deck, calendar, tasks (read) | connector tools the chat may use without asking |
| `task_model` | `sonnet` | the model for handed-over work |
| `delegate_from_outside` | `false` | |
| `create_from_outside` | `false` | let the Kindle's Create app work through Funnel or another proxy. Anyone with the token can then spend your Claude usage from anywhere |
| `voice` | `Anna` for German text | the macOS voice for spoken answers |
| `language` | `auto` | the language you speak, e.g. `de` |
| `whisper_model` | `~/.palm-claude/ggml-small.bin` | |
| `chat_tools` | `["WebSearch", "WebFetch"]` | tools the chat may use without asking |

The chat's history and the step counts are kept in `~/.palm-claude/state.json`; the log in `~/.palm-claude/bridge.log`.

## How it talks

| Request | |
|---|---|
| `GET /feed?v=N&wait=25` | the feed (docs/CLAUDE-APP.md) plus `away`, `busy` and `m|you|...` / `m|claude|...` chat lines; waits up to `wait` seconds for a version newer than `N` |
| `POST /say` | a chat message (UTF-8) |
| `POST /voice` | 8 kHz 16-bit mono: turned into text (whisper.cpp) and sent to the chat |
| `POST /talk` | one turn of a call: like `/voice`, then answers with Claude's reply as audio (macOS `say`) |
| `POST /new` | a new chat |
| `POST /away` | `1` away, `0` at the desk |
| `POST /answer` | `<id> allow` or `<id> deny` |
| `POST /hook` | Claude Code's hooks (installed by install.py) |

All with the header `X-Token: <token>`.

## Coming next

Phoning Claude: the bridge answers calls to a SIP address of its own, with speech recognition and a voice that run on the computer (no extra tokens: Claude only sees text), speaking each sentence as soon as Claude has written it.
