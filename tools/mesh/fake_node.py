#!/usr/bin/env python3
"""A pretend mesh node for trying meshd and the Mesh app: a Meshtastic node or a MeshCore companion radio on a TCP
port, with a few made-up nodes and messages.  fake_node.py meshtastic|meshcore PORT   (serves until stopped)
fake_node.py test ./meshd  runs both against meshd and checks what it writes."""
import os, socket, struct, subprocess, sys, tempfile, threading, time

def vint(v):
    out = b''
    while v >= 0x80: out += bytes([v & 0x7f | 0x80]); v >>= 7
    return out + bytes([v])
def fu(n, v): return vint(n << 3) + vint(v)
def f32(n, v): return vint(n << 3 | 5) + struct.pack('<I', v)
def ff(n, v): return vint(n << 3 | 5) + struct.pack('<f', v)
def fb(n, d): return vint(n << 3 | 2) + vint(len(d)) + d
def fi(n, v): return vint(n << 3 | 5) + struct.pack('<i', v)
def pos(la, lo): return fi(1, round(la * 1e7)) + fi(2, round(lo * 1e7))   # Position: latitude_i, longitude_i
def parse(d):
    out, i = {}, 0
    def rv():
        nonlocal i
        v = s = 0
        while True:
            c = d[i]; i += 1; v |= (c & 0x7f) << s; s += 7
            if c < 0x80: return v
    while i < len(d):
        k = rv(); n, w = k >> 3, k & 7
        if w == 0: out[n] = rv()
        elif w == 2: l = rv(); out[n] = d[i:i + l]; i += l
        elif w == 5: out[n] = struct.unpack('<I', d[i:i + 4])[0]; i += 4
        else: break
    return out

ME, KIM, ROOF, QUIET = 0x11112222, 0xaabbccdd, 0x33334444, 0x55556666
WHERE = {ME: (50.1109, 8.6821), KIM: (50.1155, 8.6842)}   # QUIET keeps its position to itself; ROOF sends one in a packet
class Meshtastic:
    def __init__(self, sock): self.s, self.buf, self.got = sock, b'', []
    def put(self, m): self.s.sendall(b'\x94\xc3' + struct.pack('>H', len(m)) + m)
    def packet(self, frm, to, port, payload, pid=0, extra=b'', channel=0):
        data = fu(1, port) + fb(2, payload) + extra
        self.put(fb(2, f32(1, frm) + f32(2, to) + (fu(3, channel) if channel else b'') + fb(4, data) + f32(6, pid or int(time.time() * 1000) & 0xffffff) + f32(7, int(time.time())) + ff(8, 6.5) + fu(9, 1) + fu(15, 3)))
    def node(self, num, long, short, batt):
        self.put(fb(4, fu(1, num) + fb(2, fb(2, long.encode()) + fb(3, short.encode())) + (fb(3, pos(*WHERE[num])) if num in WHERE else b'') + f32(5, int(time.time()) - 60) + fb(6, fu(1, batt)) + (fu(9, 2) if num == KIM else b'')))
    def feed(self, d):
        self.buf += d
        while len(self.buf) >= 4:
            if self.buf[:2] != b'\x94\xc3': self.buf = self.buf[1:]; continue
            n = struct.unpack('>H', self.buf[2:4])[0]
            if len(self.buf) < 4 + n: return
            self.frame(parse(self.buf[4:4 + n])); self.buf = self.buf[4 + n:]
    def frame(self, m):
        if 3 in m:
            self.s.sendall(b'debug text\r\n')
            self.put(fb(3, fu(1, ME)))
            self.node(ME, 'Balcony', 'BALC', 96); self.node(KIM, 'Kim', 'KIM1', 71); self.node(ROOF, 'Relay Roof', 'ROOF', 82); self.node(QUIET, 'Quiet', 'QUIE', 50)
            self.put(fb(10, fb(2, b'') + fu(3, 1)))                        # the primary channel, no name
            self.put(fb(10, fu(1, 1) + fb(2, fb(3, b'Family')) + fu(3, 2)))
            self.put(fb(10, fu(1, 2)))                                       # a free slot
            self.put(fb(5, fb(6, fu(1, 1) + fu(8, 3))))
            self.put(fu(7, m[3]))
            self.packet(KIM, 0xffffffff, 1, 'Anyone on the hill today? – Grüße 👋'.encode(), pid=501)
            self.packet(KIM, ME, 1, b'See you at the bridge', pid=502)
            self.packet(ROOF, 0xffffffff, 3, pos(39.4699, -0.3763) + fu(3, 15), pid=503)   # a position packet, west of Greenwich
            self.packet(ME, 0xffffffff, 3, pos(*WHERE[ME]) + fu(3, 230) + f32(4, int(time.time()) - 5), pid=504)   # your node's own, with height and time
        elif 1 in m:
            p = parse(m[1]); data = parse(p[4])
            self.got.append((p[2], p.get(3, 0), data[2]))
            self.packet(ME, ME, 5, fu(3, 0), extra=f32(6, p[6]))                  # heard: rebroadcast
            if p[2] != 0xffffffff: self.packet(p[2], ME, 5, b'', extra=f32(6, p[6]))   # delivered

