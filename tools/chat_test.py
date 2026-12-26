#!/usr/bin/env python3
# Tests pumpkin-chat (the XMPP helper of Chat) against a made-up server on 127.0.0.1 with its own test certificates.
# Linux: python3 tools/chat_test.py /path/to/pumpkin-chat    (needs the openssl program)
import base64, hashlib, hmac, os, re, shutil, socket, ssl, subprocess, sys, tempfile, threading, time

HELPER = os.path.abspath(sys.argv[1])
T = tempfile.mkdtemp(prefix="chattest")
PASSWORD = "correct-horse"
fails = []


def check(what, cond):
    print(("ok   " if cond else "FAIL ") + what)
    if not cond:
        fails.append(what)


def sh(*a):
    subprocess.run(a, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=T)


def make_certs():
    sh("openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", "ca.key", "-out", "ca.pem", "-days", "2",
       "-subj", "/CN=Test CA", "-addext", "basicConstraints=critical,CA:TRUE")
    for name, dns in (("good", "example.test"), ("wrong", "other.test")):
        sh("openssl", "req", "-newkey", "rsa:2048", "-nodes", "-keyout", name + ".key", "-out", name + ".csr", "-subj", "/CN=" + dns)
        with open(os.path.join(T, name + ".ext"), "w") as f:
            f.write("subjectAltName=DNS:%s\n" % dns)
        sh("openssl", "x509", "-req", "-in", name + ".csr", "-CA", "ca.pem", "-CAkey", "ca.key", "-CAcreateserial",
           "-out", name + ".pem", "-days", "2", "-extfile", name + ".ext")


