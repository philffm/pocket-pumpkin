#!/usr/bin/env python3
"""Describe an app, get a Palm database: a model writes it for the Create kit (apps/Create), it is checked, then packed.

  create.py "a tally counter for cups of coffee" -o out/            via Claude Code on this computer (your sign-in)
  create.py "..." --provider openai --base-url https://openrouter.ai/api/v1 --model <id>
                                                                    any OpenAI-compatible server; key in $CREATE_API_KEY
  create.py "add a button that undoes" --change out/app.lua -o out/ change an app made before
"""
import argparse, json, os, random, re, shutil, string, subprocess, sys, tempfile, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
KIT = os.path.join(HERE, "..", "apps", "Create")

GUIDE = """You write one small app for a Palm-style e-ink device. Answer with ONE Lua code block and nothing else.

The app is a single call. It runs in a sandbox: only the names listed here exist.

app{
  title = "Short name",            -- at most 12 characters
  state = { ... },                 -- the app's data
  view = function(s) return { ...widgets... } end,   -- called again after every tap
}

Widgets: text(string)  big(value)  line()  button(label, function(s) ... end)
         row(button, button, ...)                    -- at most 4, short labels
         list(array_of_strings, function(s, index) ... end)   -- the function is optional
The device runs Lua 5.3 and its integers are 32 bit (up to 2147483647).
Also: math, string, table (insert remove concat sort unpack), pairs, ipairs, tostring, tonumber, type, select.
Nothing else: no files, network, clock, timers, text input, images, colours or own drawing.

Design: black on white, calm, one screen. About 26 characters per line and 8 lines or rows of buttons fit; nothing
scrolls, so page long content with buttons. Big buttons with plain words. No emoji, only Latin-1 characters.
If the description needs something that does not exist here, build the closest honest version and say what is
missing in a text() line. Data is forgotten when the app is left; do not claim it is saved."""


def ask_claude(system, prompt, model, claude=None):
    exe = claude or shutil.which("claude") or os.path.expanduser("~/.local/bin/claude")
    cmd = [exe, "-p", prompt, "--system-prompt", system, "--tools", "", "--strict-mcp-config",
           "--disable-slash-commands", "--no-session-persistence", "--setting-sources", ""]
    if model:
        cmd += ["--model", model]
    with tempfile.TemporaryDirectory() as empty:
        r = subprocess.run(cmd, cwd=empty, capture_output=True, text=True, timeout=300)
    if r.returncode:
        raise RuntimeError("claude: " + (r.stderr or r.stdout).strip()[:200])
    return r.stdout


def ask_openai(system, prompt, model, base_url, key):
    body = {"model": model, "messages": [{"role": "system", "content": system}, {"role": "user", "content": prompt}]}
    req = urllib.request.Request(base_url.rstrip("/") + "/chat/completions", json.dumps(body).encode(),
                                 {"Content-Type": "application/json", **({"Authorization": "Bearer " + key} if key else {})})
    with urllib.request.urlopen(req, timeout=300) as r:
        return json.load(r)["choices"][0]["message"]["content"]


def extract(answer):
    m = re.search(r"```(?:lua)?\s*\n(.*?)```", answer, re.S)
    code = (m.group(1) if m else answer).strip() + "\n"
    if "app{" not in code.replace("app {", "app{") and "app(" not in code:
        raise RuntimeError("the model did not return an app")
    if len(code) > 16000:
        raise RuntimeError("the app is too long")
    return code


def pack(code, outdir, creator):
    os.makedirs(outdir, exist_ok=True)
    src, prc = os.path.join(outdir, "app.lua"), os.path.join(outdir, "app.prc")
    open(src, "w", encoding="utf-8").write(code)
    m = re.search(r'title\s*=\s*"([^"]{1,24})"', code)
    name = re.sub(r"[^A-Za-z0-9 ]", "", m.group(1) if m else "").strip() or "My App"
    subprocess.run([sys.executable, os.path.join(KIT, "mkprc.py"), name, creator, src, prc], check=True)
    return name, prc


def check(prc):
    """None if the app ran, else what went wrong. Needs lua on this computer; without it nothing is checked."""
    lua = shutil.which("lua") or next((p for p in ("/opt/homebrew/bin/lua", "/usr/local/bin/lua") if os.path.exists(p)), None)
    if not lua:
        return None
    try:
        r = subprocess.run([lua, os.path.join(KIT, "check.lua"), prc], capture_output=True, text=True, timeout=30)
    except subprocess.TimeoutExpired:
        return "it did not finish"
    return None if r.returncode == 0 else (r.stdout + r.stderr).strip()[-400:]


def create(description, outdir, ask, previous=None, tries=2):
    """ask(system, prompt) -> answer. Returns (name, prc path). A creator id is kept for an app that is changed."""
    idfile = os.path.join(outdir, "creator")
    creator = open(idfile).read() if os.path.exists(idfile) else "Z" + "".join(random.choices(string.ascii_uppercase, k=3))
    prompt = description if not previous else "This app exists:\n```lua\n%s```\nChange it: %s" % (previous, description)
    for attempt in range(tries):
        code = extract(ask(GUIDE, prompt))
        name, prc = pack(code, outdir, creator)
        error = check(prc)
        if not error:
            open(idfile, "w").write(creator)
            return name, prc
        prompt = "This app was asked for: %s\nYour code:\n```lua\n%s```\nfails: %s\nFix it." % (description, code, error)
    os.remove(prc)
    raise RuntimeError("the app does not run: " + error)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("description")
    a.add_argument("-o", "--out", default="created")
    a.add_argument("--provider", choices=["claude", "openai"], default="claude")
    a.add_argument("--model", default=None)
    a.add_argument("--base-url", default="https://openrouter.ai/api/v1")
    a.add_argument("--change", help="the app.lua to change")
    o = a.parse_args()
    if o.provider == "claude":
        ask = lambda s, p: ask_claude(s, p, o.model or "sonnet")
    else:
        if not o.model:
            a.error("--model is needed for this provider")
        ask = lambda s, p: ask_openai(s, p, o.model, o.base_url, os.environ.get("CREATE_API_KEY", ""))
    previous = open(o.change, encoding="utf-8").read() if o.change else None
    name, prc = create(o.description, o.out, ask, previous)
    print("made %s: %s" % (name, prc))


if __name__ == "__main__":
    main()