PUB = {'Kim': bytes(range(1, 33)), 'Hill': bytes(range(101, 133))}
CWHERE = {'Kim': (50.1155, 8.6842)}   # Hill has no position (0, 0)
class MeshCore:
    def __init__(self, sock): self.s, self.buf, self.got, self.queue = sock, b'', [], []
    def put(self, m): self.s.sendall(b'>' + struct.pack('<H', len(m)) + m)
    def contact(self, name, kind):
        t = int(time.time()) - 60
        la, lo = CWHERE.get(name, (0, 0))
        self.put(bytes([3]) + PUB[name] + bytes([kind, 0, 2]) + bytes(64) + name.encode().ljust(32, b'\0') + struct.pack('<IiiI', t, round(la * 1e6), round(lo * 1e6), t))
    def feed(self, d):
        self.buf += d
        while len(self.buf) >= 3:
            n = struct.unpack('<H', self.buf[1:3])[0]
            if len(self.buf) < 3 + n: return
            self.frame(self.buf[3:3 + n]); self.buf = self.buf[3 + n:]
    def frame(self, c):
        now = int(time.time())
        if c[0] == 0x16: self.put(bytes([0x0d, 14, 50, 4]) + bytes(78))
        elif c[0] == 0x01:
            self.put(bytes([5]) + bytes(35) + struct.pack('<ii', 50110900, 8682100) + bytes(14) + b'Balcony')   # its own position at 36
            self.queue = [bytes([0x10, 26, 0, 0]) + PUB['Kim'][:6] + bytes([2, 0]) + struct.pack('<I', now - 30) + b'See you at the bridge',
                          bytes([0x11, 10, 0, 0, 0, 1, 0]) + struct.pack('<I', now - 20) + 'Sam: Wind is up – Grüße'.encode()]
        elif c[0] == 0x06: self.put(b'\0')
        elif c[0] == 0x04:
            self.put(bytes([2]) + struct.pack('<I', 2)); self.contact('Kim', 1); self.contact('Hill', 2)
            self.put(bytes([4]) + struct.pack('<I', now))
        elif c[0] == 0x1f:
            name = {0: b'Public', 1: b'Family'}.get(c[1], b'')
            self.put(bytes([0x12, c[1]]) + name.ljust(32, b'\0') + bytes(16))
        elif c[0] == 0x0a: self.put(self.queue.pop(0) if self.queue else b'\x0a')
        elif c[0] == 0x27:   # the node's own sensors: GPS, temperature, battery on channel 1, humidity on channel 2
            self.put(bytes([0x8b, 0]) + PUB['Kim'][:6] + bytes([1, 136]) + (501109).to_bytes(3, 'big') + (86821).to_bytes(3, 'big') + (11200).to_bytes(3, 'big')
                     + bytes([1, 103]) + (215).to_bytes(2, 'big') + bytes([1, 116]) + (395).to_bytes(2, 'big') + bytes([2, 104, 90]))
        elif c[0] == 0x28: self.put(bytes([0x15]) + b'gps:1')
        elif c[0] == 0x29: self.got.append(('var', c[1:])); self.put(b'\0')
        elif c[0] == 0x02:
            self.got.append(('dm', c[7:13], c[13:]))
            self.put(bytes([6, 0]) + b'ACK1' + struct.pack('<I', 5000)); self.put(bytes([0x82]) + b'ACK1' + struct.pack('<I', 900))
        elif c[0] == 0x03:
            self.got.append(('ch', c[2], c[7:])); self.put(b'\0')
        else: self.put(bytes([1, 1]))

def serve(kind, port, seen):
    srv = socket.socket(); srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); srv.bind(('127.0.0.1', port)); srv.listen(1)
    def run():
        while True:
            s, _ = srv.accept()
            node = (Meshtastic if kind == 'meshtastic' else MeshCore)(s); seen.append(node)
            try:
                while True:
                    d = s.recv(4096)
                    if not d: break
                    node.feed(d)
            except OSError: pass
    threading.Thread(target=run, daemon=True).start()

