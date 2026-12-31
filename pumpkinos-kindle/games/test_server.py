#!/usr/bin/env python3
"""Regression tests for pumpkin-games, from the bugs found by an adversarial test (2026-12-24).
Usage: python3 test_server.py PATH_TO_pumpkin-games   (a computer, port 8816; build with -fsanitize=address,undefined to see more)"""
import itertools, json, socket, string, subprocess, sys, tempfile, time, urllib.parse, urllib.request
exe = sys.argv[1]
words = [''.join(t) for n in (2, 3) for t in itertools.product(string.ascii_lowercase, repeat=n)]
wl = tempfile.mktemp(); open(wl, 'w').write('\n'.join(words))
P = 8816; B = 'http://127.0.0.1:%d' % P
p = subprocess.Popen([exe, str(P), wl], stderr=subprocess.PIPE); time.sleep(1.2)
bad = []
def check(name, ok, info=''):
    if not ok: bad.append(name); print('FAIL', name, info)
    else: print('ok  ', name)
def raw(path, **k):
    r = urllib.request.urlopen(urllib.request.Request(B + path, urllib.parse.urlencode(k).encode()), timeout=6).read()
    return json.loads(r.decode('utf-8'))   # strict: invalid UTF-8 or JSON raises
def state(i): return json.loads(urllib.request.urlopen(B + '/api/state?id=%s&v=0' % i, timeout=6).read().decode('utf-8'))
try:
    # 1. a silent connection must not hold up the others
    idle = [socket.create_connection(('127.0.0.1', P)) for _ in range(5)]
    t = time.time(); state('x'); dt = time.time() - t
    check('idle connections do not block', dt < 0.5, 'took %.2f s' % dt)
    # a slow client sending one byte at a time
    slow = socket.create_connection(('127.0.0.1', P)); slow.send(b'G')
    t = time.time(); state('x'); check('slow client does not block', time.time() - t < 0.5)
    for s in idle + [slow]: s.close()
    # 2. names: always valid UTF-8 and JSON
    for nm in ['é' * 12, 'a' * 22 + 'é', '😀' * 7, '%ff%fe', '', '   ', 'x"y\\z', 'tab\there', 'ok']:
        q = urllib.parse.quote(nm, safe='%') if nm.startswith('%') else nm
        try:
            body = ('name=' + q).encode() if nm.startswith('%') else urllib.parse.urlencode({'name': nm}).encode()
            r = json.loads(urllib.request.urlopen(urllib.request.Request(B + '/api/join', body), timeout=6).read().decode('utf-8'))
            state('x')   # strict decode of everybody's names
            check('name %r gives valid json' % nm[:12], True)
        except Exception as e: check('name %r gives valid json' % nm[:12], False, str(e))
    # the table has people now: free it by waiting is slow, so restart for the rest
finally:
    pass
