#!/usr/bin/env python3
# A stand-in for the radio, a speaker and two keyboards, to test kbt without Bluetooth.
# usage: test_peer.py KBT_BINARY WORKDIR [runner...]   (runner: e.g. qemu-arm-static)
# It checks what it can: pairing answers, channel set-up, sound frames, key reports. Exit 0: all passed.
import os, select, socket, struct, subprocess, sys, time

binary, work, runner = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]), sys.argv[3:]
os.makedirs(work, exist_ok=True)
for f in os.listdir(work):
    os.remove(os.path.join(work, f))
os.chdir(work)

SPK, KBD, NEW = 'AA:00:00:00:00:01', 'BB:00:00:00:00:02', 'CC:00:00:00:00:03'
def raw(a): return bytes.fromhex(a.replace(':', ''))[::-1]
KEY_SPK, KEY_KBD, KEY_NEW = bytes(range(16)), bytes(range(16, 32)), bytes(range(32, 48))
open('bt.conf', 'w').write('[Adapter]\nAddress = 11:22:33:44:55:66\n\n[%s]\nName = Test AirPods\nLinkKey = %s\nLinkKeyType = 4\nService = 0000110b-0000-1000-8000-00805f9b34fb\n'
                           % (SPK.lower(), KEY_SPK[::-1].hex()))
open('devices.conf', 'w').write('%s classic Apple Wireless Keyboard\n' % KBD)
open('khp.json', 'w').write('{"%s/P": {"link_key": {"authenticated": false, "value": "%s"}, "link_key_type": 4}}' % (KBD, KEY_KBD.hex()))

os.makedirs('d', exist_ok=True)
open('d/keys', 'w').write('%s %s 4 k Test AirPods\n' % (SPK, KEY_SPK.hex()))   # filed as a keyboard by mistake

results = []
def check(name, ok, extra=''):
    results.append(ok)
    print(('ok   ' if ok else 'FAIL ') + name + (' ' + extra if extra else ''), flush=True)

srv = socket.socket(socket.AF_UNIX)
srv.bind('hci.sock'); srv.listen(1)
sco_srv = socket.socket(socket.AF_UNIX)
sco_srv.bind('sco.sock'); sco_srv.listen(1)
env = dict(os.environ, KBT_SCO='sco.sock', KBT_HCI='hci.sock', KBT_UHID='uhid.bin', KBT_MOUSE='mouse.sock', BTMUSIC_GAIN='gain', BTMUSIC_KEYS='./buttons')
log = open('kbt.log', 'w')
proc = subprocess.Popen(runner + [binary, '-d', 'd', '-a', 'fifo', '-b', 'bt.conf', '-k', 'khp.json', '-n', 'devices.conf'], env=env, stdout=log, stderr=log)
srv.settimeout(10)
c, _ = srv.accept()

def event(code, data): c.sendall(bytes([4, code, len(data)]) + data)
def complete(op, ret=b'\0'): event(0x0e, b'\x01' + struct.pack('<H', op) + ret)
def status(op, st=0): event(0x0f, bytes([st, 1]) + struct.pack('<H', op))

links, by_addr = {}, {}
media = []          # sbc frames received
counts = {'keycalls': 0, 'suspend': 0, 'start': 0, 'buttons_rsp': 0}
pairing_log = []
volumes = []        # what kbt set the speaker's own volume to
watching = []       # link, channel and label of kbt's wish to hear about volume changes made on the speaker
rf = {'mute': 1, 'wait_credits': True, 'frames': [], 'at': b'', 'sent': [], 'closed': 0, 'sco': None}

def rfc_fcs(p):
    crc = 0xff
    for x in p:
        crc ^= x
        for _ in range(8): crc = crc >> 1 ^ 0xe0 if crc & 1 else crc >> 1
    return (0xff - crc) & 0xff
def rfc_frame(dlci, control, data=b'', credits=None):
    head = bytes([dlci << 2 | (1 if control != 0xef and control != 0xff else 1), control, len(data) << 1 | 1])
    body = bytes([credits]) if credits is not None else b''
    return head + body + data + bytes([rfc_fcs(head[:2] if control & 0xef == 0xef else head)])
def headset(l, ch, d):   # the hands-free side of a speaker, channel 3
    dlci, control, n = d[0] >> 2, d[1], d[2] >> 1
    check_fcs = d[-1] == rfc_fcs(d[:2] if control & 0xef == 0xef else d[:3])
    if not check_fcs: check('RFCOMM checksum', False, d.hex())
    k = 4 if control == 0xff else 3
    data = d[k:k + n]
    def out(*a, **kw): l.send(ch['remote'], rfc_frame(*a, **kw))
    def say(text): out(6, 0xef, text)
    if control == 0x3f:
        if dlci == 0: rf['n'], rf['batt'], rf['told'] = 0, False, False   # a new session starts from the beginning
        out(dlci, 0x73)
        return
    if control == 0x53:
        rf['closed'] += 1; return
    if dlci == 0 and data:
        if data[0] == 0x83:
            out(0, 0xef, bytes([0x81, data[1]]) + bytes([data[2], 0xe0]) + data[4:9] + bytes([7]))
        elif data[0] == 0xe3:
            out(0, 0xef, bytes([0xe1]) + data[1:])
            out(0, 0xef, data)          # and its own modem status
            if rf.get('mute'): rf['mute'] -= 1
            elif rf.get('wait_credits'): rf['wait_credits'] = 'waiting'
            else: say(b'AT+BRSF=895\r')
        return
    if dlci == 6 and control == 0xff and rf.get('wait_credits') == 'waiting':   # says nothing before this
        rf['wait_credits'] = 'got'
        say(b'AT+BRSF=895\r')
    if dlci == 6 and data:
        rf['at'] += data
        while b'\r\n' in rf['at'].lstrip(b'\r\n'):
            line, rf['at'] = rf['at'].lstrip(b'\r\n').split(b'\r\n', 1)
            rf['sent'].append(line.decode())
            if line.startswith(b'+BRSF: 1024'): rf['batt'] = True
            if line.startswith(b'+XAPL') and not rf.get('told'):
                rf['told'] = True; say(b'AT+IPHONEACCEV=2,2,0,1,7\r')
            if line == b'OK': rf['n'] = rf.get('n', 0) + 1
            if line == b'OK' and rf.get('batt') and rf.get('n') == 3:
                say(b'AT+XAPL=05AC-12AB-0100,2\r'); say(b'AT+BIEV=2,63\r')
            if line == b'OK':
                nxt = {1: b'AT+CIND=?\r', 2: b'AT+CIND?\r', 3: b'AT+CMER=3,0,0,1\r'}.get(rf['n'])
                if nxt: say(nxt)
sdp_answers = []

