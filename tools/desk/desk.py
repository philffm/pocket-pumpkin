#!/usr/bin/env python3
"""The Mac side of the Kindle's Desk app: collects a short status and sends it over SSH. See README.md."""
import argparse, json, os, re, shutil, subprocess, sys, time, urllib.request

HOME = os.path.expanduser("~")
DEFAULTS = {
    "name": "Mac",                 # shown on the Kindle's title tab
    "role": "terminal",           # "terminal": you type on it; "server": it works on its own
    "kindle": "",                  # address of the Kindle
    "port": 2222,
    "key": "~/.ssh/desk_kindle",   # a key of its own, see README.md
    "hub": "~/hub",
    "repos": [],                   # only these are looked at for agent/* branches
    "jobs": [],                    # job names that may be shown; any other is shown as "job"
    "disks": {"Internal disk": "/"},
    "every": 20,
}


def run(args, **kw):
    try:
        return subprocess.run(args, capture_output=True, text=True, timeout=20, **kw).stdout
    except (OSError, subprocess.TimeoutExpired):
        return ""


def clean(value, n=60):
    """One field: no separators, no control characters, and only what the Palm character set has."""
    s = " ".join(re.sub(r"[\x00-\x1f|]", " ", str(value)).split())
    return s.encode("cp1252", "replace").decode("cp1252")[:n]


def job(cfg, name):
    return name if name in cfg["jobs"] else "job"