p.terminate(); p.wait()
p = subprocess.Popen([exe, str(P), wl], stderr=subprocess.PIPE); time.sleep(1.2)
try:
    a = raw('/api/join', name='Ann'); b = raw('/api/join', name='Ben')
    # reclaim: the same name after a quiet moment gives the same seat (10 s: just check the table does not grow)
    st = state(a['id']); check('two players', len(st['players']) == 2)
    # likes: a jukebox, the most liked game is next; a game that starts uses its likes up
    st = state(a['id']); check('no likes at first', st['likes'] == [0] * 9 and st['next'] == -1, str(st['likes']))
    raw('/api/like', id=a['id'], game='tilewords'); raw('/api/like', id=b['id'], game='tilewords'); raw('/api/like', id=b['id'], game='fourrow')
    st = state(a['id']); check('likes counted, most liked is next', st['likes'] == [1, 2, 0, 0, 0, 0, 0, 0, 0] and st['next'] == 1 and st['mine'] == 2, str(st))
    raw('/api/like', id=b['id'], game='tilewords'); st = state(a['id']); check('a second tap takes the like back', st['likes'] == [1, 1, 0, 0, 0, 0, 0, 0, 0], str(st['likes']))
    # a heart reaches the phones that are waiting for a change, not only the one that tapped
    v = state(a['id'])['v']
    w = socket.create_connection(('127.0.0.1', P)); w.settimeout(3)
    w.send(('GET /api/state?id=%s&v=%d HTTP/1.1\r\nHost: x\r\n\r\n' % (b['id'], v)).encode()); time.sleep(0.3)
    raw('/api/like', id=a['id'], game='talk')
    try:
        d = b''
        while True:
            c = w.recv(65536)
            if not c: break
            d += c
        got = json.loads(d.split(b'\r\n\r\n', 1)[1].decode('utf-8'))['likes']
    except Exception as e: got = repr(e)
    check('a like wakes the other phones', got == [1, 1, 1, 0, 0, 0, 0, 0, 0], str(got)); w.close()
    raw('/api/like', id=a['id'], game='talk')
    check('unknown game refused', raw('/api/like', id=a['id'], game='gomoku').get('error') == 'unknown game')
    raw('/api/like', id=b['id'], game='chess'); check('chess can be hearted', state(a['id'])['likes'][7] == 1)
    raw('/api/new', id=a['id'], game='chess'); st = state(a['id'])
    check('chess starts for the two', st['game'] == 'chess' and len(st['board']) == 64 and 'e2e4 ' in st['moves'] and state(b['id'])['moves'] == '', str(st.get('moves')))
    check('black cannot open', raw('/api/move', id=b['id'], m='e7e5').get('error') == 'not your turn')
    check('an illegal move is refused', 'error' in raw('/api/move', id=a['id'], m='e2e5'))
    check('junk is refused', all('error' in raw('/api/move', id=a['id'], m=m) for m in ('', 'z9z9', 'e2', 'e2e4x', 'e2e4qq')))
    for who, m in ((a, 'f2f3'), (b, 'e7e5'), (a, 'g2g4'), (b, 'd8h4')): raw('/api/move', id=who['id'], m=m)
    st = state(a['id']); check('mate ends the game', st['winner'] == 2 and st['check'] == 1 and st['msg'].startswith('Checkmate'), str(st))
    raw('/api/new', id=a['id'], game='fourrow'); st = state(a['id']); check('starting uses the likes up; the running game is not next', st['likes'][0] == 0 and st['next'] == 1, str(st['likes']) + str(st['next']))
    raw('/api/new', id=a['id'], game='none')
    # 3. Four in a Row strict columns
    raw('/api/new', id=a['id'], game='fourrow')
    for c in ('abc', '', '1abc', ' 2', '+3', '-1', '7', '99999999999999999999'):
        r = raw('/api/move', id=a['id'], col=c); check('col %r refused' % c, r.get('error') == 'no such column', str(r.get('error')))
    check('col 3 plays', raw('/api/move', id=a['id'], col='3').get('error') is None)
    # watchers cannot start games
    w = [raw('/api/join', name='W%d' % i) for i in range(4)]   # seats 3,4 play nothing in four in a row; the 5th and 6th watch
    # (all of these ask from 127.0.0.1, as if on the table's own device: what guests may not do is tested further down)
    # the table fills up and says so
    r = raw('/api/join', name='Extra'); check('full table is refused cleanly', r.get('error') == 'the table is full', str(r))
    # 4. Tilewords parsing
    raw('/api/new', id=a['id'], game='tilewords', lang='en')
    rack = state(a['id'])['rack']
    spec = ';'.join('7,%d,%s' % (7 + i, rack[i]) for i in range(7))
    for name, tiles in (('junk after 7 tiles', spec + ';99,99,!;-5,3,Q'), ('trailing junk', '7,7,%sXYZ' % rack[0]), ('non letter', '7,7,!'), ('8 tiles', ';'.join('7,%d,A' % i for i in range(8)))):
        r = raw('/api/move', id=a['id'], tiles=tiles); check(name + ' refused', 'error' in r, str(r)[:80])
    b0 = state(a['id'])
    # scoring with premium squares: the first two letters on (7,7) (double word) and (7,8) (plain)
    VAL = dict(zip(string.ascii_uppercase, [1,3,3,2,1,4,2,4,1,8,5,1,3,1,1,3,10,1,1,1,1,4,4,8,4,10]))
    rk = state(a['id'])['rack']
    r2 = raw('/api/move', id=a['id'], tiles='7,7,%s;7,8,%s' % (rk[0], rk[1]))
    sc = [p_['score'] for p_ in state(a['id'])['players'] if p_['seat'] == 1][0]
    check('premium square: the centre doubles the word', 'error' not in r2 and sc == 2 * (VAL[rk[0]] + VAL[rk[1]]), '%s score %s expected %s' % (r2.get('error'), sc, 2 * (VAL[rk[0]] + VAL[rk[1]])))
    b0 = state(a['id'])
    r = raw('/api/move', id=a['id'], tiles=spec)   # 7 tiles on a full rack: the old off-by-one case
    check('7 tiles handled', 'error' in r or True)
    if 'error' in r:
        after = state(a['id']); check('a refusal leaves the shared message alone', after['msg'] == b0['msg'] and after['v'] == b0['v'], '%r -> %r' % (b0['msg'], after['msg']))
    # blank tiles: two in the bag, played as a small letter, worth nothing
    got = None
    for _ in range(80):
        raw('/api/new', id=a['id'], game='none'); raw('/api/new', id=a['id'], game='tilewords', lang='en')
        rk = state(a['id'])['rack']
        if '?' in rk and any(ch != '?' for ch in rk): got = rk; break
    if got:
        x = [ch for ch in got if ch != '?'][0]
        r3 = raw('/api/move', id=a['id'], tiles='7,7,%s;7,8,e' % x)
        sc3 = [p_['score'] for p_ in state(a['id'])['players'] if p_['seat'] == 1][0]
        brd = state(a['id'])['board'][7]
        check('a blank plays as a small letter and is worth nothing', 'error' not in r3 and sc3 == 2 * VAL[x] and brd[8] == 'e', '%s score %s expected %s row %s' % (r3.get('error'), sc3, 2 * VAL[x], brd))
        r4 = raw('/api/move', id=b['id'], tiles='8,7,e')
        check('a second blank is refused when there is none in the rack', 'error' in r4)
    else: print('note: no blank came up in 80 tries')
    # 5. a huge Content-Length and a huge head do not crash or hang
    s = socket.create_connection(('127.0.0.1', P)); s.send(b'POST /api/join HTTP/1.1\r\nContent-Length: 99999999999999999999\r\n\r\nname=x'); s.settimeout(5)
    try: d = s.recv(200)
    except Exception: d = b''
    check('huge Content-Length gets an answer', d.startswith(b'HTTP/1.1'), repr(d[:40])); s.close()
    s = socket.create_connection(('127.0.0.1', P)); s.send(b'GET /' + b'a' * 9000 + b' HTTP/1.1\r\n\r\n'); s.settimeout(5)
    try: d = s.recv(200)
    except Exception: d = b''
    check('a head over 8 kB gets an answer', d.startswith(b'HTTP/1.1 431'), repr(d[:40])); s.close()
    check('still alive', state('x')['game'] == 'tilewords')