class Server(threading.Thread):
    def __init__(self, mode):
        super().__init__(daemon=True)
        self.mode, self.got, self.password_seen = mode, "", False
        self.sock = socket.socket()
        self.sock.bind(("127.0.0.1", 0))
        self.sock.listen(1)
        self.port = self.sock.getsockname()[1]

    def read_until(self, pattern):
        while not (m := re.search(pattern, self.buf, re.S)):
            d = self.c.recv(4096)
            if not d:
                raise ConnectionError
            self.got += d.decode("utf-8", "replace")
            self.buf += d.decode("utf-8", "replace")
        self.buf = self.buf[m.end():]
        return m

    def send(self, s):
        self.c.sendall(s.encode())

    def stream(self, features):
        self.read_until(r"<stream:stream[^>]*>")
        self.send("<?xml version='1.0'?><stream:stream from='example.test' id='s1' version='1.0' xmlns='jabber:client' "
                  "xmlns:stream='http://etherx.jabber.org/streams'><stream:features>%s</stream:features>" % features)

    def scram(self):
        m = self.read_until(r"<auth[^>]*mechanism='SCRAM-SHA-256'>([^<]*)</auth>")
        first = base64.b64decode(m[1]).decode()
        bare = first[3:]
        nonce = dict(x.split("=", 1) for x in bare.split(","))["r"] + "srv"
        salt = b"salty-salt"
        sfirst = "r=%s,s=%s,i=4096" % (nonce, base64.b64encode(salt).decode())
        self.send("<challenge xmlns='urn:ietf:params:xml:ns:xmpp-sasl'>%s</challenge>" % base64.b64encode(sfirst.encode()).decode())
        m = self.read_until(r"<response[^>]*>([^<]*)</response>")
        final = base64.b64decode(m[1]).decode()
        without, proof = final.rsplit(",p=", 1)
        auth = ",".join((bare, sfirst, without)).encode()
        salted = hashlib.pbkdf2_hmac("sha256", PASSWORD.encode(), salt, 4096)
        ck = hmac.digest(salted, b"Client Key", "sha256")
        sig = hmac.digest(hashlib.sha256(ck).digest(), auth, "sha256")
        if bytes(a ^ b for a, b in zip(base64.b64decode(proof), sig)) != ck:
            self.send("<failure xmlns='urn:ietf:params:xml:ns:xmpp-sasl'><not-authorized/></failure>")
            raise ConnectionError
        sk = hmac.digest(salted, b"Server Key", "sha256")
        v = hmac.digest(sk, auth, "sha256")
        if self.mode == "badsig":
            v = bytes(32)
        self.send("<success xmlns='urn:ietf:params:xml:ns:xmpp-sasl'>%s</success>" % base64.b64encode(b"v=" + base64.b64encode(v)).decode())

    def run(self):
        try:
            self.c, _ = self.sock.accept()
            self.c.settimeout(20)
            self.buf = ""
            if self.mode == "notls":
                self.stream("<mechanisms xmlns='urn:ietf:params:xml:ns:xmpp-sasl'><mechanism>PLAIN</mechanism></mechanisms>")
                self.read_until(r"</never>")
            self.stream("<starttls xmlns='urn:ietf:params:xml:ns:xmpp-tls'><required/></starttls>")
            self.read_until(r"<starttls[^>]*/>")
            self.send("<proceed xmlns='urn:ietf:params:xml:ns:xmpp-tls'/>")
            ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            name = "wrong" if self.mode == "wronghost" else "good"
            ctx.load_cert_chain(os.path.join(T, name + ".pem"), os.path.join(T, name + ".key"))
            self.c = ctx.wrap_socket(self.c, server_side=True)
            self.buf = ""
            self.stream("<mechanisms xmlns='urn:ietf:params:xml:ns:xmpp-sasl'><mechanism>SCRAM-SHA-256</mechanism><mechanism>PLAIN</mechanism></mechanisms>")
            self.scram()
            self.stream("<bind xmlns='urn:ietf:params:xml:ns:xmpp-bind'/>")
            self.read_until(r"<iq[^>]*id='bind'.*?</iq>")
            self.send("<iq type='result' id='bind'><bind xmlns='urn:ietf:params:xml:ns:xmpp-bind'><jid>me@example.test/kindle</jid></bind></iq>")
            self.chat()
        except (ConnectionError, OSError, ssl.SSLError):
            pass

    def chat(self):
        while True:
            m = self.read_until(r"<(iq|message|presence)\b[^>]*?(/>|>.*?</\1>)|</stream:stream>")
            s = m[0]
            if s == "</stream:stream>":
                return
            if "jabber:iq:roster" in s and "type='get'" in s:
                self.send("<iq type='result' id='roster'><query xmlns='jabber:iq:roster'>"
                          "<item jid='alex@example.test' name='Alex' subscription='both'><group>Family</group></item>"
                          "<item jid='sam@example.test' name='Sam | the &amp; second' subscription='both'/></query></iq>")
            elif "urn:xmpp:mam:2" in s:
                def arch(i, frm, to, body, owner=""):
                    return ("<message %sto='me@example.test/kindle'><result xmlns='urn:xmpp:mam:2' id='%s'><forwarded xmlns='urn:xmpp:forward:0'>"
                            "<delay xmlns='urn:xmpp:delay' stamp='2026-12-24T09:4%s:00Z'/><message xmlns='jabber:client' type='chat' from='%s' to='%s' id='m%s'>"
                            "<body>%s</body></message></forwarded></result></message>") % (owner, i, i[-1], frm, to, i, body)
                self.send(arch("a1", "alex@example.test/phone", "me@example.test", "Are you up? Breakfast in half an hour."))
                self.send(arch("a2", "me@example.test/phone", "alex@example.test", "Yes, on my way down."))
                self.send(arch("a3", "alex@example.test/phone", "me@example.test", "FORGED archive", "from='mallory@evil.test' "))
                self.send("<iq type='result' id='mam'><fin xmlns='urn:xmpp:mam:2' complete='true'><set xmlns='http://jabber.org/protocol/rsm'><last>a2</last></set></fin></iq>")
            elif s.startswith("<presence") and "muc" not in s and "to=" not in s:
                self.send("<presence from='alex@example.test/phone'><status>Back at six</status></presence>")
                self.send("<presence from='sam@example.test/x'><show>away</show></presence>")
                self.send("<message from='mallory@evil.test'><received xmlns='urn:xmpp:carbons:2'><forwarded xmlns='urn:xmpp:forward:0'>"
                          "<message from='alex@example.test/p' to='me@example.test' type='chat'><body>FORGED carbon</body></message></forwarded></received></message>")
                self.send("<message from='me@example.test'><sent xmlns='urn:xmpp:carbons:2'><forwarded xmlns='urn:xmpp:forward:0'>"
                          "<message from='me@example.test/phone' to='sam@example.test' type='chat' id='c1'><body>see you there</body></message></forwarded></sent></message>")
                self.send("<message from='alex@example.test/phone' type='chat' id='l1'><body>Can you bring bread? 🍞 — Grüße</body></message>")
            elif "protocol/muc" in s:
                room = re.search(r"to='([^'/]+)/([^']+)'", s)
                self.send("<presence from='%s/%s'/>" % (room[1], room[2]))
                self.send("<message from='%s/Noor' type='groupchat' id='g1'><body>the 10:12 train works</body></message>" % room[1])
            elif s.startswith("<message") and "type='groupchat'" in s:
                body = re.search(r"<body>(.*?)</body>", s, re.S)[1]
                self.send("<message from='family@rooms.example.test/me' type='groupchat' id='g2'><body>%s</body></message>" % body)
            elif s.startswith("<message"):
                self.send("<message from='alex@example.test/phone' type='chat' id='l2'><body>Thanks!</body></message>")


def account(server, password=PASSWORD):
    return ("me@example.test\n%s\n127.0.0.1:%d\n" % (password, server.port)).encode()


