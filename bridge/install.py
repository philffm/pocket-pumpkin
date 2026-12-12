#!/usr/bin/env python3
"""Set up the Claude bridge on this Mac: Claude Code's hooks, and a LaunchAgent that keeps the bridge running.

  python3 install.py            install (again: it replaces its own hooks, keeps everything else)
  python3 install.py --remove   take the hooks and the LaunchAgent out again

~/.claude/settings.json is backed up to settings.json.palm-backup before the first change. Only hooks whose
URL is this bridge's are added or removed.
"""
import json, os, plistlib, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from bridge import CFG, CONF  # noqa: E402  (creates the token on first run)

SETTINGS = os.path.expanduser("~/.claude/settings.json")
URL = "http://127.0.0.1:%d/hook" % CFG["port"]
EVENTS = {"SessionStart": 5, "UserPromptSubmit": 5, "PreToolUse": 5, "Notification": 5, "Stop": 5,
          "SessionEnd": 1, "PermissionRequest": CFG["hold"] + 30}
LABEL = "com.github.philffm.palm-claude"
PLIST = os.path.expanduser("~/Library/LaunchAgents/%s.plist" % LABEL)


def ours(group):
    return any(h.get("type") == "http" and str(h.get("url", "")).startswith("http://127.0.0.1:%d/" % CFG["port"])
               for h in group.get("hooks", []))


def edit_hooks(add):
    s = {}
    if os.path.exists(SETTINGS):
        with open(SETTINGS) as f:
            s = json.load(f)
        if not os.path.exists(SETTINGS + ".palm-backup"):
            shutil.copy2(SETTINGS, SETTINGS + ".palm-backup")
    hooks = s.setdefault("hooks", {})
    for ev in list(hooks):
        hooks[ev] = [g for g in hooks[ev] if not ours(g)]
        if not hooks[ev]:
            del hooks[ev]
    if add:
        for ev, t in EVENTS.items():
            hooks.setdefault(ev, []).append({"hooks": [{"type": "http", "url": URL, "timeout": t,
                                                        "headers": {"X-Token": CFG["token"]}}]})
    if not hooks:
        del s["hooks"]
    os.makedirs(os.path.dirname(SETTINGS), exist_ok=True)
    with open(SETTINGS + ".tmp", "w") as f:
        json.dump(s, f, indent=2)
    os.replace(SETTINGS + ".tmp", SETTINGS)


def launch_agent(add):
    if sys.platform != "darwin":
        return print("(not a Mac: start the bridge yourself: python3 %s/bridge.py)" % HERE)
    subprocess.run(["launchctl", "unload", PLIST], capture_output=True)
    if not add:
        if os.path.exists(PLIST):
            os.remove(PLIST)
        return
    os.makedirs(os.path.dirname(PLIST), exist_ok=True)
    log = os.path.expanduser("~/.palm-claude/bridge.log")
    # launchd starts with a bare PATH: give the bridge the one this shell has, so it finds `claude`
    with open(PLIST, "wb") as f:
        plistlib.dump({"Label": LABEL, "ProgramArguments": [sys.executable, os.path.join(HERE, "bridge.py")],
                       "RunAtLoad": True, "KeepAlive": True, "StandardOutPath": log, "StandardErrorPath": log,
                       "EnvironmentVariables": {"PATH": os.environ.get("PATH", "/usr/bin:/bin")}}, f)
    subprocess.run(["launchctl", "load", PLIST])


def address():
    for cmd in (["tailscale", "ip", "-4"], ["/Applications/Tailscale.app/Contents/MacOS/Tailscale", "ip", "-4"]):
        try:
            r = subprocess.run(cmd, capture_output=True, text=True, timeout=5)
            if r.returncode == 0 and r.stdout.strip():
                return r.stdout.split()[0], "Tailscale"
        except (OSError, subprocess.SubprocessError):
            pass
    try:
        r = subprocess.run(["ipconfig", "getifaddr", "en0"], capture_output=True, text=True, timeout=5)
        if r.stdout.strip():
            return r.stdout.strip(), "home network"
    except (OSError, subprocess.SubprocessError):
        pass
    return "<this Mac's address>", ""


if __name__ == "__main__":
    remove = "--remove" in sys.argv
    edit_hooks(not remove)
    launch_agent(not remove)
    if remove:
        print("Removed the bridge's hooks and LaunchAgent. (%s keeps the token; delete it if you like.)" % CONF)
        sys.exit(0)
    if not shutil.which("claude") and CFG["claude"] == "claude":
        print("Note: `claude` isn't on this PATH. Set \"claude\" in %s to its full path." % CONF)
    ip, how = address()
    print("\nClaude bridge installed. On the Kindle, Claude > Menu > Connect...:\n")
    print("  Address:  %s:%d%s" % (ip, CFG["port"], "   (%s)" % how if how else ""))
    print("  Token:    %s\n" % CFG["token"])
    print("Claude Code sessions started from now on report to the bridge (running ones: restart them).")