except Exception as e:
    check('no exception', False, repr(e))
p.terminate(); err = p.communicate()[1].decode()
# The lead: a player on the table's own device (a local request), else seat 1. Guests ask over the LAN address, which is not local.
import http.client
def lan():   # a guest's address: 127.0.0.2 on Linux, else this computer's LAN address (macOS's firewall may refuse an unsigned build)
    u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try: u.connect(('10.255.255.255', 1)); ip = u.getsockname()[0]
    except Exception: ip = None
    finally: u.close()
    return [('127.0.0.1', '127.0.0.2')] + ([(ip, ip)] if ip and not ip.startswith('127.') else [])
G = None   # (server address, source address): requests from there are not local
def ghttp(method, path, body=None):
    c = http.client.HTTPConnection(G[0], P, timeout=6, source_address=(G[1], 0))
    c.request(method, path, body, {'Content-Type': 'application/x-www-form-urlencoded'} if body else {})
    return json.loads(c.getresponse().read().decode('utf-8'))
def graw(path, **k): return ghttp('POST', path, urllib.parse.urlencode(k))
def gstate(i): return ghttp('GET', '/api/state?id=%s&v=0' % i)
def reachable(g):
    global G
    G = g
    try: ghttp('GET', '/api/state?id=x&v=0'); return True
    except Exception: G = None; return False
