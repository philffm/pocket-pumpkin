#!/usr/bin/env python3
"""Tests raopsend against a pretend speaker on this computer.   python3 test.py ./raopsend"""
import os, socket, struct, subprocess, sys, threading, time

def speaker(got):
    t = socket.socket(); t.bind(('127.0.0.1', 0)); t.listen(1)
    data, ctrl, timing = (socket.socket(socket.AF_INET, socket.SOCK_DGRAM) for _ in range(3))
    for s in (data, ctrl, timing): s.bind(('127.0.0.1', 0)); s.settimeout(0.2)
    def udp(sock, key):
        while not got.get('done'):
            try: got.setdefault(key, []).append((time.time(), sock.recv(4096)))
            except socket.timeout: pass
    for a in ((data, 'data'), (ctrl, 'ctrl')): threading.Thread(target=udp, args=a, daemon=True).start()
    def rtsp():
        c, _ = t.accept(); buf = b''
        while True:
            d = c.recv(4096)
            if not d: break
            buf += d
            while b'\r\n\r\n' in buf:
                head, rest = buf.split(b'\r\n\r\n', 1)
                lines = head.decode().split('\r\n')
                h = dict(l.split(': ', 1) for l in lines[1:])
                n = int(h.get('Content-Length', 0))
                if len(rest) < n: break
                body, buf = rest[:n].decode(), rest[n:]
                method = lines[0].split()[0]
                got.setdefault('rtsp', []).append((method, h, body))
                extra = ''
                if method == 'SETUP':
                    ports = dict(x.split('=') for x in h['Transport'].split(';') if '=' in x)
                    got['client'] = (int(ports['control_port']), int(ports['timing_port']))
                    extra = 'Transport: RTP/AVP/UDP;unicast;server_port=%d;control_port=%d;timing_port=%d\r\nSession: 1\r\n' % (
                        data.getsockname()[1], ctrl.getsockname()[1], timing.getsockname()[1])
                c.sendall(('RTSP/1.0 200 OK\r\nCSeq: %s\r\n%s\r\n' % (h['CSeq'], extra)).encode())
                if method == 'RECORD':   # ask for the time, as speakers do
                    def ask():   # beside the requests: the sender reads the answer to the next one first
                        timing.settimeout(3)
                        timing.sendto(bytes([0x80, 0xd2, 0, 7]) + bytes(20) + b'ORIGIN!!', ('127.0.0.1', got['client'][1]))
                        try: got['time'] = timing.recv(64)
                        except socket.timeout: pass
                    threading.Thread(target=ask, daemon=True).start()
    threading.Thread(target=rtsp, daemon=True).start()
    return t.getsockname()[1], ctrl

def decode(frame):
    bits = int.from_bytes(frame, 'big'); total = len(frame) * 8
    def take(at, n): return (bits >> (total - at - n)) & ((1 << n) - 1)
    assert take(0, 3) == 1 and take(22, 1) == 1, 'not an uncompressed stereo frame'
    return [struct.unpack('>h', take(23 + 16 * i, 16).to_bytes(2, 'big'))[0] for i in range(704)]

fails = 0
def check(name, ok):
    global fails; fails += not ok; print('ok  ' if ok else 'FAIL', name)

prog = sys.argv[1]; got = {}; port, ctrl = speaker(got)
vol = os.path.join(os.environ.get('TMPDIR', '/tmp'), 'raop-test-vol'); open(vol, 'w').write('50\n')
sound = b''.join(struct.pack('<hh', i % 3000, -(i % 3000)) for i in range(44100))
p = subprocess.Popen([prog, '-f', vol, '127.0.0.1', str(port)], stdin=subprocess.PIPE)
t0 = time.time(); p.stdin.write(sound); p.stdin.close()
time.sleep(0.5); open(vol, 'w').write('0\n'); time.sleep(0.8)
ctrl.sendto(struct.pack('>BBHHH', 0x80, 0xd5, 1, struct.unpack('>H', got['data'][3][1][2:4])[0], 2), ('127.0.0.1', got['client'][0]))
p.wait(timeout=20); took = time.time() - t0; time.sleep(0.3); got['done'] = True
methods = [m for m, _, _ in got['rtsp']]
check('the requests in order', methods[:4] == ['ANNOUNCE', 'SETUP', 'RECORD', 'SET_PARAMETER'] and methods[-1] == 'TEARDOWN')
vols = [b.strip() for m, _, b in got['rtsp'] if m == 'SET_PARAMETER']
check('volume from the file, and its change to mute', vols == ['volume: -15.000000', 'volume: -144.000000'])
check('answers the time request', got.get('time', b'')[1:2] == b'\xd3' and got['time'][8:16] == b'ORIGIN!!')
pk = [d for _, d in got['data']]
seqs = [struct.unpack('>H', d[2:4])[0] for d in pk]
check('packets in a row, the first marked', all((b - a) & 0xffff == 1 for a, b in zip(seqs, seqs[1:])) and pk[0][1] == 0xe0 and pk[1][1] == 0x60)
heard = []
for d in pk: heard += decode(d[12:])
want = list(struct.unpack('<%dh' % (len(sound) // 2), sound))
check('the sound arrives sample for sample', heard[:len(want) - 4] == want[:len(want) - 4])
check('at real time, with the 2 s the speaker is behind (%.1f s)' % took, 2.8 < took < 5)
sync = [d for _, d in got['ctrl'] if d[1] == 0xd4]
check('time marks', len(sync) >= 3 and struct.unpack('>I', sync[0][16:20])[0] - struct.unpack('>I', sync[0][4:8])[0] == 88200)
check('sends lost packets again', len([d for _, d in got['ctrl'] if d[1] == 0xd6]) == 2)
os.remove(vol)
print('ALL RIGHT' if not fails else '%d FAILED' % fails); sys.exit(bool(fails))