def signin(mode, password=PASSWORD):
    s = Server(mode)
    s.start()
    r = subprocess.run([HELPER, "check", os.path.join(T, "ca.pem")], input=account(s, password), capture_output=True, timeout=60)
    s.join(5)
    return r, s


def read(p):
    try:
        with open(p, "rb") as f:
            return f.read()
    except OSError:
        return b""


def waitfor(cond, seconds=15):
    end = time.time() + seconds
    while time.time() < end:
        if cond():
            return True
        time.sleep(0.2)
    return False


make_certs()
r, s = signin("ok")
check("signs in (STARTTLS, SCRAM-SHA-256, bind): " + r.stderr.decode().strip(), r.returncode == 0)
r, s = signin("wronghost")
check("refuses a certificate for another name", r.returncode != 0 and b"certificate" in r.stderr)
check("... and sends no sign-in to it", "<auth" not in s.got)
r, s = signin("notls")
check("refuses a server without encryption", r.returncode != 0 and b"no encryption" in r.stderr and "<auth" not in s.got)
r, s = signin("ok", "wrong-password")
check("says when the password is wrong", r.returncode != 0 and b"password" in r.stderr)
r, s = signin("badsig")
check("refuses a server that does not know the password", r.returncode != 0 and b"prove" in r.stderr)

app = os.path.join(T, "PALM", "Chat")
d, cache = os.path.join(app, "xmpp"), os.path.join(T, "cache")
os.makedirs(d)
open(os.path.join(app, "active"), "w").close()
open(os.path.join(d, "on"), "w").close()   # switched on in Chat > Services


def start():
    s = Server("ok")
    s.start()
    p = subprocess.Popen([HELPER, "run", d, cache, os.path.join(T, "ca.pem"), "60"], stdin=subprocess.PIPE, stderr=subprocess.PIPE)
    p.stdin.write(account(s))
    p.stdin.close()
    return s, p


def ask(line):
    with open(os.path.join(d, "request"), "ab") as f:
        f.write(line + b"\n")


s, p = start()
convs = lambda: read(os.path.join(d, "convs"))
check("lists the chats", waitfor(lambda: b"Can you bring bread?" in convs() and b"see you there" in convs()))
c = convs()
check("Windows-1252 for the app, ? for what it lacks", "Gr\u00fc\u00dfe".encode("cp1252") in c and b"? \x97 " in c)
check("no forged carbon or archive entry", b"FORGED" not in c)
check("the carried-over message is mine", b"You: see you there" in c)
check("unread is counted", re.search(rb"alex@example.test\|Alex\|[^|]*\|1\|", c) is not None)
roster = read(os.path.join(d, "roster"))
check("roster with groups, separators taken out of names", b"alex@example.test|Alex|Family|o|Back at six|" in roster and b"Sam   the & second|Contacts|a" in roster)
ask(b"open alex@example.test")
chat = lambda: read(os.path.join(d, "chat"))
check("opens a chat with the history", waitfor(lambda: b"Breakfast" in chat() and b"|o|You|Yes, on my way down." in chat()))
ask(b"send alex@example.test Yes <b>&</b> 'sure' \xfc")
check("sends, and the answer arrives", waitfor(lambda: b"Thanks!" in chat()))
check("... escaped on the wire, as UTF-8", "Yes &lt;b&gt;&amp;&lt;/b&gt; &apos;sure&apos; \u00fc" in s.got)
ask(b"join family@rooms.example.test")
check("joins a room", waitfor(lambda: b"Noor: the 10:12 train works" in convs()))
ask(b"send not-an-address hi")
check("refuses a bad address", waitfor(lambda: b"not an address" in read(os.path.join(d, "status"))))
ask(b"status d")
check("sets the status", waitfor(lambda: "<show>dnd</show>" in s.got))
os.remove(os.path.join(app, "active"))
try:
    rc = p.wait(10)
except subprocess.TimeoutExpired:
    p.kill()
    rc = -1
err = p.stderr.read().decode()
check("ends when the app closes: %s" % err.strip(), rc == 0)
check("... and says goodbye", "type='unavailable'" in s.got)

# a second start: what the archive repeats is not shown twice, and the room is joined again
open(os.path.join(app, "active"), "w").close()
s, p = start()
time.sleep(3)
check("asks the archive only for what is new", "<after>a2</after>" in s.got or "<after>" in s.got)
ask(b"open alex@example.test")
time.sleep(2)
check("no message twice", chat().count(b"Breakfast") == 1)
check("keeps the files private", not (os.stat(os.path.join(cache, "state")).st_mode & 0o077))
os.remove(os.path.join(app, "active"))
p.wait(10)
check("no memory errors", b"Sanitizer" not in p.stderr.read())

print("%d failed" % len(fails))
shutil.rmtree(T)
sys.exit(1 if fails else 0)