def queue(cfg):
    """The hub's queue: {"running": {name, note, percent}, "waiting": [{prio, name, when}],
    "stuck": [{name, note}]}. Reads queue.json in the hub directory; adapt this one function to the real hub."""
    try:
        with open(os.path.join(os.path.expanduser(cfg["hub"]), "queue.json"), encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return {}


def memory_free():
    m = re.search(r"free percentage:\s*(\d+)%", run(["memory_pressure", "-Q"]))
    return int(m.group(1)) if m else None


def model():
    try:
        with urllib.request.urlopen("http://127.0.0.1:11434/api/ps", timeout=3) as r:
            names = [m.get("name", "") for m in json.load(r).get("models", [])]
    except (OSError, ValueError):
        return ""
    return "Model loaded: " + ", ".join(names) if names else "No model loaded"


def house(cfg):
    for label, path in cfg["disks"].items():
        try:
            free = shutil.disk_usage(os.path.expanduser(path)).free
        except OSError:
            yield label, "not there"
            continue
        yield label + " free", "%.1f TB" % (free / 1e12) if free >= 1e12 else "%d GB" % (free / 1e9)
    last = run(["tmutil", "latestbackup"]).strip()
    m = re.search(r"(\d{4})-(\d\d)-(\d\d)-(\d\d)(\d\d)", os.path.basename(last))
    if m:
        yield "Last backup", "%s.%s. %s:%s" % (m.group(3), m.group(2), m.group(4), m.group(5))


def branches(cfg):
    """agent/* branches with commits that the checked out branch does not have: something to review."""
    for repo in cfg["repos"]:
        repo = os.path.expanduser(repo)
        refs = run(["git", "-C", repo, "for-each-ref", "--no-merged=HEAD", "--format=%(refname:short)",
                    "refs/heads/agent/"]).split()
        for ref in refs:
            stat = run(["git", "-C", repo, "diff", "--shortstat", "HEAD..." + ref]).strip()
            n = [int(x) for x in re.findall(r"\d+", stat)] + [0, 0, 0]
            plus = n[1] if "insertion" in stat else 0
            minus = (n[2] if "insertion" in stat else n[1]) if "deletion" in stat else 0
            yield ref, "%s: %d files, +%d -%d" % (os.path.basename(repo), n[0], plus, minus)


def idle_seconds():
    m = re.search(r'"HIDIdleTime"\s*=\s*(\d+)', run(["ioreg", "-c", "IOHIDSystem", "-d", "4"]))
    return int(m.group(1)) / 1e9 if m else None


class State:
    """What outlives one round: seen items, the pause, and when someone came to the Mac."""

    def __init__(self, path):
        self.path = path
        try:
            with open(path, encoding="utf-8") as f:
                self.d = json.load(f)
        except (OSError, ValueError):
            self.d = {}
        self.d.setdefault("seen", [])
        self.d.setdefault("pause_until", 0)
        self.d.setdefault("last_input", 0)
        self.d.setdefault("arrived", 0)

    def save(self):
        os.makedirs(os.path.dirname(self.path), exist_ok=True)
        with open(self.path + ".part", "w", encoding="utf-8") as f:
            json.dump(self.d, f)
        os.replace(self.path + ".part", self.path)

    def presence(self, idle, now):
        """Coming back to the Mac after ten quiet minutes is one arrival."""
        if idle is not None and idle < 60:
            if now - self.d["last_input"] > 600:
                self.d["arrived"] = int(now)
            self.d["last_input"] = now

    def take(self, reply, now):
        """Only these words from the Kindle mean anything."""
        for line in reply.splitlines():
            if line == "pause 60":
                self.d["pause_until"] = now + 3600
            elif line == "resume":
                self.d["pause_until"] = 0
            elif re.fullmatch(r"seen [0-9a-f]{1,12}", line):
                self.d["seen"] = (self.d["seen"] + [line[5:]])[-200:]


def ident(*parts):
    h = 2166136261
    for c in "\0".join(parts).encode():
        h = (h ^ c) * 16777619 & 0xFFFFFFFF
    return "%08x" % h


def status(cfg, st, now):
    q = queue(cfg)
    paused = st.d["pause_until"] > now
    idle = idle_seconds()
    head = "batch paused" if paused else "you are at it" if idle is not None and idle < 120 else "quiet"
    lines = [["mac", clean(cfg["name"], 20), head, "server" if cfg["role"] == "server" else "terminal"]]
    if paused:
        lines.append(["pause", time.strftime("%H:%M", time.localtime(st.d["pause_until"]))])
    if st.d["arrived"] and now - st.d["arrived"] < 900:
        lines.append(["near", st.d["arrived"]])
    r = q.get("running")
    if r:
        lines.append(["run", clean(job(cfg, r.get("name", ""))), clean(r.get("note", "")), int(r.get("percent", 0))])
    free = memory_free()
    if free is not None:
        lines.append(["mem", 5 * round(free / 5), clean(model())])   # steps of 5: e-ink redraws on change
    for w in q.get("waiting", [])[:8]:
        lines.append(["q", int(w.get("prio", 2)), clean(job(cfg, w.get("name", ""))), clean(w.get("when", ""), 40)])
    for label, value in house(cfg):
        lines.append(["h", clean(label, 24), clean(value, 24)])
    waits = [("STUCK", job(cfg, s.get("name", "")), s.get("note", "")) for s in q.get("stuck", [])]
    waits += [("BRANCH", ref, note) for ref, note in branches(cfg)]
    for kind, name, note in waits:
        i = ident(kind, name, note)
        if i not in st.d["seen"]:
            lines.append(["w", i, kind, clean(name, 40), clean(note)])
    out = ""
    for line in lines:   # whole lines only, within what the Kindle takes
        s = "|".join(str(x) for x in line) + "\n"
        if len((out + s).encode("cp1252")) <= 2800:
            out += s
    return out


def send(cfg, text):
    """Returns the Kindle's answer, or None when it was not reached."""
    args = ["ssh", "-p", str(cfg["port"]), "-i", os.path.expanduser(cfg["key"]), "-o", "IdentitiesOnly=yes",
            "-o", "BatchMode=yes", "-o", "ConnectTimeout=8", "-o", "StrictHostKeyChecking=yes",
            "root@" + cfg["kindle"], "desk"]   # the word is ignored: the key is bound to desk.sh
    try:
        p = subprocess.run(args, input=text.encode("cp1252"), capture_output=True, timeout=30)
    except (OSError, subprocess.TimeoutExpired):
        return None
    return p.stdout.decode("cp1252", "replace") if p.returncode == 0 else None


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--config", default=HOME + "/.config/desk/config.json")
    ap.add_argument("--state", default=HOME + "/.config/desk/state.json")
    ap.add_argument("--print", action="store_true", help="show the status once, send nothing")
    a = ap.parse_args()
    cfg = dict(DEFAULTS)
    try:
        with open(a.config, encoding="utf-8") as f:
            cfg.update(json.load(f))
    except OSError:
        if not a.print:
            sys.exit("no config: " + a.config)
    st = State(a.state)
    if a.print:
        sys.stdout.write(status(cfg, st, time.time()))
        return
    if not re.fullmatch(r"[A-Za-z0-9._-]+", cfg["kindle"]):
        sys.exit('config: "kindle" must be a host name or address')
    while True:
        now = time.time()
        st.presence(idle_seconds(), now)
        answer = send(cfg, status(cfg, st, now))
        tapped = False
        if answer is not None:
            tapped = any(line != "idle" for line in answer.splitlines())
            st.take(answer, now)
        st.save()
        if tapped:   # show the result of a tap at once
            continue
        wait = max(5, int(cfg["every"]))
        if answer is None or "idle" in answer.splitlines():
            wait = max(wait, 120)
        while wait > 0:
            if st.d["pause_until"] > time.time():   # the hub waits while there was recent activity
                stamp = os.path.join(os.path.expanduser(cfg["hub"]), "interactive.stamp")
                if os.path.isdir(os.path.dirname(stamp)):
                    with open(stamp, "a"):
                        os.utime(stamp)
            time.sleep(min(wait, 60))
            wait -= 60


if __name__ == "__main__":
    main()
