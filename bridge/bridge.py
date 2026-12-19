#!/usr/bin/env python3
"""Claude bridge: your Mac's Claude Code, reachable from Palm OS on the Kindle.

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
"""
import array, json, os, re, secrets, shutil, subprocess, sys, tempfile, threading, time, uuid

import create
from collections import deque
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse, parse_qs

HOME = os.path.expanduser(os.environ.get("PALM_CLAUDE_HOME", "~/.palm-claude"))
CONF = os.path.join(HOME, "config.json")
CHATDIR = os.path.join(HOME, "chat")
STATE = os.path.join(HOME, "state.json")
# ways of reaching other sessions or starting work, which need no permission: the chat and handed-over work don't
# get them, or anyone with the token could use them around the rules here
OTHERS = ["SendMessage", "ListAgents", "Agent", "Task", "Workflow", "CronCreate", "CronDelete", "ScheduleWakeup",
          "RemoteTrigger", "SendToProject", "SendToProjectContext", "PushNotification"]
CHAT_PROMPT = ("You are talking with the user through a Palm OS app on a Kindle e-ink screen, about 50 characters "
               "wide. Answer briefly and in plain text: no Markdown tables, no code blocks unless asked, short paragraphs.")


def load_conf():
    os.makedirs(HOME, exist_ok=True)
    c = {}
    if os.path.exists(CONF):
        with open(CONF) as f:
            c = json.load(f)
    changed = False
    if not c.get("token"):
        c["token"] = secrets.token_urlsafe(18); changed = True
    c.setdefault("port", 8765); c.setdefault("chat_model", "sonnet"); c.setdefault("call_model", "haiku");
    c.setdefault("task_model", "sonnet"); c.setdefault("projects", {}); c.setdefault("delegate_from_outside", False)
    c.setdefault("create_from_outside", False)
    c.setdefault("read_tools", ["mcp__claude_ai_NC__" + t for t in (          # Nextcloud: look, never change
        "deck_list_boards", "deck_list_stacks", "deck_list_cards", "deck_read_card", "calendar_list_calendars",
        "calendar_list_events", "tasks_list_calendars", "tasks_list_tasks", "tasks_read_task", "mcp_guide")])
    c.setdefault("listen", "0.0.0.0"); c.setdefault("hold", 600)
    c.setdefault("claude", shutil.which("claude") or "claude")
    c.setdefault("chat_tools", ["WebSearch", "WebFetch"])   # the chat may look things up; anything else asks
    if changed or not os.path.exists(CONF):
        with open(os.open(CONF, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600), "w") as f:
            json.dump(c, f, indent=2)
    return c


CFG = load_conf()


def now():
    return time.strftime("%H:%M")


def clean(s, n=200):
    """one line for the feed: no '|' or newlines, at most n characters"""
    s = re.sub(r"\s+", " ", str(s or "")).replace("|", "/").strip()
    return s if len(s) <= n else s[: n - 3] + "..."


def summary(tool, inp):
    inp = inp or {}
    for k in ("command", "file_path", "url", "pattern", "query", "path", "description", "prompt"):
        if inp.get(k):
            v = str(inp[k])
            if k == "file_path":
                v = os.path.basename(v)
            return v
    return json.dumps(inp)[:120] if inp else ""