def test(binary):
    results = []
    def check(name, ok, detail=''):
        results.append(ok)
        if not ok: print('FAIL', name, detail)
    for kind, port in (('meshtastic', 14403), ('meshcore', 15000)):
        seen = []; serve(kind, port, seen)
        d = tempfile.mkdtemp()
        read = lambda n: open(os.path.join(d, n), encoding='cp1252').read() if os.path.exists(os.path.join(d, n)) else ''
        def add(n, t): open(os.path.join(d, n), 'a', encoding='cp1252').write(t)
        def until(f, s=6):
            end = time.time() + s
            while time.time() < end:
                if f(): return True
                time.sleep(0.1)
            return False
        add('account', 'net %s\nhost 127.0.0.1:%d\n' % (kind, port)); add('active', '')
        p = subprocess.Popen(binary.split() + [d], env=dict(os.environ, MESHD_IDLE='2'), stdout=subprocess.PIPE)
        check(kind + ' connects', until(lambda: 'state on' in read('status')), read('status'))
        check(kind + ' channels', until(lambda: 'c1|Family' in read('channels')), read('channels'))
        check(kind + ' first channel', ('c0|LongFast' if kind == 'meshtastic' else 'c0|Public') in read('channels'), read('channels'))
        check(kind + ' node name', 'node Balcony' in read('status'), read('status'))
        check(kind + ' nodes', '|Kim|' in read('nodes'), read('nodes'))
        check(kind + ' messages in', until(lambda: read('msgs').count('|in|') == 2), read('msgs'))
        kimkey, nonekey = ('daabbccdd', 'd55556666') if kind == 'meshtastic' else ('d010203040506', 'd65666768696a')
        check(kind + ' position of a node', until(lambda: kimkey + '|50.11550|8.68420' in read('positions')), read('positions'))
        check(kind + ' no position, no line', nonekey in read('nodes') and nonekey not in read('positions'), read('nodes') + read('positions'))
        check(kind + ' own position', 'me|50.11090|8.68210\n' in read('positions') and read('positions').count('50.11090') == 1, read('positions'))
        if kind == 'meshtastic': check(kind + ' position from a packet, west of Greenwich', until(lambda: 'd33334444|39.46990|-0.37630' in read('positions')), read('positions'))
        if kind == 'meshtastic':   # DIR/fix: your node's own report, with the fix's time and height; another node's is not yours
            until(lambda: len(read('fix').split()) == 5); fx = read('fix').split()
            check(kind + ' fix from your node', len(fx) == 5 and fx[2:] == ['50.110900', '8.682100', '230'] and abs(int(fx[1]) - int(fx[0]) - 5) <= 3 and abs(int(fx[1]) - time.time()) < 30, read('fix'))
        else: check(kind + ' no fix without a live report', read('fix') == '', read('fix'))
        check(kind + ' umlauts and dash', 'Grüße' in read('msgs') and ' - ' in read('msgs'), read('msgs'))
        kim = [l for l in read('msgs').split('\n') if 'bridge' in l][0].split('|')[1]
        add('request', 'send c1 Grüße to all\n')
        want = 'heard' if kind == 'meshtastic' else 'sent'
        check(kind + ' channel send', until(lambda: '|%s|' % want in read('msgs') and 'to all' in read('msgs')), read('msgs'))
        time.sleep(0.3)
        add('request', 'send %s on my way\n' % kim)
        check(kind + ' direct delivered', until(lambda: any('|delivered|' in l and 'on my way' in l for l in read('msgs').split('\n'))), read('msgs'))
        texts = [g[2] for g in seen[0].got]
        check(kind + ' node got UTF-8', 'Grüße to all'.encode() in texts and b'on my way' in texts, texts)
        os.remove(os.path.join(d, 'active'))
        try: p.wait(8); check(kind + ' ends when the app is gone', 'state off' in read('status'), read('status'))
        except subprocess.TimeoutExpired: p.kill(); check(kind + ' ends when the app is gone', False)
        log = p.stdout.read().decode()
        check(kind + ' no message text in the log', 'bridge' not in log and 'on my way' not in log, log)
    # MeshCore over Bluetooth LE: kbt is pretended (its ctl, its state, its mesh.sock that leads to the fake node)
    seen = []; serve('meshcore', 15001, seen)
    k = tempfile.mkdtemp(); d = tempfile.mkdtemp()
    os.mkfifo(k + '/ctl')
    got, st = [], {'s': ''}
    def setstate(line):
        open(k + '/state.new', 'w').write('tool|1\n' + line + '\n'); os.rename(k + '/state.new', k + '/state')
    def fake_kbt():
        fd = os.open(k + '/ctl', os.O_RDWR); buf = b''
        while True:
            buf += os.read(fd, 100)
            while b'\n' in buf:
                ln, buf = buf.split(b'\n', 1); ln = ln.decode(); got.append(ln)
                if ln.startswith('leconnect '): setstate('lec|pin|' + ln.split()[1] + '|')
                elif ln == 'lepass 123456': setstate('lec|ready|EE:00:00:00:00:07|')
                elif ln == 'ledisconnect': setstate('lec|off|EE:00:00:00:00:07|')
    threading.Thread(target=fake_kbt, daemon=True).start()
    srv = socket.socket(socket.AF_UNIX); srv.bind(k + '/mesh.sock'); srv.listen(1)
    def bridge():
        while True:
            c, _ = srv.accept(); t = socket.create_connection(('127.0.0.1', 15001))
            def pipe(a, b):
                try:
                    while True:
                        x = a.recv(4096)
                        if not x: break
                        b.sendall(x)
                except OSError: pass
            threading.Thread(target=pipe, args=(c, t), daemon=True).start(); threading.Thread(target=pipe, args=(t, c), daemon=True).start()
    threading.Thread(target=bridge, daemon=True).start()
    read = lambda n: open(os.path.join(d, n), encoding='cp1252').read() if os.path.exists(os.path.join(d, n)) else ''
    def until(f, s=8):
        end = time.time() + s
        while time.time() < end:
            if f(): return True
            time.sleep(0.1)
        return False
    open(d + '/account', 'w').write('net meshcore\nble EE:00:00:00:00:07 0\n'); open(d + '/active', 'w').write('')
    p = subprocess.Popen(binary.split() + [d], env=dict(os.environ, MESHD_IDLE='2', MESHD_KBT=k), stdout=subprocess.PIPE)
    check('ble: asks kbt to connect', until(lambda: 'leconnect EE:00:00:00:00:07 0' in got), got)
    check('ble: the app is told to ask for the number', until(lambda: 'state pin' in read('status')), read('status'))
    open(d + '/request', 'a').write('pin 123456\n')
    check('ble: the number goes to kbt', until(lambda: 'lepass 123456' in got), got)
    check('ble: connects over the bridge', until(lambda: 'state on' in read('status')), read('status'))
    check('ble: channels and messages', until(lambda: 'c1|Family' in read('channels') and read('msgs').count('|in|') == 2), read('channels') + read('msgs'))
    open(d + '/request', 'a').write('send c1 hello over ble\n')
    check('ble: a send reaches the node', until(lambda: b'hello over ble' in [g[2] for n in seen for g in n.got]), [g[2] for n in seen for g in n.got])
    os.remove(d + '/active')
    try: p.wait(8)
    except subprocess.TimeoutExpired: p.kill()
    check('ble: kbt is told to let go when the app is gone', 'ledisconnect' in got, got)
    log = p.stdout.read().decode()
    check('ble: no message text or number in the log', 'hello over ble' not in log and '123456' not in log, log)
    # emoji: with the Unicode plug-in on (DIR/utf8) the text stays UTF-8, and the files follow when it is switched on or off
    seen2 = []; serve('meshcore', 15002, seen2)
    d3 = tempfile.mkdtemp()
    rd = lambda n, enc='utf-8': open(os.path.join(d3, n), encoding=enc, errors='replace').read() if os.path.exists(os.path.join(d3, n)) else ''
    open(d3 + '/account', 'w').write('net meshcore\nhost 127.0.0.1:15002\n'); open(d3 + '/active', 'w').write('')
    p = subprocess.Popen(binary.split() + [d3], env=dict(os.environ, MESHD_IDLE='2'), stdout=subprocess.PIPE)
    check('emoji: connects', until(lambda: 'state on' in rd('status')), rd('status'))
    open(d3 + '/request', 'a', encoding='cp1252').write('send c1 Grüße\n')
    check('emoji: plain mode keeps Windows-1252', until(lambda: 'Gr\xfc\xdfe' in rd('msgs', 'cp1252')), rd('msgs', 'cp1252'))
    open(d3 + '/utf8', 'w').write('1')
    check('emoji: switching on converts what is kept', until(lambda: 'Grüße' in rd('msgs') and 'utf8' in rd('enc')), rd('msgs') + rd('enc'))
    open(d3 + '/request', 'a', encoding='utf-8').write('send c1 hi \U0001F642 and \U0001F680\n')
    check('emoji: they go out as they are', until(lambda: 'hi \U0001F642 and \U0001F680'.encode() in [g[2] for n in seen2 for g in n.got]), [g[2] for n in seen2 for g in n.got])
    check('emoji: and stay in the files', '\U0001F642 and \U0001F680' in rd('msgs'), rd('msgs'))
    open(d3 + '/request', 'a', encoding='utf-8').write('send c1 pic \ue004 and \ue092\n')   # the picture code points the app inserts
    check('emoji: pictures go out as the real emoji', until(lambda: 'pic \U0001F642 and \U0001F680'.encode() in [g[2] for n in seen2 for g in n.got]), [g[2] for n in seen2 for g in n.got])
    check('emoji: and stay pictures in the files', 'pic \ue004 and \ue092' in rd('msgs'), rd('msgs'))
    os.remove(d3 + '/utf8')
    check('emoji: switching off turns them into ?', until(lambda: 'hi ? and ?' in rd('msgs', 'cp1252') and '1252' in rd('enc')), rd('msgs', 'cp1252'))
    open(d3 + '/request', 'a', encoding='cp1252').write('clear c1\n')
    check('clear: a chat is forgotten', until(lambda: '|c1|' not in rd('msgs', 'cp1252') and '|c0|' in rd('msgs', 'cp1252')), rd('msgs', 'cp1252'))
    os.remove(d3 + '/active')
    try: p.wait(8)
    except subprocess.TimeoutExpired: p.kill()
    # sensors: the node's own GPS and readings, asked for while the Sensors page is open
    seen5 = []; serve('meshcore', 15005, seen5)
    d5 = tempfile.mkdtemp()
    rd5 = lambda n: open(os.path.join(d5, n)).read() if os.path.exists(os.path.join(d5, n)) else ''
    open(d5 + '/account', 'w').write('net meshcore\nhost 127.0.0.1:15005\n'); open(d5 + '/active', 'w').write('')
    p = subprocess.Popen(binary.split() + [d5], env=dict(os.environ, MESHD_IDLE='2'), stdout=subprocess.PIPE)
    check('sensors: connects', until(lambda: 'state on' in rd5('status')), rd5('status'))
    open(d5 + '/request', 'a').write('sense on\ngps on\n')
    check('sensors: position', until(lambda: 'g|50.1109|8.6821|112' in rd5('sensors')), rd5('sensors'))
    fx = rd5('fix').split()
    check('sensors: fix with its time', len(fx) == 5 and fx[2:] == ['50.110900', '8.682100', '112'] and fx[0] == fx[1] and abs(int(fx[0]) - time.time()) < 30, rd5('fix'))
    check('sensors: readings', 'm|1|temperature|21.5' in rd5('sensors') and 'm|1|voltage|3.95' in rd5('sensors') and 'm|2|humidity|45.0' in rd5('sensors'), rd5('sensors'))
    check('sensors: gps switched on', any(g[0] == 'var' and g[1] == b'gps:1' for n in seen5 for g in n.got) and until(lambda: 'v|gps|on' in rd5('sensors')), rd5('sensors'))
    open(d5 + '/request', 'a').write('sense off\n')
    os.remove(d5 + '/active')
    try: p.wait(8)
    except subprocess.TimeoutExpired: p.kill()
    # background: with DIR/keep meshd stays with the app closed, counts what arrives and asks for a sound; without it, it ends
    seen3 = []; serve('meshcore', 15003, seen3)
    d4 = tempfile.mkdtemp()
    open(d4 + '/account', 'w').write('net meshcore\nhost 127.0.0.1:15003\n'); open(d4 + '/keep', 'w').write(''); open(d4 + '/sound', 'w').write('')
    p = subprocess.Popen(binary.split() + [d4], env=dict(os.environ, MESHD_IDLE='1'), stdout=subprocess.PIPE)
    check('background: new messages are counted', until(lambda: os.path.exists(d4 + '/unread') and int(open(d4 + '/unread').read() or 0) >= 1), os.listdir(d4))
    check('background: a sound is asked for', os.path.exists(d4 + '/ping'), os.listdir(d4))
    time.sleep(3)
    check('background: still connected with the app closed', p.poll() is None, 'ended')
    open(d4 + '/active', 'w').write('')
    check('background: the app opening clears the count', until(lambda: not os.path.exists(d4 + '/unread')), os.listdir(d4))
    os.remove(d4 + '/active'); os.remove(d4 + '/keep')
    try: p.wait(8); ended = True
    except subprocess.TimeoutExpired: p.kill(); ended = False
    check('background: without keep it ends', ended, 'still running')
    print('%d of %d passed' % (sum(results), len(results)))

if __name__ == '__main__':
    if sys.argv[1] == 'test': test(sys.argv[2])
    else:
        serve(sys.argv[1], int(sys.argv[2]), [])
        while True: time.sleep(1000)
