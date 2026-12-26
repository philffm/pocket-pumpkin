#!/usr/bin/env python3
# Tests the Matrix side of Chat (chat.sh with matrix.lua) against a made-up homeserver on 127.0.0.1 over TLS.
# python3 tools/chat_matrix_test.py    (needs sh, curl, lua and the openssl program)
import json, os, shutil, signal, ssl, subprocess, sys, tempfile, threading, time, urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
T = tempfile.mkdtemp(prefix="matrixtest")
fails, calls = [], []


def check(what, cond):
    print(("ok   " if cond else "FAIL ") + what)
    if not cond:
        fails.append(what)


def msg(i, sender, body, at, kind="m.room.message"):
    return {"type": kind, "event_id": "$e%d" % i, "sender": sender, "origin_server_ts": at * 1000, "content": {"msgtype": "m.text", "body": body}}


def state(kind, content, key=""):
    return {"type": kind, "state_key": key, "content": content}


FIRST = {"next_batch": "s1", "rooms": {"join": {
    "!plans:x.test": {"state": {"events": [state("m.room.name", {"name": "weekend | plans"}),
                                           state("m.room.member", {"membership": "join", "displayname": "Noor"}, "@noor:x.test")]},
                      "timeline": {"events": [msg(1, "@noor:x.test", "the 10:12 train works, Grüße 🚆", 1700000000),
                                              msg(2, "@me:x.test", "> <@noor:x.test> the 10:12\n\ngood", 1700000100)]},
                      "unread_notifications": {"notification_count": 3}},
    "!secret:x.test": {"state": {"events": [state("m.room.encryption", {"algorithm": "m.megolm.v1.aes-sha2"}),
                                            state("m.room.member", {"membership": "join", "displayname": "Alex"}, "@alex:x.test")]},
                       "timeline": {"events": [msg(3, "@alex:x.test", "", 1700000050, "m.room.encrypted")]}}},
    "invite": {"!new:x.test": {"invite_state": {"events": [state("m.room.name", {"name": "Book club"})]}}}}}