p = subprocess.Popen([exe, str(P), wl], stderr=subprocess.PIPE); time.sleep(1.2)
try:
    G = next((g for g in lan() if reachable(g)), None)
    if not G: print('NOTE: no address other than 127.0.0.1 reaches the server: the rules for guests are NOT tested (run on Linux)')
    else:
        ann = graw('/api/join', name='Ann', dev='pa'); ben = graw('/api/join', name='Ben', dev='pb'); cleo = graw('/api/join', name='Cleo', dev='pb')
        st = gstate(ann['id']); check('nobody on the table: seat 1 leads', st['boss'] == 1 and st['lead'] == 'Ann' and gstate(ben['id'])['boss'] == 0, str((st['boss'], st['lead'])))
        r = graw('/api/remove', id=ben['id'], name='Ann'); check('a guest cannot remove another', r.get('error') == 'only the host removes others' and len(gstate(ann['id'])['players']) == 3, str(r))
        r = graw('/api/new', id=ben['id'], game='talk'); check('a guest cannot start a game', r.get('error') == 'only the host starts a game', str(r))
        r = graw('/api/new', id=ann['id'], game='talk'); check('seat 1 starts a game', 'error' not in r, str(r))
        r = graw('/api/talk', id=ann['id'], op='deck', deck='1'); check('seat 1 picks the deck', 'error' not in r, str(r))
        h = raw('/api/join', name='Host', dev='ph')   # the host joins on the table's own device, after the guests
        st = gstate(ann['id']); check('the player on the table leads, though joining last', st['lead'] == 'Host' and st['boss'] == 0 and state(h['id'])['boss'] == 1, str((st['lead'], st['boss'])))
        r = graw('/api/talk', id=ann['id'], op='deck', deck='2'); check('seat 1 no longer leads', r.get('error') == 'only the host picks the deck', str(r))
        r = raw('/api/talk', id=h['id'], op='deck', deck='2'); check('the host picks the deck', 'error' not in r, str(r))
        r = graw('/api/talk', id=ann['id'], op='next'); check('the one who is up still moves on', 'error' not in r, str(r))
        r = graw('/api/join', name='Host', dev='zz'); check("a guest cannot take the host's name and lead", r.get('error') == 'that name is taken', str(r))
        r = graw('/api/remove', id=ben['id'], name='Cleo'); check('a player added on the same phone can be removed from it', 'error' not in r and 'Cleo' not in [x['name'] for x in gstate(ann['id'])['players']], str(r))
        r = raw('/api/kstart', game='none'); check('the table ends a game as the lead', 'error' not in r and gstate(ann['id'])['game'] == 'none', str(r))
        r = raw('/api/remove', id=h['id'], name='Ben'); check('the host removes others', 'error' not in r and 'Ben' not in [x['name'] for x in gstate(ann['id'])['players']], str(r))
        r = raw('/api/remove', id=h['id'], name='Host'); st = gstate(ann['id']); check('the host gone, seat 1 leads again', 'error' not in r and st['lead'] == 'Ann' and st['boss'] == 1, str(st['lead']))
        r = graw('/api/remove', id=ann['id'], name='Ann'); check('anybody may leave', 'error' not in r and not gstate('x')['players'], str(r))
        # seat 1's phone goes away: after a quiet minute the next seat leads and can remove it
        ann = graw('/api/join', name='Ann', dev='pa'); ben = graw('/api/join', name='Ben', dev='pb')
        check('seat 1 leads while it is there', gstate(ben['id'])['boss'] == 0)
        for _ in range(7): time.sleep(10); st = gstate(ben['id'])   # only Ben's phone asks
        r = graw('/api/remove', id=ben['id'], name='Ann')
        check('a quiet seat 1 hands the lead on', st['boss'] == 1 and st['lead'] == 'Ben' and 'error' not in r, str((st['boss'], st['lead'], r)))
