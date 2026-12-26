#!/usr/bin/env python3
# Tests pumpkin-bitchat (the location channels of Chat) against a made-up relay on 127.0.0.1 with its own test
# certificate. Signatures are made and checked here with a second implementation of BIP-340. Nothing leaves the machine.
# Linux: python3 tools/chat_bitchat_test.py /path/to/pumpkin-bitchat    (needs the openssl program)
import base64, hashlib, json, os, shutil, socket, ssl, struct, subprocess, sys, tempfile, threading, time

HELPER = os.path.abspath(sys.argv[1])
T = tempfile.mkdtemp(prefix="bitchattest")
fails = []

# ---------------------------------------------------------------- BIP-340, the reference way
P = 2 ** 256 - 2 ** 32 - 977
N = 0xFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFEBAAEDCE6AF48A03BBFD25E8CD0364141
G = (0x79BE667EF9DCBBAC55A06295CE870B07029BFCDB2DCE28D959F2815B16F81798, 0x483ADA7726A3C4655DA4FBFC0E1108A8FD17B448A68554199C47D08FFB10D4B8)


def add(a, b):
    if a is None:
        return b
    if b is None:
        return a
    if a[0] == b[0] and (a[1] + b[1]) % P == 0:
        return None
    l = (3 * a[0] * a[0] * pow(2 * a[1], -1, P)) if a == b else ((b[1] - a[1]) * pow(b[0] - a[0], -1, P))
    x = (l * l - a[0] - b[0]) % P
    return x, (l * (a[0] - x) - a[1]) % P


def mul(k, a):
    r = None
    while k:
        if k & 1:
            r = add(r, a)
        a = add(a, a)
        k >>= 1
    return r


def tagged(tag, data):
    t = hashlib.sha256(tag.encode()).digest()
    return hashlib.sha256(t + t + data).digest()


def b32(x):
    return x.to_bytes(32, "big")


def sign(sk, msg):
    Q = mul(sk, G)
    d = sk if Q[1] % 2 == 0 else N - sk
    k = int.from_bytes(tagged("BIP0340/nonce", b32(d) + b32(Q[0]) + msg), "big") % N
    R = mul(k, G)
    if R[1] % 2:
        k = N - k
    e = int.from_bytes(tagged("BIP0340/challenge", b32(R[0]) + b32(Q[0]) + msg), "big") % N
    return b32(Q[0]), b32(R[0]) + b32((k + e * d) % N)