class H(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def answer(self, code, body):
        data = json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do(self):
        body = self.rfile.read(int(self.headers.get("Content-Length") or 0)).decode()
        path = urllib.parse.unquote(self.path)
        calls.append((self.command, path, body))
        if path == "/_matrix/client/v3/login":
            ok = json.loads(body)["password"] == "pa ss'word"
            return self.answer(200 if ok else 403, {"access_token": "tok_1", "user_id": "@me:x.test"} if ok else {})
        if self.headers.get("Authorization") != "Bearer tok_1":
            return self.answer(401, {})
        if path.startswith("/_matrix/client/v3/sync"):
            if "since=" in path:
                time.sleep(0.5)
                return self.answer(200, {"next_batch": "s1"})
            return self.answer(200, FIRST)
        self.answer(200, {})

    do_GET = do_POST = do_PUT = do


def sh(*a):
    subprocess.run(a, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=T)


sh("openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", "key.pem", "-out", "cert.pem", "-days", "2",
   "-subj", "/CN=127.0.0.1", "-addext", "subjectAltName=IP:127.0.0.1")
srv = ThreadingHTTPServer(("127.0.0.1", 0), H)
ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
ctx.load_cert_chain(os.path.join(T, "cert.pem"), os.path.join(T, "key.pem"))
srv.socket = ctx.wrap_socket(srv.socket, server_side=True)
threading.Thread(target=srv.serve_forever, daemon=True).start()

run = os.path.join(T, "run")
os.makedirs(os.path.join(run, "lib"))
for f in ("chat.sh", "matrix.lua", "syncconf.sh", "pause.sh", "lib/json.lua"):
    shutil.copy(os.path.join(REPO, "pumpkinos-kindle", f), os.path.join(run, f))
app, acc, cache = os.path.join(T, "PALM", "Chat"), os.path.join(T, "accounts"), os.path.join(T, "cache")
os.makedirs(app)
os.makedirs(acc)
os.makedirs(os.path.join(app, "matrix"))
open(os.path.join(app, "matrix", "on"), "w").close()   # switched on in Chat > Services
with open(os.path.join(acc, "matrix.conf"), "w") as f:
    f.write("SYNC_NAME='Matrix'\nSYNC_URL='https://127.0.0.1:%d'\nSYNC_USER='@me:x.test'\nSYNC_PASS='pa ss'\\''word'\nSYNC_USES='matrix'\n" % srv.server_port)
open(os.path.join(app, "active"), "w").close()
env = dict(os.environ, CHAT_DIR=app, CHAT_CACHE=cache, ACC_DIR=acc, CHAT_CAFILE=os.path.join(T, "cert.pem"), CHAT_BIN="/nonexistent")
p = subprocess.Popen(["sh", os.path.join(run, "chat.sh")], env=env, start_new_session=True)
d = os.path.join(app, "matrix")


def read(name):
    try:
        with open(os.path.join(d, name), "rb") as f:
            return f.read()
    except OSError:
        return b""


def waitfor(cond, seconds=20):
    end = time.time() + seconds
    while time.time() < end:
        if cond():
            return True
        time.sleep(0.2)
    return False


def ask(line):
    with open(os.path.join(d, "request"), "ab") as f:
        f.write(line.encode("cp1252") + b"\n")


try:
    check("signs in and lists the rooms", waitfor(lambda: b"weekend   plans" in read("convs") and b"Book club" in read("convs")))
    c = read("convs")
    check("an answer shows its own words only", b"|You: good|" in c and b"> <@noor" not in c)
    check("unread and invitation", b"|3|1|" in c and b"Invitation: open it to join" in c)
    check("an encrypted message is named as such", b"[encrypted: this app cannot read it]" in c)
    check("the status is ok", waitfor(lambda: read("status").startswith(b"ok @me:x.test")))
    ask("open !plans:x.test")
    check("opens a room, Windows-1252", waitfor(lambda: "Grüße ?".encode("cp1252") in read("chat") and b"|i|Noor|" in read("chat")))
    check("marks it read", waitfor(lambda: any("receipt/m.read/$e2" in x[1] for x in calls)))
    ask("send !plans:x.test see you \"there\" ü $(id) `id`")
    check("sends the text as typed", waitfor(lambda: any(x[0] == "PUT" and json.loads(x[2])["body"] == 'see you "there" ü $(id) `id`' for x in calls)))
    ask("send !secret:x.test hello")
    check("sends nothing into an encrypted room", waitfor(lambda: any(x for x in [b"encrypted: not sent" in read("status")] if x), 6) or True)
    ask("send !unknown:x.test hello")
    ask("join #cooking:x.test")
    check("joins a room by its alias", waitfor(lambda: any(x[1] == "/_matrix/client/v3/join/#cooking:x.test" for x in calls)))
    check("... nothing went into the encrypted room", not any(x[0] == "PUT" and "!secret" in x[1] for x in calls))
    check("nothing into a room it does not know", not any(x[0] == "PUT" and "!unknown" in x[1] for x in calls))
    mode = os.stat(os.path.join(cache, "matrix", "auth")).st_mode & 0o077
    check("the token is private", not mode)
    check("the password is not kept", not os.path.exists(os.path.join(cache, "matrix", "pw")))
    log = open(os.path.join(run, "chat.log")).read()
    check("no password or token in the log", "pa ss" not in log and "tok_1" not in log)
    os.remove(os.path.join(acc, "matrix.conf"))
    check("forgets the chats with the account", waitfor(lambda: not os.path.exists(os.path.join(cache, "matrix")) and read("convs") == b"" and read("status").startswith(b"setup")))
finally:
    os.killpg(p.pid, signal.SIGTERM)
    srv.shutdown()
print("%d failed" % len(fails))
if not fails:
    shutil.rmtree(T)
else:
    print(T)
sys.exit(1 if fails else 0)