class State:
    def __init__(self):
        self.lock = threading.Condition()
        self.version = 1
        self.sessions = {}          # id -> dict(name, cwd, state, text, seen, events deque)
        self.asks = {}              # id -> dict(session, text, decision, event)
        self.away = False
        self.chat = []              # [role, text]
        self.chat_session = None
        self.busy = False
        self.tasks = []             # work handed to a project: {sid, project, task, state, result}
        self.days = {}              # "2026-12-12" -> tool calls
        self.load()

    def load(self):
        try:
            with open(STATE) as f:
                d = json.load(f)
            self.chat = d.get("chat", [])[-40:]
            self.chat_session = d.get("chat_session")
            self.days = d.get("days", {})
            self.away = d.get("away", False)
            self.tasks = d.get("tasks", [])
            for t in self.tasks:            # a restart ends whatever was running
                if t["state"] == "running":
                    t["state"] = "interrupted"
        except (OSError, ValueError):
            pass

    def save(self):
        d = {"chat": self.chat[-40:], "chat_session": self.chat_session, "days": self.days, "away": self.away, "tasks": self.tasks[-10:]}
        tmp = STATE + ".tmp"
        with open(tmp, "w") as f:
            json.dump(d, f)
        os.replace(tmp, STATE)

    def bump(self):  # call with the lock held
        self.version += 1
        self.lock.notify_all()

    # ---------------------------------------------------------------- hooks
    def session(self, h):
        sid = h.get("session_id") or "?"
        s = self.sessions.get(sid)
        if not s:
            cwd = h.get("cwd") or ""
            name = h.get("session_title") or os.path.basename(cwd.rstrip("/")) or sid[:8]
            if os.path.realpath(cwd) == os.path.realpath(CHATDIR):
                name = "Kindle chat"
            s = self.sessions[sid] = {"name": name, "cwd": cwd, "state": "idle", "text": "", "seen": time.time(),
                                      "events": deque(maxlen=12)}
        if h.get("session_title"):
            s["name"] = h["session_title"]
        s["seen"] = time.time()
        return s

    def event(self, s, kind, text):
        s["events"].appendleft((time.strftime("%H:%M:%S"), clean(kind, 9), clean(text, 60)))

    def hook(self, h):
        ev = h.get("hook_event_name", "")
        with self.lock:
            s = self.session(h)
            if ev == "SessionStart":
                s["state"], s["text"] = "idle", "Started"
            elif ev == "UserPromptSubmit":
                s["state"], s["text"] = "running", clean(h.get("prompt"), 60)
                self.event(s, "You", h.get("prompt"))
            elif ev == "PreToolUse":
                s["state"] = "running"
                s["text"] = clean("%s %s" % (h.get("tool_name", ""), summary(h.get("tool_name"), h.get("tool_input"))), 60)
                self.event(s, h.get("tool_name", ""), summary(h.get("tool_name"), h.get("tool_input")))
                d = time.strftime("%Y-%m-%d")
                self.days[d] = self.days.get(d, 0) + 1
            elif ev == "Notification":
                msg = h.get("message") or ""
                if h.get("notification_type") == "idle_prompt" or "waiting for your input" in msg:
                    s["state"], s["text"] = "idle", "Waiting for you"
                elif "permission" in msg.lower() or h.get("notification_type") == "permission_prompt":
                    s["state"], s["text"] = "needs", clean(msg, 60)
            elif ev == "Stop":
                s["state"], s["text"] = "done", clean(h.get("last_assistant_message") or "Done " + now(), 60)
                if h.get("last_assistant_message"):
                    self.event(s, "Claude", h["last_assistant_message"])
            elif ev == "SessionEnd":
                s["state"], s["text"] = "done", "Ended " + now()
                s["ended"] = time.time()
            self.bump()
        return {}

    def permission(self, h):
        """PermissionRequest: away from the desk, wait for the Kindle; at the desk, let Claude Code ask"""
        tool = h.get("tool_name", "")
        q = clean("%s: %s" % (tool, summary(tool, h.get("tool_input"))), 90)
        with self.lock:
            s = self.session(h)
            s["state"], s["text"] = "needs", clean(q, 60)
            self.event(s, "Asks", q)
            handed = any(t["sid"] == h.get("session_id") and t["state"] == "running" for t in self.tasks)
            if not self.away and not handed:
                self.bump()
                return {}
            aid = "p%d" % int(time.time() * 1000 % 100000000)
            a = self.asks[aid] = {"session": s["name"], "sid": h.get("session_id"), "text": q, "decision": None}
            self.bump()
            deadline = time.time() + CFG["hold"]
            while a["decision"] is None and time.time() < deadline and (self.away or handed):
                self.lock.wait(timeout=5)
            del self.asks[aid]
            s["state"] = "running" if a["decision"] == "allow" else s["state"]
            self.bump()
        if a["decision"] in ("allow", "deny"):
            d = {"behavior": a["decision"]}
            if a["decision"] == "deny":
                d["message"] = "Denied from the Kindle."
            return {"hookSpecificOutput": {"hookEventName": "PermissionRequest", "decision": d}}
        return {}   # no answer: Claude Code asks on the screen

    def answer(self, aid, decision):
        with self.lock:
            a = self.asks.get(aid)
            if a and decision in ("allow", "deny"):
                a["decision"] = decision
                self.bump()
                return True
        return False

    # ---------------------------------------------------------------- the feed
    def feed(self):
        with self.lock:
            for sid, s in list(self.sessions.items()):   # forget ended sessions after an hour, quiet ones after a day
                if time.time() - s.get("ended", time.time() + 1) > 3600 or time.time() - s["seen"] > 86400:
                    del self.sessions[sid]
            out = ["v|%d" % self.version, "updated|" + now(), "plan|Claude Code", "away|%d" % self.away,
                   "busy|%d" % self.busy]
            order = {"needs": 0, "running": 1, "idle": 2, "done": 3}
            ss = sorted((s for s in self.sessions.values() if s["name"] != "Kindle chat"),   # the chat has its own view
                        key=lambda s: (order.get(s["state"], 4), -s["seen"]))
            for s in ss[:8]:
                out.append("s|%s|%s|0|%s" % (clean(s["name"], 30), s["state"], clean(s["text"], 46)))
            focus = None
            if self.asks:
                a = next(iter(self.asks.values()))
                focus = next((s for s in ss if s["name"] == a["session"]), None)
            focus = focus or (ss[0] if ss else None)
            if focus:
                out.append("f|" + clean(focus["name"], 30))
                out += ["e|%s|%s|%s" % e for e in list(focus["events"])]
            for aid, a in list(self.asks.items())[:1]:
                out.append("a|%s|%s|%s" % (aid, clean(a["session"], 30), clean(a["text"], 94)))
            for i in range(6, -1, -1):
                t = time.time() - i * 86400
                out.append("d|%s|%d" % ("MTWTFSS"[time.localtime(t).tm_wday], self.days.get(time.strftime("%Y-%m-%d", time.localtime(t)), 0)))
            msgs, size = [], 0   # the newest messages that fit in about 10 KB (the app reads 24 KB)
            for role, text in reversed(self.chat[-30:]):
                m = "m|%s|%s" % (role, text.replace("|", "/").replace("\r", "").replace("\n", "\\n")[:6000])
                if msgs and size + len(m) > 10000:
                    break
                msgs.insert(0, m); size += len(m)
            out += msgs
            return self.version, "\n".join(out) + "\n"

    def wait(self, v, secs=25):
        with self.lock:
            end = time.time() + secs
            while self.version <= v and time.time() < end:
                self.lock.wait(timeout=end - time.time())

    # ---------------------------------------------------------------- chat
    def say(self, text, model=None, home=True):
        text = text.strip()
        if not text:
            return False
        with self.lock:
            if self.busy:
                return False
            self.busy = True
            self.chat.append(["you", text])
            self.chat.append(["claude", ""])
            self.bump()
        threading.Thread(target=self.run_chat, args=(text, model or CFG["chat_model"], home), daemon=True).start()
        return True

    def run_chat(self, text, model, home):
        os.makedirs(CHATDIR, exist_ok=True)
        cmd = [CFG["claude"], "-p", text, "--output-format", "stream-json", "--verbose", "--include-partial-messages",
               "--append-system-prompt", CHAT_PROMPT + self.abilities(home), "--allowedTools", *CFG["chat_tools"], *CFG["read_tools"],
               "--disallowedTools", *OTHERS]
        dirs = [d for d in (os.path.expanduser(x) for x in CFG["projects"].values()) if os.path.isdir(d)]
        if dirs:                                   # reading only: changing a file would need permission
            cmd += ["--add-dir", *dirs]
        if model:                                  # "" in the config: Claude Code's own default
            cmd += ["--model", model]
        if self.chat_session:
            cmd += ["--resume", self.chat_session]
        reply, last = "", 0.0
        try:
            p = subprocess.Popen(cmd, cwd=CHATDIR, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
            for line in p.stdout:
                try:
                    m = json.loads(line)
                except ValueError:
                    continue
                t = m.get("type")
                if t == "system" and m.get("session_id"):
                    self.chat_session = m["session_id"]
                elif t == "stream_event":
                    d = (m.get("event") or {}).get("delta") or {}
                    if d.get("type") == "text_delta":
                        reply += d.get("text", "")
                        # e-ink: show the answer growing a sentence or a second at a time, not per word
                        if time.time() - last > 1.5 or reply.rstrip().endswith((".", "!", "?", "\n")):
                            with self.lock:
                                self.chat[-1][1] = reply
                                self.bump()
                            last = time.time()
                elif t == "assistant" and not reply:
                    reply = "".join(c.get("text", "") for c in (m.get("message") or {}).get("content", []) if c.get("type") == "text")
                elif t == "result":
                    self.chat_session = m.get("session_id") or self.chat_session
                    if m.get("result") and len(m["result"]) >= len(reply):
                        reply = m["result"]
                    if m.get("is_error") and not reply:
                        reply = "(error: %s)" % clean(m.get("result") or m.get("subtype"), 200)
            err = p.stderr.read()
            p.wait()
            if not reply:
                reply = "(no answer%s)" % (": " + clean(err, 200) if err.strip() else "")
        except OSError as e:
            reply = "(couldn't start claude: %s)" % e
        reply = self.hand_over(reply, home)
        with self.lock:
            self.chat[-1][1] = reply
            self.busy = False
            self.save()
            self.bump()

    def answer_text(self, secs=180):
        """wait for the chat's answer to what was just said"""
        with self.lock:
            end = time.time() + secs
            while self.busy and time.time() < end:
                self.lock.wait(timeout=1)
            return "I'm still working on it. Look at the screen later." if self.busy else self.chat[-1][1]

    def abilities(self, home):
        """what the chat is told it can do here"""
        a = ("\nYou can look into the user's Nextcloud (Deck boards, calendar, tasks), reading only.")
        if not CFG["projects"]:
            return a
        a += " You can read these project folders: " + ", ".join("%s (%s)" % kv for kv in CFG["projects"].items()) + "."
        if home or CFG["delegate_from_outside"]:
            a += ("\nTo have work done in a project (run or change something), end your answer with one line "
                  "'DELEGATE <project>: <the task, complete in itself>'. Only when the user asks for it. A separate "
                  "Claude does it and asks the user on the Kindle before anything that needs permission. That line is the "
                  "only way to hand work over: you have no tool for it, and messaging other sessions is switched off.")
        else:
            a += "\nStarting work in a project is only possible in the user's own network, which this is not."
        with self.lock:
            done = ["%s: %s [%s] %s" % (t["project"], t["task"], t["state"], clean(t["result"], 400)) for t in self.tasks[-5:]]
        return a + ("\nWork handed over so far:\n" + "\n".join(done) if done else "")

    def hand_over(self, reply, home):
        """carry out the DELEGATE line of an answer, if it may"""
        m = re.search(r"^DELEGATE ([\w.-]+):[ \t]*(.+)$", reply, re.M)
        if not m:
            return reply
        name, task = m.group(1), m.group(2).strip()
        folder = os.path.expanduser(CFG["projects"].get(name, ""))
        with self.lock:
            running = sum(t["state"] == "running" for t in self.tasks)
        if not (home or CFG["delegate_from_outside"]):
            note = "(Not started: only in your own network.)"
        elif not folder or not os.path.isdir(folder):
            note = "(Not started: I don't know the project %s.)" % name
        elif running >= 2:
            note = "(Not started: two tasks are running already.)"
        else:
            t = {"sid": str(uuid.uuid4()), "project": name, "task": task, "state": "running", "result": ""}
            with self.lock:
                self.tasks.append(t)
            threading.Thread(target=self.run_task, args=(t, folder), daemon=True).start()
            note = "Started in %s: %s" % (name, task)
        return (reply[:m.start()] + note + reply[m.end():]).strip()

    def run_task(self, t, folder):
        cmd = [CFG["claude"], "-p", t["task"], "--session-id", t["sid"], "--output-format", "json", "--disallowedTools", *OTHERS]
        if CFG["task_model"]:
            cmd += ["--model", CFG["task_model"]]
        try:
            p = subprocess.run(cmd, cwd=folder, capture_output=True, text=True, timeout=3600)
            r = json.loads(p.stdout)
            state, result = "failed" if r.get("is_error") else "done", r.get("result") or r.get("subtype", "")
        except (OSError, ValueError, subprocess.SubprocessError) as e:
            state, result = "failed", str(e)
        with self.lock:
            t["state"], t["result"] = state, clean(result, 1500)
            self.save()
            self.bump()

    def new_chat(self):
        with self.lock:
            if self.busy:
                return False
            self.chat, self.chat_session = [], None
            self.save()
            self.bump()
        return True

    def set_away(self, on):
        with self.lock:
            self.away = on
            self.save()
            self.bump()


ST = State()


def tool(name):
    return shutil.which(name) or "/opt/homebrew/bin/" + name   # a LaunchAgent has a short PATH

def speech(pcm):
    """anything louder than the headset's hiss, in quarter seconds?"""
    s = array.array("h", pcm[:len(pcm) & ~1])
    return any(sum(v * v for v in s[i:i + 2000]) > 2000 * 300 ** 2 for i in range(0, len(s), 2000))

def speak(text):
    """text -> 8 kHz 16-bit mono with the Mac's voice; long answers are cut at a sentence (the chat has it all)"""
    text = re.sub(r"https?://\S+", "a link", re.sub(r"[*_`#>|]+", " ", text))
    text = " ".join(text.split())
    if len(text) > 700:
        cut = max(text.rfind(c, 0, 700) for c in ".!?")
        text = text[:cut + 1 if cut > 100 else 700] + " ..."
    voice = CFG.get("voice") or ("Anna" if re.search(r"[äöüß]|\b(der|die|das|und|ist|nicht|ich|du)\b", text) else "")
    with tempfile.TemporaryDirectory() as d:
        aiff = os.path.join(d, "say.aiff")
        subprocess.run(["/usr/bin/say", "-o", aiff, "-f", "-"] + (["-v", voice] if voice else []),
                       input=text, text=True, check=True, timeout=120)
        return subprocess.run([tool("ffmpeg"), "-v", "error", "-i", aiff, "-ar", "8000", "-ac", "1", "-f", "s16le", "-"],
                              capture_output=True, check=True, timeout=60).stdout

def transcribe(pcm, skip=1):
    if not speech(pcm[16000 * skip:]):
        return ""                # whisper makes up words when given silence
    model = CFG.get("whisper_model") or os.path.expanduser("~/.palm-claude/ggml-small.bin")
    with tempfile.TemporaryDirectory() as d:
        wav = os.path.join(d, "voice.wav")
        # the first second holds the link's click and the beep
        subprocess.run([tool("ffmpeg"), "-v", "error", "-f", "s16le", "-ar", "8000", "-ac", "1", "-i", "-", "-ss", str(skip),
                        "-ar", "16000", wav], input=pcm, check=True, timeout=30)
        out = subprocess.run([tool("whisper-cli"), "-m", model, "-l", CFG.get("language", "auto"), "-nt", "-np", "-f", wav],
                             capture_output=True, text=True, check=True, timeout=90).stdout
    return re.sub(r"\[[^\]]*\]|\([^)]*\)", "", " ".join(out.split())).strip()   # drop [BLANK_AUDIO], (music)

class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.0"

    def log_message(self, fmt, *args):
        if os.environ.get("PALM_CLAUDE_DEBUG"):
            sys.stderr.write("%s %s\n" % (self.address_string(), fmt % args))

    def authed(self, q):
        tok = self.headers.get("X-Token") or (q.get("t") or [""])[0]
        return secrets.compare_digest(tok, CFG["token"])

    def proxied(self):
        """Came through a proxy such as Tailscale Funnel or Serve, so maybe from anywhere on the internet. The
        token alone must not be enough to run things then: no approving, no hooks, no switching to Away."""
        return any(self.headers.get(h) for h in ("Tailscale-Funnel-Request", "X-Forwarded-For", "X-Forwarded-Host"))

    def reply(self, code, body, ctype="text/plain; charset=utf-8"):
        b = body.encode("utf-8") if isinstance(body, str) else body
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(b)))
        self.end_headers()
        self.wfile.write(b)

    def transcribe_only(self):
        """the Create app's Speak button: sound in, words out. Nothing goes to the chat."""
        n = int(self.headers.get("Content-Length") or 0)
        if not 0 < n <= 2_000_000:
            return self.reply(413, "too long\n")
        try:
            text = transcribe(self.rfile.read(n))
        except (OSError, subprocess.SubprocessError) as e:
            print("transcribe: %s" % e, flush=True)
            return self.reply(500, "no speech recognition\n")
        return self.reply(200, text + "\n") if text else self.reply(422, "no words\n")

    def voice(self):
        """8 kHz 16-bit mono from the Kindle's headset -> text (whisper.cpp on this computer) -> the chat"""
        n = int(self.headers.get("Content-Length") or 0)
        if not 0 < n <= 2_000_000:
            return self.reply(413, "too long\n")
        try:
            text = transcribe(self.rfile.read(n))
        except (OSError, subprocess.SubprocessError) as e:
            print("voice: %s" % e, flush=True)
            return self.reply(500, "no speech recognition\n")
        if not text:
            return self.reply(422, "no words\n")
        return self.reply(200, text + "\n") if ST.say(text, home=not self.proxied()) else self.reply(409, "busy\n")

    def talk(self):
        """one turn of a call: what was said -> the chat -> the answer, spoken (8 kHz 16-bit mono back)"""
        n = int(self.headers.get("Content-Length") or 0)
        if not 0 < n <= 2_000_000:
            return self.reply(413, "too long\n")
        try:
            text = transcribe(self.rfile.read(n), skip=0)
            if not text:
                return self.reply(422, "no words\n")
            if not ST.say(text, CFG["call_model"], home=not self.proxied()):
                return self.reply(409, "busy\n")
            answer = ST.answer_text()
            return self.reply(200, speak(answer), "application/octet-stream")
        except (OSError, subprocess.SubprocessError) as e:
            print("talk: %s" % e, flush=True)
            return self.reply(500, "no speech on this computer\n")

    def create(self):
        """the Create app: a description (and the app to change) -> a new app's Lua (see create.py)"""
        if not CREATING.acquire(blocking=False):
            return self.reply(409, "busy\n")
        try:
            d = json.loads(self.body())
            ask = lambda system, prompt: create.ask_claude(system, prompt, CFG.get("create_model", "sonnet"), CFG["claude"])
            with tempfile.TemporaryDirectory() as out:
                create.create(str(d["description"])[:2000], out, ask, str(d["previous"])[:20000] if d.get("previous") else None)
                with open(os.path.join(out, "app.lua"), encoding="utf-8") as f:
                    return self.reply(200, f.read())
        except (ValueError, KeyError, TypeError) as e:
            print("create: bad request: %r" % e, flush=True)
            return self.reply(400, "bad request\n")
        except (OSError, RuntimeError, subprocess.SubprocessError) as e:
            print("create: %s" % e, flush=True)
            return self.reply(422, str(e).splitlines()[0][:90] + "\n")
        finally:
            CREATING.release()

    def body(self):
        n = int(self.headers.get("Content-Length") or 0)
        return self.rfile.read(min(n, 200000)).decode("utf-8", "replace") if n else ""

    def do_GET(self):
        u = urlparse(self.path); q = parse_qs(u.query)
        if u.path == "/":
            return self.reply(200, "Claude bridge for Palm OS\n")
        if not self.authed(q):
            return self.reply(403, "token\n")
        if u.path == "/feed":
            v = int((q.get("v") or ["0"])[0] or 0)
            ST.wait(v, min(int((q.get("wait") or ["25"])[0]), 50))
            return self.reply(200, ST.feed()[1])
        self.reply(404, "?\n")

    def do_POST(self):
        u = urlparse(self.path); q = parse_qs(u.query)
        if not self.authed(q):
            return self.reply(403, "token\n")
        if u.path == "/transcribe":
            return self.transcribe_only()
        if u.path == "/voice":
            return self.voice()
        if u.path == "/talk":
            return self.talk()
        if u.path == "/create":   # spends Claude usage and puts code on the device: from outside only if the owner says so
            if self.proxied() and CFG["create_from_outside"] is not True:
                return self.reply(409, "only in your own network\n")
            return self.create()
        data = self.body()
        if self.proxied() and (u.path == "/hook" or (u.path == "/away" and data.strip() == "1")
                               or (u.path == "/answer" and data.split()[1:] != ["deny"])):
            return self.reply(409, "only in your own network\n")
        if u.path == "/hook":
            try:
                h = json.loads(data)
            except ValueError:
                return self.reply(400, "{}", "application/json")
            r = ST.permission(h) if h.get("hook_event_name") == "PermissionRequest" else ST.hook(h)
            return self.reply(200, json.dumps(r), "application/json")
        if u.path == "/answer":
            parts = data.split()
            ok = len(parts) == 2 and ST.answer(parts[0], parts[1])
            return self.reply(200 if ok else 404, "ok\n" if ok else "gone\n")
        if u.path == "/say":
            return self.reply(200, "ok\n") if ST.say(data, home=not self.proxied()) else self.reply(409, "busy\n")
        if u.path == "/new":
            return self.reply(200, "ok\n") if ST.new_chat() else self.reply(409, "busy\n")
        if u.path == "/away":
            ST.set_away(data.strip() == "1")
            return self.reply(200, "ok\n")
        self.reply(404, "?\n")


CREATING = threading.Lock()


def main():
    srv = ThreadingHTTPServer((CFG["listen"], CFG["port"]), Handler)
    srv.daemon_threads = True
    print("Claude bridge on %s:%d (token in %s)" % (CFG["listen"], CFG["port"], CONF), flush=True)
    srv.serve_forever()


if __name__ == "__main__":
    main()