def verify(pub, msg, sig):
    x = int.from_bytes(pub, "big")
    y = pow((x ** 3 + 7) % P, (P + 1) // 4, P)
    if y % 2:
        y = P - y
    r, s = int.from_bytes(sig[:32], "big"), int.from_bytes(sig[32:], "big")
    e = int.from_bytes(tagged("BIP0340/challenge", sig[:32] + pub + msg), "big") % N
    R = add(mul(s, G), mul((N - e) % N, (x, y)))
    return R is not None and R[1] % 2 == 0 and R[0] == r


def ident(ev):
    return hashlib.sha256(json.dumps([0, ev["pubkey"], ev["created_at"], ev["kind"], ev["tags"], ev["content"]], separators=(",", ":"), ensure_ascii=False).encode()).digest()


def event(sk, geohash, content, nick="Ann", at=None, kind=20000):
    ev = {"created_at": at or int(time.time()), "kind": kind, "tags": [["g", geohash], ["n", nick]], "content": content}
    ev["pubkey"] = b32(mul(sk, G)[0]).hex()
    h = ident(ev)
    ev["id"] = h.hex()
    ev["sig"] = sign(sk, h)[1].hex()
    return ev


def check(what, cond):
    print(("ok   " if cond else "FAIL ") + what)
    if not cond:
        fails.append(what)


# ---------------------------------------------------------------- the relay
got_reqs, got_events, conns = [], [], []


def recv_n(c, n):
    b = b""
    while len(b) < n:
        d = c.recv(n - len(b))
        if not d:
            raise OSError("closed")
        b += d
    return b


def send_frame(c, text, fin=True, op=1):
    d = text.encode()
    h = bytes([(0x80 if fin else 0) | op])
    h += bytes([len(d)]) if len(d) < 126 else bytes([126]) + struct.pack(">H", len(d))
    c.sendall(h + d)


def read_frame(c):
    a, b = recv_n(c, 2)
    n = b & 127
    if n == 126:
        n = struct.unpack(">H", recv_n(c, 2))[0]
    masked = b & 128
    mask = recv_n(c, 4) if masked else b"\0\0\0\0"
    d = bytes(x ^ mask[i & 3] for i, x in enumerate(recv_n(c, n)))
    return a & 15, bool(masked), d


unmasked = []


def serve_one(c):
    try:
        req = b""
        while not req.endswith(b"\r\n\r\n"):
            req += recv_n(c, 1)
        key = [l.split(b": ", 1)[1] for l in req.split(b"\r\n") if l.lower().startswith(b"sec-websocket-key")][0]
        acc = base64.b64encode(hashlib.sha1(key + b"258EAFA5-E914-47DA-95CA-C5AB0DC85B11").digest())
        c.sendall(b"HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + acc + b"\r\n\r\n")
        conns.append(c)
        while True:
            op, masked, d = read_frame(c)
            if not masked:
                unmasked.append(op)
            if op != 1:
                continue
            m = json.loads(d)
            if m[0] == "REQ":
                got_reqs.append(m)
                g = m[2]["#g"][0]
                if m[1].startswith("n-"):
                    if g == "u33d":
                        for k in (21, 22, 21):
                            send_frame(c, json.dumps(["EVENT", m[1], event(k, g, "", kind=20001)]))
                        bad = event(23, g, "", kind=20001)
                        bad["created_at"] -= 1
                        send_frame(c, json.dumps(["EVENT", m[1], bad]))
                elif g == "u33d":
                    send_frame(c, json.dumps(["EVENT", m[1], event(11, g, 'Hallo "Welt"\nzweite Zeile é 🎈 | \\ ')], ensure_ascii=True))
                    bad = event(12, g, "forged")
                    bad["content"] = "changed after signing"
                    send_frame(c, json.dumps(["EVENT", m[1], bad]))
                    other = event(13, "9q", "another place")
                    send_frame(c, json.dumps(["EVENT", m[1], other]))
                    same = json.dumps(["EVENT", m[1], event(14, g, "in two pieces")])
                    send_frame(c, same[:40], fin=False)
                    send_frame(c, "", op=9)
                    send_frame(c, same[40:], op=0)
                    send_frame(c, same)
            elif m[0] == "EVENT":
                got_events.append(m[1])
                send_frame(c, json.dumps(["OK", m[1]["id"], True, ""]))
                send_frame(c, json.dumps(["EVENT", "g-u33d", m[1]]))
    except (OSError, ssl.SSLError):
        pass


def serve(sock, ctx):
    while True:
        raw, _ = sock.accept()
        try:
            c = ctx.wrap_socket(raw, server_side=True)
        except (OSError, ssl.SSLError):
            continue
        threading.Thread(target=serve_one, args=(c,), daemon=True).start()


def sh(*a):
    subprocess.run(a, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=T)


sh("openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", "k.pem", "-out", "c.pem", "-days", "2",
   "-subj", "/CN=localhost", "-addext", "subjectAltName=DNS:localhost")
ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
ctx.load_cert_chain(T + "/c.pem", T + "/k.pem")
s = socket.socket()
s.bind(("127.0.0.1", 0))
s.listen(8)
port = s.getsockname()[1]
threading.Thread(target=serve, args=(s, ctx), daemon=True).start()

D, C = T + "/PALM/Chat/bitchat", T + "/cache"
os.makedirs(D)
os.makedirs(C)
os.makedirs(T + "/PALM/Departures")
open(T + "/PALM/Chat/active", "w").close()
open(T + "/PALM/Chat/utf8", "w").close()
open(D + "/on", "w").close()
with open(T + "/PALM/Departures/favs", "w") as f:
    f.write("Home\tx\tMain Station\tHome\tk\t52.5251,13.3694\n")
with open(T + "/PALM/Departures/favs", "ab") as f:
    f.write(b"Trip\tx\tStop\tX\xe0tiva\tk\t38.99,-0.52\n")
with open(C + "/relays.csv", "w") as f:
    f.write("Relay URL,Latitude,Longitude\nlocalhost:%d,52.5,13.4\n" % port)


def read(name):
    try:
        with open(D + "/" + name, encoding="utf-8") as f:
            return f.read()
    except OSError:
        return ""


def ask(line):
    with open(D + "/request", "a", encoding="utf-8") as f:
        f.write(line + "\n")


def wait(cond, seconds=15):
    end = time.time() + seconds
    while time.time() < end:
        if cond():
            return True
        time.sleep(0.2)
    return False


def start():
    # the leak check of a sanitizer build fails the exit (and may hang in a VM): only the memory errors are looked for
    return subprocess.Popen([HELPER, "run", D, C, T + "/c.pem", "60"], stderr=subprocess.PIPE, env=dict(os.environ, ASAN_OPTIONS="detect_leaks=0"))


p = start()
try:
    check("with no place joined nothing is contacted", wait(lambda: read("status") == "setup\n") and not conns)
    check("the saved places are offered", "|Near Home|" in read("roster") and read("roster").count("\n") == 4)
    check("a Latin-1 place name is kept", "Near X\u00e0tiva" in read("roster"))
    ask("look on")
    check("who is around is counted, each once, signed only", wait(lambda: "u33d|40 km|Home|2\n" in read("near"), 25))
    check("only where you are (Home) is listened to", read("near").count("\n") == 2)
    check("looking says nothing", not got_events)
    open(D + "/show", "w").close()
    check("Show me here says presence in both areas", wait(lambda: len([e for e in got_events if e["kind"] == 20001]) >= 2, 25))
    beats = [e for e in got_events if e["kind"] == 20001]
    check("presence is signed and carries only the area", all(ident(e).hex() == e["id"] and verify(bytes.fromhex(e["pubkey"]), ident(e), bytes.fromhex(e["sig"])) and e["content"] == "" and len(e["tags"]) == 1 and e["tags"][0][0] == "g" for e in beats))
    check("you are not counted yourself", "u33d|40 km|Home|2\n" in read("near"))
    os.remove(D + "/show")
    time.sleep(2)
    del got_events[:]
    ask("look off")
    time.sleep(1)
    del got_reqs[:]
    ask("open #U33D")
    check("the place is joined and asked for", wait(lambda: got_reqs) and got_reqs[0][2]["#g"] == ["u33d"] and got_reqs[0][2]["kinds"] == [20000])
    check("the status says connected", wait(lambda: read("status") == "ok anon|o|\n"))
    wait(lambda: "in two pieces" in read("chat"))
    time.sleep(1)
    chat = read("chat")
    check("a signed message is shown with name and key end", "|i|Ann#" in chat and 'Hallo "Welt" zweite Zeile é 🎈   \\ ' in chat)
    check("a changed message is not shown", "changed after signing" not in chat)
    check("another place's message is not shown", "another place" not in chat)
    check("a split message arrives once", chat.count("in two pieces") == 1)
    check("the chat says it is public", "Public: anyone can read this" in chat.split("\n")[0])
    ask("nick Kim")
    ask('send u33d Grüße "von" hier \\ 🎈')
    check("a message is sent", wait(lambda: got_events))
    ev = got_events[0] if got_events else {}
    if ev:
        check("its id is right", ident(ev).hex() == ev["id"])
        check("its signature is right", verify(bytes.fromhex(ev["pubkey"]), ident(ev), bytes.fromhex(ev["sig"])))
        check("its text is kept", ev["content"] == 'Grüße "von" hier \\ 🎈' and ev["kind"] == 20000)
        check("its tags name the place, the name and no GPS", ev["tags"] == [["g", "u33d"], ["n", "Kim"], ["t", "teleport"]])
    check("it is shown once, as mine", wait(lambda: read("chat").count("|o|Kim#") == 1))
    check("client frames are masked", not unmasked)
    ask("join u4p")
    check("a second place has a second key", wait(lambda: os.path.exists(C + "/key-u4p")) and open(C + "/key-u4p").read() != open(C + "/key-u33d").read())
    check("keys are private", oct(os.stat(C + "/key-u33d").st_mode & 0o777) == "0o600")
    ask("join not-a-place")
    ask("leave u4p")
    check("leaving removes the place and its key", wait(lambda: not os.path.exists(C + "/key-u4p") and read("convs").count("\n") == 1))
    os.remove(T + "/PALM/Chat/active")
    check("it ends when the app closes", wait(lambda: p.poll() is not None) and p.returncode == 0)
    err = p.stderr.read().decode(errors="replace")
    check("no sanitizer report", "ERROR: AddressSanitizer" not in err and "runtime error" not in err)
    open(T + "/PALM/Chat/active", "w").close()
    del got_reqs[:]
    p = start()
    check("the place and name are there after a restart", wait(lambda: got_reqs and read("status") == "ok Kim|o|\n"))
    # a certificate for another name is refused
    os.remove(T + "/PALM/Chat/active")
    wait(lambda: p.poll() is not None)
    with open(C + "/relays.csv", "w") as f:
        f.write("127.0.0.1:%d,52.5,13.4\n" % port)
    open(T + "/PALM/Chat/active", "w").close()
    del got_reqs[:]
    p = start()
    busy = wait(lambda: "busy" in read("status"))   # the status of the run before is replaced
    time.sleep(3)
    check("a relay with the wrong certificate is not used", busy and not got_reqs and "busy" in read("status"))
finally:
    if p.poll() is None:
        p.kill()
    shutil.rmtree(T, ignore_errors=True)
print("%d failed" % len(fails))
sys.exit(1 if fails else 0)