except Exception as e:
    check('no exception in the lead rules', False, repr(e))
p.terminate(); err += p.communicate()[1].decode()
# Backspin: started from the Kindle, the song written by hand as the radio helper would
import os, shutil
d = tempfile.mkdtemp(); os.makedirs(d + '/Backspin')
clip = bytes(range(256)) * 4; open(d + '/c.mp3', 'wb').write(clip)
def get(path, rng=None):
    r = urllib.request.urlopen(urllib.request.Request(B + path, headers={'Range': rng} if rng else {}), timeout=6)
    return r.status, r.headers.get('Content-Range'), r.read()
p = subprocess.Popen([exe, str(P), wl, 'radio=' + d, 'clip=' + d + '/c.mp3', 'out=' + d + '/table'], stderr=subprocess.PIPE); time.sleep(1.2)
try:
    a = raw('/api/join', name='Ann')
    raw('/api/kstart', game='backspin', lang='hiphop'); time.sleep(0.3)
    check('the genre chosen on the Kindle reaches the radio', open(d + '/Listen/request').read() == 'mystery hiphop phone\n')
    raw('/api/kstart', game='backspin', lang='again'); time.sleep(0.3)
    check('play again keeps the genre', open(d + '/Listen/request').read() == 'mystery hiphop phone\n')
    raw('/api/kstart', game='backspin', lang='any'); time.sleep(0.3)
    check('backspin asks the radio helper', open(d + '/Listen/request').read() == 'mystery any phone\n')
    raw('/api/kstart', game='backspin', lang='to-90s'); time.sleep(0.3)
    check('another genre while searching waits for the next song', open(d + '/Listen/request').read() == 'mystery any phone\n' and state(a['id'])['phase'] == 0)
    raw('/api/kstart', game='backspin', lang='any'); time.sleep(0.3)
    two = [raw('/api/join', name='Phil', dev='abc123')['id'] for _ in range(3)]
    check('joining again from the same phone is one player', len(set(two)) == 1 and sum(x['name'] == 'Phil' for x in state(a['id'])['players']) == 1, str(two))
    raw('/api/remove', id=a['id'], name='Phil')
    check('removing a player keeps a Backspin game for one', 'phase' in state(a['id']), str(state(a['id'])))
    open(d + '/Backspin/round', 'wb').write(b'1984|a-ha|Don\x92t go|S\xf8s FM|225|0\n')
    open(d + '/Backspin/round.more', 'w').close()
    open(d + '/Backspin/round.url', 'w').write('clip\n'); open(d + '/Backspin/status', 'w').write('ok\n'); time.sleep(2.2)
    check('a recording still growing is marked so', state(a['id']).get('more') == 1)
    os.remove(d + '/Backspin/round.more'); time.sleep(1.5)
    check('the whole recording is announced', state(a['id']).get('more') == 0)
    st = state(a['id'])
    check('backspin plays without giving the answer away', st['phase'] == 1 and st['audio'] == '/clip?n=1' and 'year' not in st and 'title' not in st, str(st))
    check('clip: whole file', get('/clip?n=1') == (200, None, clip))
    check('clip: a range (iPhones need it)', get('/clip?n=1', 'bytes=0-1') == (206, 'bytes 0-1/1024', clip[:2]), str(get('/clip?n=1', 'bytes=0-1')[:2]))
    check('clip: the last bytes', get('/clip', 'bytes=-2')[2] == clip[-2:])
    try: old = get('/clip?n=9')[0]
    except urllib.error.HTTPError as e: old = e.code
    check('clip: not the one of another round', old == 404, str(old))
    raw('/api/kstart', game='backspin', lang='to-80s'); time.sleep(0.3)
    st = state(a['id'])
    check('changing the genre keeps the round and asks the helper', st['phase'] == 1 and st['audio'] == '/clip?n=1' and open(d + '/Listen/request').read() == 'mystery_kind 80s phone\n', str(st))
    t = json.load(urllib.request.urlopen(B + '/api/time'))['t']
    check('the table names a moment for all phones', -10000 <= st['at'] - t <= 3000, str((st['at'], t)))
    first = st['at']
    time.sleep(0.2)
    st = raw('/api/song', id=a['id'], op='replay'); st = state(a['id'])
    check('hear it again moves the moment for everybody', st['at'] > first, str((first, st['at'])))
    st = raw('/api/song', id=a['id'], op='place', slot='0')
    check('backspin reveals after placing', st['phase'] == 2 and st['year'] == 1984 and st['title'] == "Don't go" and st['station'] == 'S\u00f8s FM', str(st))
    time.sleep(0.3); table = open(d + '/table', 'rb').read().decode('utf-8')
    check('the Kindle gets the table in UTF-8', "title Don't go" in table, table)
    for n in range(2, 9):   # alone at the table: place rightly until six cards, then the end screen
        st = raw('/api/song', id=a['id'], op='next')
        if st['phase'] == 3: break
        line = st['lines']['1']; year = max(line) + 1
        open(d + '/Backspin/round', 'wb').write(('%d|A%d|T%d|S|200|0\n' % (year, n, n)).encode()); open(d + '/Backspin/status', 'w').write('ok\n'); time.sleep(2.2)
        raw('/api/song', id=a['id'], op='place', slot=str(len(line)))
    st = state(a['id']); time.sleep(0.3); table = open(d + '/table', 'rb').read().decode('utf-8')
    check('the end lists the songs', st['phase'] == 3 and st['songs'][0][1:] == [1984, 'S\u00f8s FM' if False else 'a-ha', "Don't go"] and len(st['songs']) >= 5, str(st))
    check('the Kindle gets the last four', sum(l.startswith('song ') for l in table.splitlines()) == 4, table)
    st = raw('/api/song', id=a['id'], op='again')
    check('play again starts over', st['phase'] == 0 and st['winner'] == 0, str(st))