class Link:
    def __init__(s, addr, handle):
        s.addr, s.handle, s.chans, s.next, s.buf, s.need, s.ident = addr, handle, {}, 0x80, b'', 0, 10
        links[handle] = s; by_addr[addr] = s
    def send(s, cid, payload, pieces=1):
        pdu = struct.pack('<HH', len(payload), cid) + payload
        step = max(1, (len(pdu) + pieces - 1) // pieces)
        for off in range(0, len(pdu), step):
            part = pdu[off:off + step]
            c.sendall(b'\x02' + struct.pack('<HH', s.handle | (0x2000 if off == 0 else 0x1000), len(part)) + part)
    def sig(s, code, ident, data): s.send(1, struct.pack('<BBH', code, ident, len(data)) + data)
    def open_channel(s, psm):   # we call kbt
        local = s.next; s.next += 1; s.ident += 1
        s.chans[local] = {'psm': psm, 'remote': None, 'done': 0, 'media': False}
        s.sig(2, s.ident, struct.pack('<HH', psm, local))
        return local
    def by_psm(s, psm, nth=0):
        found = [k for k, v in s.chans.items() if v['psm'] == psm]
        return found[nth] if len(found) > nth else None

def avdtp(l, cid, label, mtype, sig, data=b''):
    l.send(l.chans[cid]['remote'], bytes([label << 4 | mtype, sig]) + data)

# ---- a node over Bluetooth LE: legacy pairing with a number on its screen, the serial service
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
def aes(key, data):
    e = Cipher(algorithms.AES(key), modes.ECB()).encryptor()
    return e.update(data) + e.finalize()
def smp_e(k, d): return aes(k[::-1], d[::-1])[::-1]
def c1(k, r, preq, pres, iat, ia, rat, ra):
    p1 = bytes([iat, rat]) + preq + pres
    p2 = ra + ia + bytes(4)
    t = smp_e(k, bytes(a ^ b for a, b in zip(r, p1)))
    return smp_e(k, bytes(a ^ b for a, b in zip(t, p2)))
def s1(k, r1, r2): return smp_e(k, r2[:8] + r1[:8])
NODE, OWN, PIN = 'EE:00:00:00:00:07', '11:22:33:44:55:66', 482913
le = {'writes': [], 'preq': b'', 'pres': b'', 'mconf': b'', 'srand': bytes(range(100, 116)), 'stk': b'', 'ltk': bytes(range(200, 216)), 'ediv': b'\x12\x34', 'rnd': bytes(range(8)), 'enc': False, 'bonded': False, 'fail': 0, 'cmds': []}
def uu(n): return bytes.fromhex('9ecadc240ee5a9e093f3a3b5') + bytes([n, 0, 0x40, 0x6e])
def le_peer(l, cid, d):
    if l.addr == MOUSE: mouse_peer(l, cid, d); return
    if cid == 6:
        if d[0] == 1:
            le['preq'] = d[:7]; le['pres'] = bytes([2, 0, 0, 0x05, 16, 0, 1])
            check('LE: the pairing request is keyboard-only, bonding and a number, no secure connections', d[1] == 2 and d[3] == 0x05 and d[5] == 0 and d[6] == 1, d.hex())
            l.send(6, le['pres'])
        elif d[0] == 3:
            le['mconf'] = d[1:17]
            tk = PIN.to_bytes(4, 'little') + bytes(12)
            l.send(6, b'\x03' + c1(tk, le['srand'], le['preq'], le['pres'], 0, raw(OWN), 1, raw(NODE)))
        elif d[0] == 4:
            tk = PIN.to_bytes(4, 'little') + bytes(12)
            if c1(tk, d[1:17], le['preq'], le['pres'], 0, raw(OWN), 1, raw(NODE)) != le['mconf']:
                le['fail'] += 1; l.send(6, bytes([5, 4])); return
            le['stk'] = s1(tk, le['srand'], d[1:17])
            l.send(6, b'\x04' + le['srand'])
    elif cid == 4:
        h = lambda x: struct.pack('<H', x)
        op = d[0]
        if op == 2: l.send(4, bytes([3]) + h(247))
        elif op == 6 and d[5:7] == b'\x00\x28' and d[7:23] == uu(1):
            l.send(4, bytes([7]) + h(0x10) + h(0x15))
        elif op == 8:
            start = struct.unpack('<H', d[1:3])[0]
            if start <= 0x11:
                l.send(4, bytes([9, 21]) + h(0x11) + bytes([0x0c]) + h(0x12) + uu(2) + h(0x13) + bytes([0x10]) + h(0x14) + uu(3))
            else: l.send(4, bytes([1, 8]) + h(start) + bytes([0x0a]))
        elif op == 4: l.send(4, bytes([5, 1]) + h(0x15) + h(0x2902))
        elif op == 0x12:
            if not le['enc']: l.send(4, bytes([1, 0x12]) + d[1:3] + bytes([0x0f]))
            else: le['cccd'] = d[3:5]; l.send(4, bytes([0x13]))
        elif op == 0x52 and struct.unpack('<H', d[1:3])[0] == 0x12: le['writes'].append(d[3:])
# ---- a Bluetooth LE mouse: "just works" pairing, the HID service, the smallest packets (MTU 23), asleep until moved
MOUSE = 'EE:00:00:00:00:09'
MAP = bytes.fromhex('050c0901a1018503751095011501268c0219012a8c028100c0'          # report 3: media keys
                    '05010902a1018502' '0901a100' '05091901291015002501951075018102'  # report 2: sixteen buttons,
                    '05011601f826ff07750c9502093009318106' '1581257f7508950109388106' 'c0c0')   # X, Y of 12 bits, wheel
mouse = {'awake': True, 'pending': None, 'ltk': bytes(range(150, 166)), 'ediv': b'\x56\x78', 'rnd': bytes(range(8, 16)), 'bonded': False,
         'stk': b'', 'preq': b'', 'mconf': b'', 'pairings': 0, 'subs': [], 'enc': []}
ATTRS = [(0x20, 0x2800), (0x21, 0x2803), (0x22, 0x2a4b), (0x23, 0x2803), (0x24, 0x2a4d), (0x25, 0x2902), (0x26, 0x2908),
         (0x27, 0x2803), (0x28, 0x2a4d), (0x29, 0x2902), (0x2a, 0x2908), (0x2b, 0x2803), (0x2c, 0x2a4a)]
def mouse_peer(l, cid, d):
    h = lambda x: struct.pack('<H', x)
    if cid == 6:
        if d[0] == 1:
            mouse['preq'] = d[:7]; mouse['pres'] = bytes([2, 3, 0, 1, 16, 0, 1]); mouse['pairings'] += 1
            l.send(6, mouse['pres'])
        elif d[0] == 3:
            mouse['mconf'] = d[1:17]
            l.send(6, b'\x03' + c1(bytes(16), le['srand'], mouse['preq'], mouse['pres'], 0, raw(OWN), 1, raw(MOUSE)))
        elif d[0] == 4:
            if c1(bytes(16), d[1:17], mouse['preq'], mouse['pres'], 0, raw(OWN), 1, raw(MOUSE)) != mouse['mconf']:
                l.send(6, bytes([5, 4])); return
            mouse['stk'] = s1(bytes(16), le['srand'], d[1:17])
            l.send(6, b'\x04' + le['srand'])
    elif cid == 4:
        op = d[0]
        if op == 2: l.send(4, bytes([3]) + h(23))
        elif op == 6 and d[5:9] == b'\x00\x28\x12\x18': l.send(4, bytes([7]) + h(0x20) + h(0x2c))
        elif op == 4:
            a, b = struct.unpack('<HH', d[1:5]); got = [x for x in ATTRS if a <= x[0] <= b][:5]
            l.send(4, bytes([5, 1]) + b''.join(h(x) + h(u) for x, u in got) if got else bytes([1, 4]) + h(a) + bytes([0x0a]))
        elif op in (0x0a, 0x0c):
            at = struct.unpack('<H', d[1:3])[0]; off = struct.unpack('<H', d[3:5])[0] if op == 0x0c else 0
            v = {0x22: MAP, 0x26: bytes([3, 1]), 0x2a: bytes([2, 1])}.get(at, b'')
            l.send(4, bytes([op + 1]) + v[off:off + 22])
        elif op == 0x08 and d[5:7] == b'\x19\x2a': l.send(4, bytes([9, 3]) + h(0x31) + bytes([73]))
        elif op == 0x12:
            mouse['subs'].append(struct.unpack('<H', d[1:3])[0]); l.send(4, bytes([0x13]))
def mouse_on():
    lk = Link(MOUSE, 0x32); lk.le = True; mouse['pending'] = None
    event(0x3e, b'\x01\0' + struct.pack('<H', 0x32) + bytes([0, 1]) + raw(MOUSE) + struct.pack('<HHH', 24, 0, 200) + b'\0')
def mouse_wake():
    mouse['awake'] = True
    if mouse['pending'] is not None: mouse_on()
le_links = {}
later, two_pending = [], []
chip = {'limit': 0, 'fail': 0, 'hold': 0}
def le_command(op, p):
    if op == 0x200d and addr_of(p[6:12]) != MOUSE and chip['limit'] and 0x32 in links:
        status(op, 0x09); return True
    if op == 0x200d and addr_of(p[6:12]) != MOUSE and chip['fail']:
        chip['fail'] -= 1; status(op); event(0x3e, b'\x01\x3e' + bytes(17)); return True   # an error with nothing in it
    if op == 0x200d and mouse['pending'] is not None:   # one connect at a time, as a real chip has it
        two_pending.append(addr_of(p[6:12])); status(op, 0x0c); return True
    if op == 0x200d and addr_of(p[6:12]) == MOUSE:
        status(op); mouse['pending'] = struct.unpack('<HH', p[:4])
        if mouse['awake']: mouse_on()
        return True
    if op == 0x200e:
        complete(op)
        if mouse['pending'] is not None:
            mouse['pending'] = None
            later.append((time.time() + 0.15, lambda: event(0x3e, b'\x01\x02' + bytes(17))))   # its end comes afterwards
        return True
    if op == 0x2019 and struct.unpack('<H', p[:2])[0] == 0x32:
        status(op); rnd, ediv, ltk = p[2:10], p[10:12], p[12:28]
        ok = (ltk == mouse['ltk'] and ediv == mouse['ediv'] and rnd == mouse['rnd']) if mouse['bonded'] else ltk == mouse['stk']
        mouse['enc'].append(('bonded' if mouse['bonded'] else 'stk', ok))
        event(0x08, bytes([0 if ok else 6]) + struct.pack('<HB', 0x32, 1 if ok else 0))
        if ok and not mouse['bonded']:
            mouse['bonded'] = True
            links[0x32].send(6, b'\x06' + mouse['ltk']); links[0x32].send(6, b'\x07' + mouse['ediv'] + mouse['rnd'])
        return True
    if op == 0x0406 and struct.unpack('<H', p[:2])[0] == 0x32:
        status(op); event(0x05, b'\0' + struct.pack('<H', 0x32) + b'\x16'); links.pop(0x32, None); return True
    if op == 0x2002: complete(op, b'\0' + struct.pack('<HB', 60, 3)); return True
    if op == 0x1009: complete(op, b'\0' + raw(OWN)); return True
    if op == 0x200d:
        status(op); a = addr_of(p[6:12]); lk = Link(a, 0x31); lk.le = True; le_links[0x31] = lk
        le['cmds'].append(('connect', p[5]))
        event(0x3e, b'\x01\0' + struct.pack('<H', 0x31) + bytes([0, p[5]]) + p[6:12] + struct.pack('<HHH', 24, 0, 200) + b'\0')
        return True
    if op == 0x2019:
        status(op); h = struct.unpack('<H', p[:2])[0]; rnd, ediv, ltk = p[2:10], p[10:12], p[12:28]
        ok = ltk == le['stk'] if not le['bonded'] else (ltk == le['ltk'] and ediv == le['ediv'] and rnd == le['rnd'])
        le['cmds'].append(('enc', 'bonded' if le['bonded'] else 'stk', ok))
        event(0x08, bytes([0 if ok else 6]) + struct.pack('<HB', h, 1 if ok else 0))
        if ok:
            le['enc'] = True
            if not le['bonded']:
                le['bonded'] = True
                lk = links[h]
                lk.send(6, b'\x06' + le['ltk']); lk.send(6, b'\x07' + le['ediv'] + le['rnd'])
        return True
    if op == 0x0406 and struct.unpack('<H', p[:2])[0] == 0x31:
        status(op); event(0x05, b'\0' + struct.pack('<H', 0x31) + b'\x16'); links.pop(0x31, None); le['enc'] = False; return True
    return False

def on_frame(l, cid, d):
    if getattr(l, 'le', False): le_peer(l, cid, d); return
    if cid == 1:
        code, ident, n = struct.unpack('<BBH', d[:4]); d = d[4:4 + n]
        if code == 2:        # kbt connects to us
            psm, scid = struct.unpack('<HH', d[:4])
            local = l.next; l.next += 1
            l.chans[local] = {'psm': psm, 'remote': scid, 'done': 0, 'media': l.by_psm(psm) is not None}
            l.sig(3, ident, struct.pack('<HHHH', local, scid, 0, 0))
            l.ident += 1
            l.sig(4, l.ident, struct.pack('<HHBBH', scid, 0, 1, 2, 672 if psm == 0x19 else 48 if psm in (0x11, 0x13) else 672))
        elif code == 3:      # its answer to our request
            dcid, scid, result, _ = struct.unpack('<HHHH', d[:8])
            if result == 0:
                l.chans[scid]['remote'] = dcid
                l.ident += 1
                l.sig(4, l.ident, struct.pack('<HHBBH', dcid, 0, 1, 2, 672))
            elif result != 1:
                l.chans[scid]['refused'] = result
        elif code == 4:
            dcid = struct.unpack('<H', d[:2])[0]
            ch = l.chans[dcid]
            l.sig(5, ident, struct.pack('<HHH', ch['remote'], 0, 0))
            ch['done'] += 1
        elif code == 5:
            scid = struct.unpack('<H', d[:2])[0]
            l.chans[scid]['done'] += 1
        return
    ch = l.chans.get(cid)
    if not ch:
        return
    psm = ch['psm']
    if psm == 0x19 and not ch['media']:
        label, mtype, sig = d[0] >> 4, d[0] & 3, d[1] & 0x3f
        if mtype != 0:
            return
        if sig == 1:   avdtp(l, cid, label, 2, 1, bytes([1 << 2, 0x08, 2 << 2, 0x08]))   # two sinks
        elif sig == 2:
            if d[2] >> 2 == 1: avdtp(l, cid, label, 2, 2, bytes([1, 0, 7, 8, 0, 2, 0x80, 1, 0x8c, 0x83, 0xe8, 0]))   # AAC only
            else:              avdtp(l, cid, label, 2, 2, bytes([1, 0, 7, 6, 0, 0, 0xff, 0xff, 2, 53]))
        elif sig == 3:
            check('sound format set to 44.1 kHz joint stereo SBC, second sink', d[2] >> 2 == 2 and d[6:14] == bytes([7, 6, 0, 0, 0x21, 0x15, 2, 53]), d.hex())
            avdtp(l, cid, label, 2, 3)
        elif sig == 7: counts['start'] += 1; avdtp(l, cid, label, 2, 7)
        elif sig == 9: counts['suspend'] += 1; avdtp(l, cid, label, 2, 9)
        else: avdtp(l, cid, label, 2, sig)
    elif psm == 0x19:
        assert d[0] == 0x80 and d[1] == 0x60
        frames, body = d[12], d[13:]
        size = len(body) // frames
        for i in range(frames):
            media.append(body[i * size:(i + 1) * size])
    elif psm == 0x11:
        if d == b'\x70':
            counts['keycalls'] += 1
    elif psm == 0x17:
        if d[0] & 2 and d[3] == 0x09:
            counts['buttons_rsp'] += 1
        elif not d[0] & 2 and len(d) == 14 and d[6:10] == bytes([0x00, 0x19, 0x58, 0x50]):
            volumes.append(d[13])
            l.send(ch['remote'], bytes([d[0] | 2]) + d[1:3] + bytes([0x09]) + d[4:])
        elif not d[0] & 2 and len(d) == 18 and d[9] == 0x31 and d[13] == 0x0d:   # tell me when the volume is changed here
            watching[:] = [l, ch, d[0] >> 4]
    elif psm == 0x03 and l.addr == BUDS:
        buds_rfcomm(l, ch, d)
    elif psm == 0x03:
        headset(l, ch, d)
    elif psm == 0x1001:   # the AirPods' own channel
        pods['got'].append(d)
        if d[:6] == bytes([0, 0, 4, 0, 1, 0]):
            pods['chan'] = ch['remote']
            l.send(ch['remote'], bytes([1, 0, 4, 0, 0, 0, 1, 0, 0, 0]))
    elif psm == 0x01 and l.addr == BUDS and d[0] == 0x06:
        long = b'\x1c\x00\x00\xfd\x2d' in d
        buds['sdp'].append('long' if long else 'short' if b'\x19\xfd\x2d' in d else 'other')
        attrs = bytes([0x35, 0x0c, 0x35, 3, 0x19, 0x01, 0x00, 0x35, 5, 0x19, 0x00, 0x03, 0x08, 28]) if long else b''
        rec = bytes([0x35, len(attrs) + 5, 0x35, len(attrs) + 3, 0x09, 0x00, 0x04]) + attrs if attrs else bytes([0x35, 0])
        body = struct.pack('>H', len(rec)) + rec + b'\0'
        l.send(ch['remote'], struct.pack('>BHH', 7, d[1] << 8 | d[2], len(body)) + body)
    elif psm == 0x01:
        if d[0] == 0x06 and b'\x19\x11\x1e' in d:      # which channel is your hands-free on: 3
            attrs = bytes([0x35, 17, 0x35, 15, 0x09, 0x00, 0x04, 0x35, 0x0c, 0x35, 3, 0x19, 0x01, 0x00, 0x35, 5, 0x19, 0x00, 0x03, 0x08, 3])
            attrs = bytes([0x35, len(attrs) - 2]) + attrs[2:]
            body = struct.pack('>H', len(attrs)) + attrs + b'\0'
            l.send(ch['remote'], struct.pack('>BHH', 7, 1, len(body)) + body)
        else:
            sdp_answers.append(d)

pods = {'got': [], 'chan': None}
buds = {'on_air': False, 'sdp': [], 'got': [], 'closed': 0, 'answer': None}
BUDS_ASK, BUDS_WANT = bytes.fromhex('385c2aecb03bfb32af3c54ec18db5c02'), bytes.fromhex('99a16782b8e05df000099bc2cb3417bf')   # captured
def buds_frame(flags, op, payload): return bytes([0xfe, 0xdc, 0xba, flags, op]) + struct.pack('>H', len(payload)) + payload + b'\xef'
def buds_rfcomm(l, ch, d):
    dlci, control, n = d[0] >> 2, d[1], d[2] >> 1
    if d[-1] != rfc_fcs(d[:2] if control & 0xef == 0xef else d[:3]): check('buds: RFCOMM checksum', False, d.hex())
    data = d[3 + (control == 0xff):][:n]
    def out(*a): l.send(ch['remote'], rfc_frame(*a))
    if control == 0x3f: out(dlci, 0x73)
    elif control == 0x53: buds['closed'] += 1
    elif dlci == 0 and data[:1] == b'\x83': out(0, 0xef, bytes([0x81, data[1], data[2], 0xe0]) + data[4:9] + bytes([7]))
    elif dlci == 0 and data[:1] == b'\xe3': out(0, 0xef, bytes([0xe1]) + data[1:])
    elif dlci == 56 and data[:3] == b'\xfe\xdc\xba':
        flags, op, body = data[3], data[4], data[7:-1]
        buds['got'].append((flags, op, body))
        if op == 0x50 and flags & 0x80:
            out(56, 0xef, buds_frame(0x01, 0x50, bytes([0, body[0], 1]) + bytes(16)))
            out(56, 0xef, buds_frame(0xc1, 0x50, bytes([9, 1]) + BUDS_ASK))       # they want to know us too
        elif op == 0x50: buds['answer'] = body
        elif op == 0x51: out(56, 0xef, buds_frame(0x01, 0x51, bytes([0, body[0]])))
        elif op == 0x02:
            f = buds_frame(0x00, 0x02, bytes([0, body[0], 2, 2, 50, 4, 7, 0xe4, 0xe4, 0x32]))
            out(56, 0xef, f[:5]); out(56, 0xef, f[5:])                            # in two pieces
commands = []
unreachable = []
slow = []
def connect_complete(addr, handle):
    Link(addr, handle)
    event(0x03, bytes([0]) + struct.pack('<H', handle) + raw(addr) + b'\x01\x00')

BUDS = 'B0:00:00:00:00:05'
HANDLES = {SPK: 0x21, KBD: 0x22, NEW: 0x23, BUDS: 0x24}
KEY_BUDS = bytes(range(60, 76))
keys_for = {SPK: KEY_SPK, KBD: KEY_KBD, NEW: KEY_NEW, BUDS: KEY_BUDS}
def addr_of(b): return ':'.join('%02X' % x for x in b[::-1])

fm_log = []   # what kbt tells the chip to advertise
refuse = []   # one entry: the chip refuses the next address
def on_command(op, p):
    if op in (0x2005, 0x2006, 0x2008, 0x200a, 0x200c, 0x200d): fm_log.append((op, bytes(p)))
    if op == 0x2005 and refuse: refuse.pop(); commands.append(op); complete(op, b'\x0c'); return
    if le_command(op, p): commands.append(op); return
    if op == 0x0428:     # open the voice link: agreed
        commands.append(op); status(op)
        h = struct.unpack('<H', p[:2])[0]
        event(0x2c, bytes([0]) + struct.pack('<H', 0x80) + raw(links[h].addr) + bytes([2, 12, 4]) + struct.pack('<HH', 60, 60) + bytes([2]))
        rf['sco'] = 0x80
        return
    if op == 0x0406 and struct.unpack('<H', p[:2])[0] == 0x80:
        commands.append(op); status(op); event(0x05, bytes([0]) + struct.pack('<H', 0x80) + bytes([0x16])); return
    commands.append(op)
    if op == 0x1005:
        complete(op, b'\0' + struct.pack('<HBHH', 310, 0, 4, 0))   # small packets, few credits: forces splitting
    elif op == 0x0405:
        status(op); a = addr_of(p[:6])
        if a == SPK and slow: slow.append(lambda h=bytes(p[:6]): event(0x03, b'\x04\0\0' + h + b'\x01\0'))
        elif a == SPK and unreachable: event(0x03, b'\x04\0\0' + p[:6] + b'\x01\0'); pairing_log.append(('timeout',))
        else: connect_complete(a, HANDLES[a])
    elif op == 0x0411:
        status(op); l = links[struct.unpack('<H', p)[0]]
        event(0x17, raw(l.addr))
    elif op in (0x040b, 0x040c):
        complete(op); a = addr_of(p[:6]); l = by_addr[a]
        if op == 0x040b:
            check('link key for %s is the stored one' % a[:2], p[6:22] == keys_for[a])
            event(0x06, b'\0' + struct.pack('<H', l.handle))
        else:
            check('no key offered while pairing anew', a in (NEW, BUDS))
            event(0x31, raw(a))
    elif op == 0x042b:
        complete(op); pairing_log.append(('iocap', p[6], p[8]))
        event(0x3b, raw(addr_of(p[:6])) + struct.pack('<I', 4321))
        pairing_log.append(('passkey_at', time.time()))
    elif op == 0x0413:
        status(op); h = struct.unpack('<H', p[:2])[0]
        event(0x08, b'\0' + struct.pack('<HB', h, 1))
    elif op == 0x0401 and buds['on_air']:
        status(op)
        event(0x02, b'\x01' + raw(BUDS) + b'\x01\0\0' + bytes([0x04, 0x04, 0x24]) + b'\0\0')
        event(0x01, b'\0')
    elif op == 0x0401:
        status(op)
        event(0x02, b'\x01' + raw(NEW) + b'\x01\0\0' + bytes([0x40, 0x05, 0x00]) + b'\0\0')
        event(0x22, b'\x01' + raw('DD:00:00:00:00:04') + b'\x01\0' + bytes([0x0c, 0x02, 0x5a]) + b'\0\0\xc0')   # a phone: not shown
        eir = bytes([7, 0x09]) + b'Sofort'
        event(0x2f, b'\x01' + raw('EE:00:00:00:00:05') + b'\x01\0' + bytes([0x14, 0x04, 0x24]) + b'\0\0\xc0' + eir.ljust(240, b'\0'))
        event(0x02, b'\x01' + raw('FF:00:00:00:00:06') + b'\x01\0\0' + bytes([0x80, 0x25, 0x00]) + b'\0\0')   # a mouse
        event(0x02, b'\x01' + raw('FF:00:00:00:00:07') + b'\x01\0\0' + bytes([0x08, 0x25, 0x00]) + b'\0\0')   # a game controller
        event(0x01, b'\0')
    elif op == 0x0419:
        status(op); event(0x07, b'\0' + p[:6] + ('REDMI Buds 8 Lite' if addr_of(p[:6]) == BUDS else 'Testtastatur \u00fc').encode().ljust(248, b'\0'))
    elif op == 0x0406:
        status(op); h = struct.unpack('<H', p[:2])[0]
        event(0x05, b'\0' + struct.pack('<H', h) + b'\x16'); links.pop(h, None)
    elif op == 0x0409:
        status(op); a = addr_of(p[:6]); pairing_log.append(('accept', a, p[6])); connect_complete(a, HANDLES[a])
    else:
        complete(op)

rx = b''
def pump(seconds, until=None):
    global rx
    end = time.time() + seconds
    while time.time() < end:
        for job in [j for j in later if time.time() >= j[0]]:
            later.remove(job); job[1]()
        if until and until():
            return True
        r, _, _ = select.select([c], [], [], 0.02)
        if not r:
            continue
        data = c.recv(8192)
        if not data:
            return False
        rx += data
        while rx:
            if rx[0] == 1:
                if len(rx) < 4 or len(rx) < 4 + rx[3]: break
                op = struct.unpack('<H', rx[1:3])[0]; p = rx[4:4 + rx[3]]; rx = rx[4 + len(p):]
                on_command(op, p)
            elif rx[0] == 2:
                if len(rx) < 5: break
                hf, n = struct.unpack('<HH', rx[1:5])
                if len(rx) < 5 + n: break
                part = rx[5:5 + n]; rx = rx[5 + n:]
                if n > 310: check('packet within the chip limit', False, str(n))
                l = links.get(hf & 0xfff)
                if l and getattr(l, 'le', False) and (hf >> 12) & 3 != 0 and (hf >> 12) & 3 != 1:
                    le['flushable'] = le.get('flushable', 0) + 1; continue   # a real chip holds these back on an LE link
                if not (chip['hold'] and hf & 0xfff == 0x31): event(0x13, b'\x01' + struct.pack('<HH', hf & 0xfff, 1))
                if not l: continue
                if (hf >> 12) & 3 != 1: l.buf, l.need = b'', struct.unpack('<H', part[:2])[0] + 4
                l.buf += part
                if len(l.buf) >= l.need:
                    on_frame(l, struct.unpack('<H', l.buf[2:4])[0], l.buf[4:])
            else:
                check('only commands and data from kbt', False, rx[:8].hex()); rx = b''
    return until() if until else True

def state(): 
    try: return open('d/state', 'rb').read().decode('latin-1')
    except OSError: return ''
def ctl(line):
    with open('d/ctl', 'w') as f: f.write(line + '\n')
def key_reports():
    try: data = open('uhid.bin', 'rb').read()
    except OSError: return []
    out, size = [], 4380
    for i in range(0, len(data), size):
        e = data[i:i + size]
        if struct.unpack('<I', e[:4])[0] == 12:      # UHID_INPUT2
            out.append(e[6:14])
    return out

# 1. the keyboard is called at the start
pump(8, lambda: 'p|%s|classic|Apple Wireless Keyboard|1' % KBD in state())
check('keyboard connected at start, with its name', 'p|%s|classic|Apple Wireless Keyboard|1' % KBD in state(), repr(state()))
check('chip set up with the paired address', 0xfc1a in commands and 0x0c56 in commands)
k = by_addr.get(KBD)
report = bytes([0xa1, 0x01, 0x02, 0x00, 0x04, 0, 0, 0, 0, 0])   # shift + a
k.send(k.chans[k.by_psm(0x13)]['remote'], report)
pump(3, lambda: len(key_reports()) >= 1)
check('key report reaches the kernel', key_reports()[-1:] == [report[2:]])
create = open('uhid.bin', 'rb').read()[:4380]
check('an Apple keyboard is told to the system as one', struct.unpack('<I', create[4 + 128 + 64 + 64 + 4:][:4])[0] == 0x05ac)
check('imported pairings kept, file private', os.stat('d/keys').st_mode & 0o777 == 0o600 and open('d/keys').read().count('\n') == 2)

# 1b. a mouse's and a Switch controller's buttons arrive as page keys, once per press, and are let go at once
def pages(*reports):
    before = len(key_reports())
    for r in reports: k.send(k.chans[k.by_psm(0x13)]['remote'], bytes(r))
    pump(1)
    return [x[2] for x in key_reports()[before:]]
check('mouse: left click turns on, right click back', pages([0xa1, 2, 1, 0, 0], [0xa1, 2, 1, 3, 0], [0xa1, 2, 0, 0, 0], [0xa1, 2, 2, 0, 0], [0xa1, 2, 0, 0, 0]) == [0x4e, 0, 0x4b, 0])
check('mouse: moving alone does nothing', pages([0xa1, 2, 0, 5, 9]) == [])
pad = lambda b1=0, b2=0, hat=8: [0xa1, 0x3f, b1, b2, hat] + [0, 0x80] * 4
check('mouse: every notch of the wheel is a page, down on, up back', pages([0xa1, 2, 0, 0, 0, 0xff], [0xa1, 2, 0, 0, 0, 0xff], [0xa1, 2, 0, 0, 0, 1], [0xa1, 2, 0, 0, 0, 0]) == [0x4e, 0, 0x4e, 0, 0x4b, 0])
check('controller: A turns on, X back, once per press', pages(pad(2), pad(2), pad(), pad(8), pad()) == [0x4e, 0, 0x4b, 0])
check('controller: d-pad and shoulder buttons', pages(pad(hat=2), pad(), pad(hat=6), pad(), pad(b2=0x80), pad()) == [0x4e, 0, 0x4b, 0, 0x4e, 0])

# 2. sound: the speaker is called when something is written; keys keep coming
import math
pcm = b''.join(struct.pack('<hh', int(8000 * math.sin(2 * math.pi * 440 * i / 44100)), int(6000 * math.sin(2 * math.pi * 1000 * i / 44100))) for i in range(44100 * 3))
fifo = os.open('fifo', os.O_WRONLY | os.O_NONBLOCK)
sent, began, keys_sent = 0, time.time(), 1
while sent < len(pcm) and time.time() - began < 20:
    try:
        sent += os.write(fifo, pcm[sent:sent + 4096])
    except BlockingIOError:
        pass
    pump(0.01)
    if keys_sent < 1 + (time.time() - began) * 4:
        k.send(k.chans[k.by_psm(0x13)]['remote'], report, pieces=2); keys_sent += 1
pump(1.5)
log_text = open('kbt.log').read()
check('stream started', counts['start'] >= 1 and 'audio up' in log_text)
check('keys arrive while sound plays', len(key_reports()) >= keys_sent - 1 and len(key_reports()) > 5, '%d of %d' % (len(key_reports()), keys_sent))
frames = len(media)
check('about three seconds of sound frames sent', 1000 <= frames <= 1650, str(frames))
check('frames are SBC, 119 bytes', all(f[0] == 0x9c and f[1] == 0xbd and f[2] == 53 and len(f) == 119 for f in media))
open('got.sbc', 'wb').write(b''.join(media))
open('sent.raw', 'wb').write(pcm)

# 3. quiet: the stream pauses, the link stays
pump(6, lambda: counts['suspend'] >= 1)
check('stream paused when quiet', counts['suspend'] == 1 and ('a|%s|classic|Test AirPods|1' % SPK) in state())

# 3b. the speaker's own volume is set, on a channel kbt opens when the speaker does not
open('gain', 'w').write('10\n')
sent, began = 0, time.time()
while sent < 44100 * 4 and time.time() - began < 8:
    try:
        sent += os.write(fifo, pcm[sent:sent + 4096])
    except BlockingIOError:
        pass
    pump(0.01)
pump(1)
check("the speaker's volume is set", volumes[:1] == [127] and volumes[-1:] == [12], str(volumes))
# a volume asked for on a screen is applied at once, before audio.sh has written the gain file
def asked(path, text, want):
    open(path, 'w').write(text)
    t = time.time()
    while time.time() - t < 1.0 and volumes[-1:] != [want]:
        os.write(fifo, pcm[:17640]); pump(0.05)
    return volumes[-1:] == [want]
check('volume asked by an app: applied at once', asked('buttons', 'volume 40\n', 50), str(volumes))
check('volume asked by the dock: applied at once', asked('volume.want', '80\n', 101), str(volumes))
check('and kept in the gain file', open('gain').read().strip() == '80', open('gain').read())
for f in ('buttons', 'volume.want'): os.remove(f)
open('gain', 'w').write('10\n'); os.write(fifo, pcm[:17640]); pump(0.5)
check('and its answer noted', 'speaker: takes the volume' in open('kbt.log').read())
# turned up on the speaker itself: the screens get it, and it is not sent back
def turned(value):
    l, ch, label = watching
    del watching[:]
    l.send(ch['remote'], bytes([label << 4 | 2, 0x11, 0x0e, 0x0d, 0x48, 0, 0, 0x19, 0x58, 0x31, 0, 0, 2, 0x0d, value]))
    pump(1, lambda: watching)
check('asked to hear about volume changes', bool(watching))
before = list(volumes)
if watching: turned(64)
check('a volume changed on the speaker is taken up', os.path.exists('volume.want') and open('volume.want').read().strip() == '50' and open('gain').read().strip() == '50')
check('and asked for the next change, without sending it back', bool(watching) and volumes == before, str(volumes[len(before):]))
if os.path.exists('volume.want'): os.remove('volume.want')
# a speaker without that sends volume keys
l, ch = watching[0], watching[1]
open('volume', 'w').write('60\n')
l.send(ch['remote'], bytes([0x70, 0x11, 0x0e, 0x00, 0x48, 0x7c, 0x41, 0x00]))
pump(1, lambda: os.path.exists('volume.want'))
check('a volume-up key on the speaker', os.path.exists('volume.want') and open('volume.want').read().strip() == '70')
for f in ('volume.want', 'volume'):
    if os.path.exists(f): os.remove(f)
open('gain', 'w').write('10\n'); os.write(fifo, pcm[:17640]); pump(0.5)

# the battery: asked for over hands-free a few seconds after connecting, no call and no voice link; a silent headset is asked again
pump(45, lambda: ('bat|%s|' % SPK) in state())
check('a headset that stayed silent the first time was asked again', rf['mute'] == 0 and ('bat|%s|' % SPK) in state(), repr(state()))
check('a headset that waits for credits gets them', rf['wait_credits'] == 'got', str(rf['wait_credits']))
check('the speaker tells its battery without a call', ('bat|%s|' % SPK) in state() and '+XAPL=iPhone,2' in rf['sent'] and '+CIEV: 2,1' not in rf['sent'], repr(state()) + str(rf['sent']))
pump(1)
check('and no call is shown for it', not os.path.exists('d/call'))
# 3c. a call over the same link: nothing disconnected, the keyboard still types
ctl_before = 'a|%s|classic|Test AirPods|1' % SPK
for n in ('mic', 'spk'): os.mkfifo(n)
mic = os.open('mic', os.O_RDONLY | os.O_NONBLOCK)
spk = os.open('spk', os.O_RDWR | os.O_NONBLOCK)
ctl('call %s/mic %s/spk' % (work, work))
sco_srv.settimeout(5)
voice, _ = sco_srv.accept()
def call_state():
    try: return open('d/call').read().strip()
    except OSError: return ''
pump(6, lambda: call_state() == 'up' or call_state().startswith('failed'))
check('call: hands-free link and voice up', call_state() == 'up', call_state() + ' ' + str(rf['sent']))
check('call: the headset was told a call is on', '+CIEV: 2,1' in rf['sent'] and '+BRSF: 0' in rf['sent'], str(rf['sent']))
os.write(fifo, pcm[:44100 * 2])    # a tone while the call runs
os.write(spk, struct.pack('<h', 9000) * 1600)
voice.setblocking(False)
heard = b''
got_mic = b''
for i in range(60):
    voice.send(b'\x55' * 48)
    pump(0.02)
    try: heard += voice.recv(4096)
    except BlockingIOError: pass
    try: got_mic += os.read(mic, 4096)
    except BlockingIOError: pass
check('call: voice flows both ways', len(heard) >= 2000 and len(got_mic) >= 2000, '%d out, %d in' % (len(heard), len(got_mic)))
check('call: something audible is sent', len(set(heard)) > 4)
n_keys = len(key_reports())
k.send(k.chans[k.by_psm(0x13)]['remote'], report)
pump(2, lambda: len(key_reports()) > n_keys)
check('call: the keyboard still types', len(key_reports()) > n_keys)
check('call: the speaker stays connected', ctl_before in state(), repr(state()))
ctl('hangup')
pump(3, lambda: call_state() == 'off')
check('call: hung up, links closed', call_state() == 'off' and rf['closed'] >= 1, '%s %d' % (call_state(), rf['closed']))
voice.close()

# 3d. voice input: files instead of pipes (record), then talking with a program (each thing said becomes a file)
def voice_link():
    v, _ = sco_srv.accept()
    pump(6, lambda: call_state() == 'up' or call_state().startswith('failed'))
    v.setblocking(False)
    return v
def speak(v, blocks, byte):
    out = b''
    for i in range(blocks):
        v.send((byte * 480)[:480])
        pump(0.004)
        try: out += v.recv(65536)
        except BlockingIOError: pass
    return out
open('beep', 'wb').write(struct.pack('<h', 12000) * 4000)
rf['sent'].clear()
ctl('call %s/rec.raw %s/beep' % (work, work))
voice = voice_link()
out = speak(voice, 30, b'\x55')
ctl('hangup'); pump(3, lambda: call_state() == 'off')
check('record: the microphone lands in a file, the beep is played', os.path.getsize('rec.raw') > 8000 and len(set(out)) > 4, '%d %d' % (os.path.getsize('rec.raw'), len(set(out))))
voice.close()
rf['sent'].clear(); rf['at'] = b''
os.mkfifo('say')
ctl('call /dev/null %s/say %s/heard' % (work, work))
voice = voice_link()
speak(voice, 40, b'\x55')      # over the first 1.5 s: not listened to
speak(voice, 40, b'\xff' * 4 + b'\0' * 4)   # loud: 1 kHz
speak(voice, 40, b'\x55')      # quiet for 2 s: that was one thing said
pump(3, lambda: os.path.exists('heard'))
check('talk: what was said appears as a file', os.path.exists('heard') and 4000 < os.path.getsize('heard') < 70000, str(os.path.getsize('heard')) if os.path.exists('heard') else 'none')
ctl('hangup'); pump(3, lambda: call_state() == 'off')
voice.close()

# 4. the speaker's buttons and what it may look up
s = by_addr[SPK]
av = s.open_channel(0x17); sdp = s.open_channel(0x01)
pump(3, lambda: s.chans[av]['done'] >= 2 and s.chans[sdp]['done'] >= 2)
s.send(s.chans[av]['remote'], bytes([0x00, 0x11, 0x0e, 0x00, 0x48, 0x7c, 0x4b, 0x00]))
pattern = bytes([0x35, 3, 0x19, 0x11, 0x0a])
body = pattern + b'\xff\xff' + bytes([0x35, 5, 0x0a, 0, 0, 0xff, 0xff]) + b'\0'
s.send(s.chans[sdp]['remote'], struct.pack('>BHH', 6, 1, len(body)) + body)
pump(2, lambda: counts['buttons_rsp'] and sdp_answers)
check('button press written', os.path.exists('buttons') and open('buttons').read() == 'next\n')
a = sdp_answers[0] if sdp_answers else b''
check('service answer lists the A2DP source', len(a) > 7 and a[0] == 7 and b'\x19\x11\x0a' in a, a.hex())
# a headset may first read that we are the phone's side of hands-free
body = bytes([0x35, 3, 0x19, 0x11, 0x1f, 0xff, 0xff, 0x35, 5, 0x0a, 0, 0, 0xff, 0xff, 0])
s.send(s.chans[sdp]['remote'], struct.pack('>BHH', 6, 2, len(body)) + body)
pump(2, lambda: len(sdp_answers) > 1)
a = sdp_answers[1] if len(sdp_answers) > 1 else b''
rec = a[7:7 + (a[5] << 8 | a[6])] if len(a) > 7 else b''
check('the hands-free gateway record is there', len(rec) > 4 and rec[:2] == bytes([0x35, len(rec) - 2]) and rec[2:4] == bytes([0x35, len(rec) - 4])
      and b'\x19\x11\x1f' in rec and b'\x19\x00\x03\x08' in rec and b'\x19\x11\x0a' not in rec, a.hex())

# 5. a stranger is turned away
event(0x04, raw('EE:00:00:00:00:05') + bytes([0x40, 0x05, 0x00]) + b'\x01')
pump(1)
check('unknown device rejected', 0x040a in commands)

# 6. search and pair a new keyboard with a passkey
ctl('scan')
pump(4, lambda: ('f|%s|classic|Testtastatur' % NEW) in state())
check('search counts what it cannot pair', 'other|1\n' in state(), repr(state()))
check('search finds the keyboard, not the phone', ('f|%s|classic|Testtastatur \xfc' % NEW) in state() and 'DD:00' not in state(), repr(state()))
check('and lists a mouse and a game controller', 'f|FF:00:00:00:00:06|classic|' in state() and 'f|FF:00:00:00:00:07|classic|' in state(), repr(state()))
check('a name in the search answer is there without asking for it', 'f|EE:00:00:00:00:05|classic|Sofort|a' in state(), repr(state()))
ctl('pair ' + NEW)
seen_pin = []
def paired():
    if 'pin|004321' in state(): seen_pin.append(1)
    n = by_addr.get(NEW)
    if pairing_log and n and not seen_pin and 'pin|004321' in state(): seen_pin.append(1)
    return bool(seen_pin)
pump(4, paired)
check('passkey shown', bool(seen_pin), repr(state()))
check('asked for a pairing that protects the keys', ('iocap', 1, 5) in pairing_log)
n = by_addr[NEW]
event(0x36, b'\0' + raw(NEW)); event(0x18, raw(NEW) + KEY_NEW + b'\x05'); event(0x06, b'\0' + struct.pack('<H', n.handle))
pump(4, lambda: 'msg|Paired' in state())
check('paired and stored', 'msg|Paired' in state() and NEW in open('d/keys', encoding='latin-1').read(), repr(state()))

# 6b. the keyboard goes to sleep and calls again by itself; it opens the channels before the link is encrypted
h = HANDLES[KBD]
event(0x05, b'\0' + struct.pack('<H', h) + b'\x13'); links.pop(h, None)
pump(1, lambda: ('p|%s|classic|Apple Wireless Keyboard|0' % KBD) in state())
check('keyboard asleep is shown as not connected', ('p|%s|classic|Apple Wireless Keyboard|0' % KBD) in state(), repr(state()))
before = len(key_reports())
event(0x04, raw(KBD) + bytes([0x40, 0x05, 0x00]) + b'\x01')
pump(2, lambda: KBD in by_addr and by_addr[KBD].handle in links)
k = by_addr[KBD]
ctrl = k.open_channel(0x11); intr = k.open_channel(0x13)
pump(4, lambda: k.chans[ctrl]['done'] >= 2 and k.chans[intr]['done'] >= 2)
check('keyboard taken back, as central', ('accept', KBD, 0) in pairing_log and k.chans[ctrl]['done'] >= 2 and k.chans[intr]['done'] >= 2)
k.send(k.chans[intr]['remote'], report)
pump(3, lambda: len(key_reports()) > before)
check('and types again', len(key_reports()) > before and key_reports()[-1] == report[2:])

# 6c. the speaker is away: the keyboard goes on, and whoever plays something is not left hanging
h = HANDLES[SPK]
unreachable.append(1)
event(0x05, b'\0' + struct.pack('<H', h) + b'\x08'); links.pop(h, None)
pump(1)
sent, began = 0, time.time()
while sent < 44100 * 4 and time.time() - began < 8:
    try: sent += os.write(fifo, pcm[sent:sent + 4096])
    except BlockingIOError: pass
    pump(0.01)
check('speaker away: playing does not block', sent >= 44100 * 4 and ('timeout',) in pairing_log, '%d bytes in %.1f s' % (sent, time.time() - began))
before = len(key_reports())
k.send(k.chans[intr]['remote'], report)
pump(3, lambda: len(key_reports()) > before)
check('speaker away: the keyboard still types', len(key_reports()) > before)

# 6d. the media keys: told to the Audio app, not passed on as keys
open('volume', 'w').write('60\n')
if os.path.exists('buttons'): os.remove('buttons')
def tap(usage):
    k.send(k.chans[intr]['remote'], bytes([0xa1, 0x01, 0, 0, usage, 0, 0, 0, 0, 0])); pump(0.3)
    k.send(k.chans[intr]['remote'], bytes([0xa1, 0x01, 0, 0, 0, 0, 0, 0, 0, 0])); pump(0.3)
for u in (0x40, 0x41, 0x42): tap(u)
check('media keys reach the Audio app', open('buttons').read().split() == ['prev', 'toggle', 'next'])
check('and are not typed', all(not any(0x40 <= x <= 0x45 for x in r[2:]) for r in key_reports()))
tap(0x45); tap(0x45)
check('volume keys, two steps louder', open('volume.want').read().strip() == '80')
tap(0x43)
check('mute', open('volume.want').read().strip() == '0')

# 6e. connect and disconnect from the Bluetooth page
unreachable.append(1)
slow.append(1)
ctl('connect ' + SPK)
seen = []
pump(2)
seen.append(state())
for f in slow[1:]: f()   # only now the radio gives up
pump(4, lambda: ('a|%s|classic|Test AirPods|3' % SPK) in state())
del slow[:]
check('a speaker that is away: connecting, then not reachable', any('Test AirPods|2' in x for x in seen) and ('a|%s|classic|Test AirPods|3' % SPK) in state(), repr(state()))
unreachable.clear()
ctl('connect ' + SPK)
pump(5, lambda: ('a|%s|classic|Test AirPods|1' % SPK) in state())
check('speaker connects when asked', ('a|%s|classic|Test AirPods|1' % SPK) in state(), repr(state()))

# 6e2. it is an AirPod: its own channel is opened and spoken to
pump(4, lambda: len(pods['got']) >= 3)
check('AirPods: greeted, then asked for notifications', pods['got'][:3] == [bytes([0, 0, 4, 0, 1, 0, 2] + [0] * 9), bytes([4, 0, 4, 0, 0x4d, 0, 0xd7] + [0] * 7), bytes([4, 0, 4, 0, 0x0f, 0] + [0xff] * 5)], repr(pods['got']))
def told(*b):
    s_ = by_addr[SPK]
    s_.send(pods['chan'], bytes([4, 0, 4, 0] + list(b))); pump(0.4)
def ap(): return next((x for x in state().split('\n') if x.startswith('ap|')), '')
def buttons():
    try: return open('buttons').read().split()
    except OSError: return []
def playing(what):
    open('now', 'w').write('state: %s\ntitle: x\n' % what)
told(4, 0, 3, 4, 1, 100, 2, 1, 2, 1, 90, 1, 1, 8, 1, 55, 2, 1)
told(9, 0, 0x0d, 2, 0, 0, 0); told(9, 0, 0x28, 2, 0, 0, 0)
playing('play')
if os.path.exists('buttons'): os.remove('buttons')
told(6, 0, 0, 0)
check('AirPods: battery, mode, awareness and ears are shown', ap() == 'ap|%s|100|0|90|1|55|0|2|0|0|0|1' % SPK, ap())
told(6, 0, 1, 0)
check('AirPods: a bud taken out pauses the music', buttons() == ['pause'], repr(buttons()))
playing('pause'); told(6, 0, 1, 1); told(6, 0, 0, 0)
check('AirPods: both back in resumes it', buttons() == ['pause', 'resume'], repr(buttons()))
playing('play'); told(6, 0, 1, 0); playing('stop'); told(6, 0, 0, 0)
check('AirPods: stopped meanwhile stays stopped', buttons() == ['pause', 'resume', 'pause'], repr(buttons()))
told(6, 0, 0, 0); os.remove('buttons')
told(6, 0, 0, 3); playing('play'); told(6, 0, 1, 3); playing('pause'); told(6, 0, 0, 3)
check('AirPods: a single bud pauses and resumes too', buttons()[-2:] == ['pause', 'resume'], repr(buttons()))
del pods['got'][:]
ctl('aap anc 3'); pump(0.5); ctl('aap aware 1'); pump(0.5); ctl('aap anc 9'); ctl('aap anc 0'); pump(0.5)
check('AirPods: mode and awareness are set, nonsense is not sent', pods['got'] == [bytes([4, 0, 4, 0, 9, 0, 0x0d, 3, 0, 0, 0]), bytes([4, 0, 4, 0, 9, 0, 0x28, 1, 0, 0, 0])], repr(pods['got']))
ctl('aap auto 0'); pump(0.4); os.remove('buttons'); playing('play'); told(6, 0, 1, 0)
check('AirPods: auto-pause can be switched off', buttons() == [] and ap().endswith('|0'), ap() + repr(buttons()))
told(6, 0, 0, 0); ctl('aap auto 1'); pump(0.3)
told(4, 0, 1, 4, 1, 40, 4, 1)
check('AirPods: a part that is away is unknown', ap().split('|')[2:4] == ['-1', '-1'], ap())
ctl('disconnect ' + SPK)
pump(3, lambda: ('a|%s|classic|Test AirPods|0' % SPK) in state())
check('and disconnects', ('a|%s|classic|Test AirPods|0' % SPK) in state(), repr(state()))
pump(1)
check('AirPods: nothing is shown once they are gone', not ap(), ap())

# 6f. Bluetooth LE: what is on the air (a MeshCore node, a beacon)
le_cmds = []
ctl('lescan')
pump(1)
def adv(addr, name, rssi, nus=False, company=None):
    d = bytes([2, 1, 6]) + bytes([len(name) + 1, 9]) + name.encode()
    if nus: d += bytes([17, 7]) + bytes.fromhex('9ecadc240ee5a9e093f3a3b50100406e')
    if company: d += bytes([3, 0xff]) + struct.pack('<H', company)
    event(0x3e, bytes([2, 1]) + bytes([0]) + bytes([1]) + raw(addr) + bytes([len(d)]) + d + bytes([rssi & 255]))
adv('DD:00:00:00:00:04', 'MeshCore-T-Echo', -67, nus=True)
adv('DD:00:00:00:00:05', 'Beacon', -90, company=0x004c)
pump(1, lambda: 'MeshCore-T-Echo' in state())
st = state()
check('LE: a node is listed with name, signal and the UART service', 'l|DD:00:00:00:00:04|-67|MeshCore-T-Echo|0|1|' in st, repr(st))
check('LE: a beacon with its maker', 'l|DD:00:00:00:00:05|-90|Beacon|76|0|' in st, repr(st))
check('LE: scanning is shown', 'le|1' in st)
ctl('lestop'); pump(1)
check('LE: stops', 'le|0' in state(), repr(state()))


# 6g. a node over Bluetooth LE: pair with the number it shows, find the serial service, carry frames both ways
import socket as _s
def le_line():
    for ln in state().split('\n'):
        if ln.startswith('lec|'): return ln
    return ''
ctl('leconnect %s 1' % NODE)
pump(5, lambda: le_line().startswith('lec|pin|'))
check('LE: connects and asks for the number', le_line().startswith('lec|pin|' + NODE), le_line())
ctl('lepass 111111')
pump(5, lambda: le_line().startswith('lec|failed'))
check('LE: a wrong number is refused', 'Wrong number' in le_line() and le['fail'] == 1, le_line())
pump(2)
le['bonded'] = False
ctl('leconnect %s 1' % NODE)
pump(5, lambda: le_line().startswith('lec|pin|'))
ctl('lepass %d' % PIN)
pump(8, lambda: le_line().startswith('lec|ready'))
check('LE: with the right number it is ready', le_line().startswith('lec|ready|' + NODE), le_line())
check('LE: encrypted with the short term key, then notifications switched on', ('enc', 'stk', True) in le['cmds'] and le.get('cccd') == b'\x01\x00', repr(le['cmds']))
keyfile = open('d/lekeys').read() if os.path.exists('d/lekeys') else ''
check('LE: the key is kept, in a file only we can read', NODE in keyfile and oct(os.stat('d/lekeys').st_mode & 0o777) == '0o600' if keyfile else False)
bs = _s.socket(_s.AF_UNIX); bs.connect('d/mesh.sock'); bs.settimeout(3)
frame = bytes([1, 2, 3, 4, 5]) + bytes(range(60))
bs.sendall(b'<' + struct.pack('<H', len(frame)) + frame)
pump(2, lambda: le['writes'])
check('LE: a frame from the app reaches the node as one write', le['writes'] == [frame], repr(le['writes'])[:80])
lk = links[0x31]
note = bytes([0x88]) + bytes(range(150))
lk.send(4, bytes([0x1b]) + struct.pack('<H', 0x14) + note)
pump(1)
got = b''
try:
    while len(got) < 3 + len(note): got += bs.recv(400)
except Exception as e: pass
check('LE: a frame from the node comes back framed', got == b'>' + struct.pack('<H', len(note)) + note, got[:8].hex())
bs.close()
ctl('ledisconnect'); pump(2)
log_le = open('kbt.log').read()
check('LE: nothing went out with the flushable flag', le.get('flushable', 0) == 0, str(le.get('flushable')))
check('LE: no key or number in the log', str(PIN) not in log_le and le['ltk'].hex() not in log_le and le['stk'].hex() not in log_le)
# again: with the kept key, no number
ctl('leconnect %s 1' % NODE)
pump(8, lambda: le_line().startswith('lec|ready'))
check('LE: the next time it needs no number', le_line().startswith('lec|ready|') and ('enc', 'bonded', True) in le['cmds'], le_line() + repr(le['cmds']))
ctl('ledisconnect'); pump(2)

# 6b. find my: off until switched on; the key and the advertisement are those of an independent calculation
import hashlib
P224 = 2**224 - 2**96 + 1
ORDER = 0xffffffffffffffffffffffffffff16a2e0b8f03e13dd29455c5c2a3d
G = (0xb70e0cbd6bb4bf7f321390b94a03c1d356c21122343280d6115c1d21, 0xbd376388b5f723fb4c22dfe6cd4375a05a07476444d5819985007e34)
def padd(a, b):
    if a is None: return b
    if b is None: return a
    if a[0] == b[0] and (a[1] + b[1]) % P224 == 0: return None
    l = (3 * a[0] * a[0] - 3) * pow(2 * a[1], -1, P224) % P224 if a == b else (b[1] - a[1]) * pow(b[0] - a[0], -1, P224) % P224
    x = (l * l - a[0] - b[0]) % P224
    return (x, (l * (a[0] - x) - a[1]) % P224)
def pmul(k, pt):
    r = None
    for bit in bin(k)[2:]:
        r = padd(r, r)
        if bit == '1': r = padd(r, pt)
    return r
def kdf(key, label, n):
    return b''.join(hashlib.sha256(key + struct.pack('>I', i) + label).digest() for i in range(1, (n + 31) // 32 + 1))[:n]
def fm_ref(master, skn, idx):
    for _ in range(idx): skn = kdf(skn, b'update', 32)
    at = kdf(skn, b'diversify', 72)
    u, v = (int.from_bytes(at[i:i + 36], 'big') % (ORDER - 1) + 1 for i in (0, 36))
    return pmul((u * int.from_bytes(master, 'big') + v) % ORDER, G)[0].to_bytes(28, 'big')
def advertised(): return [p for op, p in fm_log if op == 0x2008]
def enabled(): return [p[0] for op, p in fm_log if op == 0x200a]
def fm_line(): return next((x for x in state().split('\n') if x.startswith('fm|')), '')

fm_log.clear()
ctl('findmy on'); pump(1)
check('find my: without a key nothing is sent', not advertised() and fm_line().startswith('fm|0|1|0|'), fm_line())
for n, idx in enumerate((0, 5, 700)):
    master, skn = os.urandom(28), os.urandom(32)
    open('d/findmy.seed', 'w').write('%d %s %s\n' % (time.time() - 900 * idx - 10, master.hex(), skn.hex()))
    fm_log.clear()
    ctl('findmy reload'); pump(20, lambda: enabled()[-1:] == [1])
    key = fm_ref(master, skn, idx)
    ops = [(op, p) for op, p in fm_log if op in (0x2005, 0x2006, 0x2008, 0x200a)]
    if ops and ops[0] == (0x200a, b'\0'): ops = ops[1:]
    check('find my: address, step %d' % idx, ops[:1] == [(0x2005, bytes([key[5], key[4], key[3], key[2], key[1], key[0] | 0xc0]))], repr(ops[:1]))
    data = advertised()[-1] if advertised() else b''
    check('find my: advertisement, step %d' % idx, data[:7] == bytes([31, 30, 0xff, 0x4c, 0, 0x12, 0x19]) and data[8:30] == key[6:] and data[30:] == bytes([key[0] >> 6, 0]), data.hex())
    check('find my: not connectable, then switched on', [op for op, p in ops] == [0x2005, 0x2006, 0x2008, 0x200a] and ops[1][1][4:6] == b'\x03\x01' and ops[3][1] == b'\x01', repr([hex(o) for o, p in ops]))
check('find my: says it is sending', fm_line().startswith('fm|1|1|1|'), fm_line())
fm_log.clear()
ctl('lescan'); pump(2)
seq = [(op, p[:1]) for op, p in fm_log if op in (0x200a, 0x200c)]
check('find my: paused before a scan', seq[:2] == [(0x200a, b'\0'), (0x200c, b'\x01')], repr(seq))
ctl('lestop'); pump(3, lambda: enabled()[-1:] == [1])
check('find my: back after the scan', enabled()[-1:] == [1], repr(enabled()))
ctl('findmy off'); pump(1)
fm_log.clear(); refuse.append(1)
ctl('findmy on'); pump(5)
tries = sum(op == 0x2005 for op, p in fm_log)
check('find my: a refusing chip is not asked again at once', tries == 1 and enabled()[-1:] == [0] and fm_line().startswith('fm|1|1|0|'), '%d %r %s' % (tries, enabled(), fm_line()))
ctl('findmy off'); pump(1)
check('find my: off', enabled()[-1:] == [0] and fm_line().startswith('fm|1|0|0|') and not os.path.exists('d/findmy.on'), fm_line())
check('find my: the key is not in the log or the state', skn.hex() not in open('kbt.log').read() + state() and master.hex() not in open('kbt.log').read() + state())

# 6h. Xiaomi buds: paired like any headphones, then asked for their battery on their own channel
buds['on_air'] = True
ctl('scan')
pump(4, lambda: ('f|%s|classic|REDMI Buds 8 Lite' % BUDS) in state())
ctl('pair ' + BUDS)
pump(2, lambda: BUDS in by_addr)
pump(1)
event(0x36, b'\0' + raw(BUDS)); event(0x18, raw(BUDS) + KEY_BUDS + b'\x05'); event(0x06, b'\0' + struct.pack('<H', HANDLES[BUDS]))
def xb(): return next((x for x in state().split('\n') if x.startswith('xb|')), '')
pump(14, lambda: xb() != '')
check('buds: the channel is looked up, the long name if the short finds nothing', buds['sdp'][:2] == ['short', 'long'], repr(buds['sdp']))
check('buds: their sign-in question is answered rightly', buds['answer'] == bytes([0, 9, 1]) + BUDS_WANT, repr(buds['answer']))
check('buds: only sign-in and the battery question are sent', sorted(set(op for f, op, b in buds['got'])) == [0x02, 0x50, 0x51], repr(buds['got']))
check('buds: battery of both buds and the case', xb() == 'xb|%s|100|1|100|1|50|0' % BUDS, xb())
pump(1)
check('buds: the channel is closed again', buds['closed'] == 2, str(buds['closed']))

# 6i. a Low Energy mouse: found by the search, paired, pages turned, asleep and back, giving way to the mesh
def line(a): return next((x for x in state().split('\n') if ('|%s|' % a) in x and x[:2] in ('p|', 'f|')), '')
def clicks(*reports, at=0x28):
    before = len(key_reports())
    for b, w in reports: links[0x32].send(4, b'\x1b' + struct.pack('<H', at) + struct.pack('<H', b) + b'\x05\x30\x00' + struct.pack('b', w))
    pump(1)
    return [x[2] for x in key_reports()[before:]]
commands.clear()
ctl('scan')
pump(20, lambda: 0x200c in commands)
event(0x3e, bytes([2, 1, 0, 1]) + raw(MOUSE) + bytes([21]) + bytes([2, 1, 6, 3, 3, 0x12, 0x18, 3, 0x19, 0xc2, 0x03, 9, 9]) + b'My Mouse' + bytes([200]))
pump(3, lambda: line(MOUSE) != '')
check('LE mouse: the search lists it', line(MOUSE) == 'f|%s|le|My Mouse|m' % MOUSE, repr(line(MOUSE)))
ctl('pair ' + MOUSE)
pump(12, lambda: line(MOUSE).endswith('|1'))
check('LE mouse: paired and connected', line(MOUSE) == 'p|%s|le|My Mouse|1' % MOUSE and 'msg|Paired' in state(), repr(state()))
check('LE mouse: just-works pairing, only its own report listened to', mouse['preq'][1:4] == bytes([3, 0, 1]) and mouse['subs'] == [0x29], repr((mouse['preq'].hex(), mouse['subs'])))
check('LE mouse: its battery', ('bat|%s|73' % MOUSE) in state(), repr(state()))
check('LE mouse: kept, as a mouse', any(' m My Mouse' in x for x in open('d/keys', encoding='latin-1').read().split('\n')))
check('LE mouse: left on, right back, once per press', clicks((1, 0), (1, 0), (0, 0), (2, 0), (0, 0)) == [0x4e, 0, 0x4b, 0])
check('LE mouse: the wheel, down on and up back', clicks((0, -1), (0, -1), (0, 1), (0, 0)) == [0x4e, 0, 0x4e, 0, 0x4b, 0])
check('LE mouse: moving and its other report do nothing', clicks((0, 0)) == [] and clicks((1, 0), at=0x24) == [])
# with Palm OS listening, the mouse goes there as it is (movement of 12 bits with its sign) and types nothing
screen = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
screen.bind('mouse.sock')
screen.setblocking(False)
def seen(*reports):
    before = len(key_reports())
    for b, xy, w in reports: links[0x32].send(4, b'\x1b' + struct.pack('<H', 0x28) + struct.pack('<H', b) + xy + struct.pack('b', w))
    pump(1)
    got = []
    while True:
        try: got.append(tuple(int(v) for v in screen.recv(100).split()))
        except BlockingIOError: return got, key_reports()[before:]
got, keys = seen((0, b'\x05\x30\x00', 0))
check('screen: movement arrives with both directions', got == [(5, 3, 0, 0)] and keys == [], repr((got, keys)))
got, keys = seen((0, b'\xfb\xdf\xff', 0), (1, b'\0\0\0', 0), (0, b'\0\0\0', 0), (0, b'\0\0\0', -1))
check('screen: signs kept, a quick click keeps both halves, the wheel', (got[0][:2], [g[2] for g in got[1:]], got[-1][3], keys) == ((-5, -3), [1, 0, 0], -1, []), repr((got, keys)))
got, keys = seen(*[(0, b'\x01\x10\x00', 0)] * 40)
check('screen: many movements are added up, none lost', (sum(g[0] for g in got), sum(g[1] for g in got), len(got) < 20) == (40, 40, True), repr(got))
screen.close()
os.unlink('mouse.sock')
check('LE mouse: nothing of it for the mesh', le_line() == '', le_line())
mouse['awake'] = False
event(0x05, b'\0' + struct.pack('<H', 0x32) + b'\x08'); links.pop(0x32)
pump(36)
check('LE mouse: asleep, a connect is left waiting at a low duty, and not given up', mouse['pending'] == (0x0800, 0x0030) and line(MOUSE).endswith('|0'), repr((mouse['pending'], line(MOUSE))))
commands.clear()
ctl('lescan'); pump(2)
check('LE mouse: a scan cancels the waiting connect', 0x200e in commands and 'le|1' in state())
ctl('lestop'); pump(4)
check('LE mouse: and it waits again afterwards', mouse['pending'] is not None)
mouse_wake()
pump(8, lambda: line(MOUSE).endswith('|1'))
check('LE mouse: moved, it is back with the stored key', line(MOUSE).endswith('|1') and mouse['enc'][-1] == ('bonded', True) and mouse['pairings'] == 1, repr((line(MOUSE), mouse['enc'])))
check('LE mouse: and turns pages again', clicks((1, 0), (0, 0)) == [0x4e, 0])
def both(): return le_line().startswith('lec|ready|') and line(MOUSE).endswith('|1')
ctl('leconnect %s 1' % NODE)
pump(8, both)
check('LE: the mesh and the mouse are connected at once', both() and 0x31 in links and 0x32 in links, repr((le_line(), line(MOUSE))))
check('LE: and the mouse still turns pages', clicks((1, 0), (0, 0)) == [0x4e, 0])
def mesh_frame(text):
    m = _s.socket(_s.AF_UNIX); m.connect('d/mesh.sock'); before = len(le['writes']); pump(0.3)
    m.sendall(b'<' + struct.pack('<H', len(text)) + text); pump(2, lambda: len(le['writes']) > before); m.close()
    return le['writes'][-1:] == [text]
check('LE: and frames still go to the node', mesh_frame(b'hello'))
for i in range(5):   # dropped and connected again: no send buffer is lost on the way
    ctl('ledisconnect'); pump(1); ctl('leconnect %s 1' % NODE); pump(8, both)
check('LE: after five drops of the node both still work', both() and mesh_frame(b'again') and clicks((2, 0), (0, 0)) == [0x4b, 0], repr((le_line(), line(MOUSE))))
ctl('ledisconnect'); pump(2)
check('LE: the node leaves, the mouse stays', line(MOUSE).endswith('|1') and 0x32 in links and clicks((1, 0), (0, 0)) == [0x4e, 0], repr((le_line(), line(MOUSE))))
# the mouse asleep, its connect pending, and then the mesh connects
mouse['awake'] = False
event(0x05, b'\0' + struct.pack('<H', 0x32) + b'\x08'); links.pop(0x32)
pump(8, lambda: mouse['pending'] is not None)
ctl('leconnect %s 1' % NODE)
pump(8, lambda: le_line().startswith('lec|ready|'))
pump(3, lambda: mouse['pending'] is not None)
check('LE: a waiting mouse makes way for the mesh and waits again', le_line().startswith('lec|ready|') and mouse['pending'] is not None and not two_pending, repr((le_line(), two_pending)))
mouse_wake()
pump(8, both)
check('LE: moved, the mouse joins the mesh', both() and clicks((1, 0), (0, 0)) == [0x4e, 0], repr((le_line(), line(MOUSE))))
ctl('ledisconnect'); pump(2)
ctl('leconnect %s 1' % NODE); pump(8, both)
chip['hold'] = 1   # the chip never says these were sent: hanging up has to give the buffers back
for i in range(3): mesh_frame(b'held%d' % i)
ctl('ledisconnect'); pump(2); chip['hold'] = 0
ctl('leconnect %s 1' % NODE); pump(8, both)
check('LE: buffers of a hung up link come back', mesh_frame(b'after') and clicks((1, 0), (0, 0)) == [0x4e, 0])
ctl('ledisconnect'); pump(2)
chip['fail'] = 1
ctl('leconnect %s 1' % NODE); pump(8, lambda: le_line().startswith('lec|failed|') or le_line().startswith('lec|ready|'))
pump(5, both)
check('LE: an error without an address is heard, and the mouse makes way for one more try', le_line().startswith('lec|ready|'), repr(le_line()))
ctl('ledisconnect'); pump(2); pump(30, lambda: line(MOUSE).endswith('|1') or mouse['pending'] is not None)
mouse_wake(); pump(25, lambda: line(MOUSE).endswith('|1'))
chip['limit'] = 1
ctl('leconnect %s 1' % NODE); pump(10, lambda: le_line().startswith('lec|ready|'))
check('LE: a chip with room for one only gives the node the link', le_line().startswith('lec|ready|') and 0x32 not in links, repr((le_line(), line(MOUSE))))
chip['limit'] = 0
ctl('ledisconnect'); pump(2); pump(30, lambda: mouse['pending'] is not None)
mouse_wake(); pump(10, lambda: line(MOUSE).endswith('|1'))
check('LE: and afterwards the mouse comes back', line(MOUSE).endswith('|1'), repr(line(MOUSE)))
ctl('disconnect ' + MOUSE)
pump(4)
check('LE mouse: disconnected by hand, it is not looked for', mouse['pending'] is None and line(MOUSE).endswith('|0'), repr(line(MOUSE)))
ctl('connect ' + MOUSE)
pump(8, lambda: line(MOUSE).endswith('|1'))
check('LE mouse: Connect brings it back', line(MOUSE).endswith('|1'))
ctl('remove ' + MOUSE)
pump(3)
check('LE mouse: removed with its key', not line(MOUSE).startswith('p|') and MOUSE not in open('d/keys', encoding='latin-1').read() and MOUSE not in open('d/lekeys').read())

# 7. removed, and a clean stop
ctl('remove ' + NEW)
pump(1)
check('removed', NEW not in open('d/keys', encoding='latin-1').read())
proc.terminate()
pump(2)
try: rc = proc.wait(5)
except subprocess.TimeoutExpired: proc.kill(); rc = -9
check('stops cleanly', rc == 0, str(rc))
log_text = open('kbt.log').read()
check('no key material in the log', KEY_KBD.hex() not in log_text and KEY_SPK.hex() not in log_text)
print('%d of %d passed' % (sum(results), len(results)))
sys.exit(0 if all(results) else 1)