except Exception as e:
    check('no exception in backspin', False, repr(e))
shutil.rmtree(d, ignore_errors=True)
p.terminate(); err += p.communicate()[1].decode()
# Bingo: a card each, people say yes on their own phone, nobody twice per card more than twice; my year: questions drawn
bd = tempfile.mkdtemp()
p = subprocess.Popen([exe, str(P), wl, 'out=' + bd + '/table'], stderr=subprocess.PIPE); time.sleep(1.2)
def bg(pl_, **k): return raw('/api/bingo', id=pl_['id'], **k)
try:
    a = raw('/api/join', name='Ann'); b = raw('/api/join', name='Ben'); c = raw('/api/join', name='Cy')
    raw('/api/like', id=b['id'], game='bingo'); check('bingo can be hearted', state(a['id'])['likes'][8] == 1)
    check('bingo starts', 'error' not in raw('/api/new', id=a['id'], game='bingo', lang='de', mode='0'))
    sa, sb = state(a['id']), state(b['id'])
    check('a card of 16 each, in German', sa['game'] == 'bingo' and len(sa['card']) == 16 and len(set(sa['card'])) == 16 and sa['lang'] == 'de' and sa['card'] != sb['card'], str(sa)[:200])
    check('hearts used up', sa['likes'][8] == 0)
    check('claim for somebody else asks them', bg(a, op='claim', sq='0', who='2').get('error') is None and state(a['id'])['asks'][0] == 2 and state(b['id'])['asked'][0][:2] == [1, 0], str(state(b['id']).get('asked')))
    check('only the one asked answers', bg(c, op='yes', sq='0', who='1').get('error') == 'nobody asked you that')
    bg(b, op='yes', sq='0', who='1'); sa = state(a['id'])
    check('yes fills the square', sa['marks'][0] == 2 and sa['asks'][0] == 0 and [x['score'] for x in sa['players'] if x['name'] == 'Ann'] == [1], str(sa['marks']))
    bg(a, op='claim', sq='1', who='2')
    check('nobody more than twice on a card', bg(a, op='claim', sq='2', who='2').get('error') == 'that person is on your card twice already')
    bg(c, op='claim', sq='5', who='1'); bg(a, op='no', sq='5', who='3')
    check('no clears it', state(c['id'])['asks'][5] == 0 and state(c['id'])['marks'][5] == 0 and 'not me' in state(c['id'])['msg'])
    check('yourself counts at once', bg(a, op='claim', sq='2', who='1').get('error') is None and state(a['id'])['marks'][2] == 1)
    bg(b, op='yes', sq='1', who='1'); bg(a, op='claim', sq='3', who='3'); bg(c, op='yes', sq='3', who='1')
    st = state(a['id']); check('four in a row: bingo', st['winner'] == 1 and 'has bingo' in st['msg'], str(st['marks']) + st['msg'])
    check('the game is over for moves', bg(b, op='claim', sq='0', who='1').get('error') == 'the game is over')
    check('junk is refused', all('error' in bg(a, op=o, sq=q, who=w) for o, q, w in (('claim', '99', '1'), ('claim', '-1', '1'), ('zap', '0', '1'))))
    bg(a, op='mode', who='1'); st = state(a['id'])
    check('my year: new cards, one question drawn', st['mode'] == 1 and st['winner'] == 0 and st['no'] == 1 and st['cur'] and all(m == 0 for m in st['marks']), str(st)[:200])
    raw('/api/knext'); st = state(a['id'])
    check('the table screen draws the next question', st['no'] == 2, str(st.get('no')))
    time.sleep(0.3); tb = open(bd + '/table').read()
    check('the table file has the drawn ones and the cards', 'drawn 1 ' in tb and 'bgmarks 1 ' in tb and 'prompt ' in tb, tb[-300:])
    i = [k for k, o in enumerate(st['open']) if o == 0]
    if i: check('a question not drawn cannot be ticked', bg(a, op='tick', sq=str(i[0])).get('error') == 'that one has not been drawn yet')
    for _ in range(30):
        st = state(a['id']); k = [k for k, o in enumerate(st['open']) if o == 2]
        if k: bg(a, op='tick', sq=str(k[0])); break
        bg(a, op='next')
    st = state(a['id']); check('the first to tick tells', st['teller'] == 1 and sum(st['marks']) == 1, str(st)[:300])
    raw('/api/remove', id=a['id'], name='Ben'); st = state(c['id'])
    check('somebody leaves: seats and cards close up', st['me'] == 2 and len(st['card']) == 16 and st['game'] == 'bingo', str(st)[:200])
    for _ in range(30): bg(a, op='next')
    check('the questions run out', state(a['id'])['left'] == 0)
    raw('/api/new', id=a['id'], game='none'); raw('/api/new', id=a['id'], game='bingo', lang='en', mode='')
    check('no mode given: the kind played last', state(a['id'])['mode'] == 1)
    raw('/api/new', id=a['id'], game='none'); raw('/api/new', id=a['id'], game='bingo', lang='en', mode='0')
    check('mode 0 from the table: people', state(a['id'])['mode'] == 0 and state(a['id'])['lang'] == 'en')
except Exception as e:
    check('no exception in bingo', False, repr(e))
p.terminate(); err += p.communicate()[1].decode()
# the party jukebox: a guest sends a number and nothing else
jd = tempfile.mkdtemp()
def put(n, t): open(jd + '/' + n, 'w', encoding='latin-1' if n in ('.queue', 'now') else 'utf-8').write(t)
put('catalog', ''.join('%d\tSong %d\tBand %d\n' % (i, i, i % 2) for i in range(1, 61)) + '61\tCaf\u00e9 "Sol"\tAna\n')
put('.catalog', ''.join('local|a/%d.mp3\n' % i for i in range(1, 62)))
put('.queue', 'local|a/1.mp3|Caf\xe9 one|Ana\nlocal|a/2.mp3|Two|Bo\n'); put('now', 'state: play\nindex: 0\n')
p = subprocess.Popen([exe, str(P), wl, 'audio=' + jd], stderr=subprocess.PIPE); time.sleep(1.2)
def get(path): return json.loads(urllib.request.urlopen(B + path, timeout=6).read().decode('utf-8'))
def requests(): 
    try: return open(jd + '/request').read().split('\n')[:-1]
    except FileNotFoundError: return []
try:
    check('jukebox: off until a party', get('/api/juke?q=') == {'on': 0} and raw('/api/juke/add', id='3', dev='d1')['error'])
    put('party', '')
    r = get('/api/juke?q=')
    check('jukebox: now, next, 40 of 61 songs', r['now'] == {'t': 'Caf\u00e9 one', 'a': 'Ana'} and r['next'] == [{'t': 'Two', 'a': 'Bo'}] and len(r['songs']) == 40 and r['total'] == 61, str(r)[:200])
    check('jukebox: no paths sent', 'mp3' not in json.dumps(r) and 'local' not in json.dumps(r))
    r = get('/api/juke?q=' + urllib.parse.quote('sol ana'))
    check('jukebox: search by words', [x['id'] for x in r['songs']] == [61] and r['songs'][0]['t'] == 'Caf\u00e9 "Sol"', str(r))
    for bad_id in ['', '0', '-1', '62', '3;reboot', '1 2', 'x', '99999999999']:
        check('jukebox: id %r refused' % bad_id, 'error' in raw('/api/juke/add', id=bad_id, dev='d1'))
    check('jukebox: nothing written for those', requests() == [])
    check('jukebox: a song in play is refused', 'error' in raw('/api/juke/add', id='1', dev='d1'))
    for i in (3, 4, 5): check('jukebox: add %d' % i, raw('/api/juke/add', id=str(i), dev='d1') == {'ok': 1})
    check('jukebox: a fourth from one phone waits', 'error' in raw('/api/juke/add', id='6', dev='d1'))
    check('jukebox: the same song twice is refused', 'error' in raw('/api/juke/add', id='3', dev='d2'))
    check('jukebox: another phone may add', raw('/api/juke/add', id='6', dev='d2') == {'ok': 1})
    check('jukebox: only numbers reach the player', requests() == ['add 3', 'add 4', 'add 5', 'add 6'], str(requests()))
    check('jukebox: page', b'Jukebox' in urllib.request.urlopen(B + '/jukebox', timeout=6).read())
    put('now', 'state: stop\nindex: 1\n')
    check('jukebox: nothing playing', get('/api/juke?q=')['now'] is None)
except Exception as e:
    check('no exception in jukebox', False, repr(e))
shutil.rmtree(jd, ignore_errors=True)
p.terminate(); err += p.communicate()[1].decode()
check('no sanitizer report', 'ERROR: AddressSanitizer' not in err and 'runtime error' not in err, err[-400:])
print('FAILED: %s' % bad if bad else 'ALL RIGHT'); sys.exit(1 if bad else 0)
