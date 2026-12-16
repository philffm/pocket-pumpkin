#!/usr/bin/env python3
"""A small IMAP and SMTP server for testing pumpkinos-kindle/mail.sh with curl. No TLS (use MAIL_TLS=none), one user, in memory.
  fake_mail_server.py [--imap 1143] [--smtp 1025] [--user test --password secret] [--dir mails]
Mails in --dir (*.eml, in name order) are the Inbox; folders Sent, Drafts, Archive, Trash start empty. Mail sent by SMTP lands in
<dir>/_sent/ as a file and is appended to nothing (the client does that with APPEND). Test only: it knows what curl asks."""
import argparse, asyncio, glob, os, re, smtpd, asyncore, threading, time

ap = argparse.ArgumentParser()
ap.add_argument('--imap', type=int, default=1143); ap.add_argument('--smtp', type=int, default=1025)
ap.add_argument('--user', default='test'); ap.add_argument('--password', default='secret'); ap.add_argument('--dir', default='mails')
a = ap.parse_args()
BOX = {n: [] for n in ('INBOX', 'Sent', 'Drafts', 'Archive', 'Trash')}   # each: dict(uid, flags, raw)
NEXT = {n: 1 for n in BOX}
def add(box, raw, flags=()):
    BOX[box].append({'uid': NEXT[box], 'flags': set(flags), 'raw': raw}); NEXT[box] += 1
for i, f in enumerate(sorted(glob.glob(os.path.join(a.dir, '*.eml')))):
    add('INBOX', open(f, 'rb').read(), ('\\Seen',) if i % 3 == 2 else ())

def parts(arg):   # "1,3:5,7:*" -> predicate
    spans = []
    for p in arg.split(','):
        lo, _, hi = p.partition(':'); lo = int(lo) if lo != '*' else 10**9; hi = (int(hi) if hi != '*' else 10**9) if hi else lo
        spans.append((min(lo, hi), max(lo, hi)))
    return lambda u: any(l <= u <= h for l, h in spans)

def section(raw, sec):
    head, _, body = raw.partition(b'\r\n\r\n')
    s = sec.upper()
    if s in ('', 'TEXT'): return raw if s == '' else body
    if s == 'HEADER': return head + b'\r\n\r\n'
    m = re.match(r'HEADER\.FIELDS(\.NOT)? \((.*)\)', s)
    if m:
        want = {w.upper() for w in m.group(2).split()}; keep = []; cur = False
        for line in head.split(b'\r\n'):
            if line[:1] in b' \t': 
                if cur: keep.append(line)
                continue
            cur = (line.split(b':')[0].decode().upper() in want) != bool(m.group(1)); 
            if cur: keep.append(line)
        return b'\r\n'.join(keep) + b'\r\n\r\n'
    return raw

class Imap(asyncio.Protocol):
    def connection_made(self, t): self.t = t; self.buf = b''; self.box = None; self.ok = False; self.lit = None; t.write(b'* OK fake IMAP ready\r\n')
    def send(self, s): self.t.write(s if isinstance(s, bytes) else s.encode())
    def data_received(self, d):
        self.buf += d
        while True:
            if self.lit is not None:
                if len(self.buf) < self.lit[0]: return
                body = self.buf[:self.lit[0]]; self.buf = self.buf[self.lit[0]:]; tag, box, fl = self.lit[1:]; self.lit = None
                if b'\r\n' in self.buf: self.buf = self.buf.split(b'\r\n', 1)[1]
                add(box, body, fl); self.send(f'{tag} OK [APPENDUID 1 {NEXT[box] - 1}] APPEND done\r\n'); continue
            if b'\r\n' not in self.buf: return
            line, self.buf = self.buf.split(b'\r\n', 1); self.cmd(line.decode('latin-1'))
    def cmd(self, line):
        tag, _, rest = line.partition(' '); verb, _, arg = rest.partition(' '); V = verb.upper()
        if V == 'UID': V2, _, arg = arg.partition(' '); V = 'UID ' + V2.upper()
        if V == 'CAPABILITY': self.send(f'* CAPABILITY IMAP4rev1 MOVE UIDPLUS\r\n{tag} OK done\r\n')
        elif V == 'LOGIN':
            u, p = [x.strip('"') for x in arg.split(' ', 1)]; self.ok = (u.split('@')[0] == a.user and p == a.password)
            self.send(f'{tag} OK logged in\r\n' if self.ok else f'{tag} NO [AUTHENTICATIONFAILED] wrong\r\n')
        elif not self.ok: self.send(f'{tag} NO login first\r\n')
        elif V == 'LIST': self.send(''.join(f'* LIST (\\HasNoChildren) "/" "{n}"\r\n' for n in BOX) + f'{tag} OK done\r\n')
        elif V in ('SELECT', 'EXAMINE'):
            self.box = arg.strip('"'); b = BOX.get(self.box)
            if b is None: self.send(f'{tag} NO no such mailbox\r\n'); return
            self.send(f'* {len(b)} EXISTS\r\n* 0 RECENT\r\n* OK [UIDVALIDITY 7] ok\r\n* OK [UIDNEXT {NEXT[self.box]}] ok\r\n* FLAGS (\\Seen \\Answered \\Flagged \\Deleted \\Draft)\r\n{tag} OK [READ-WRITE] done\r\n')
        elif V == 'STATUS':
            n = arg.split(' ')[0].strip('"'); b = BOX.get(n, [])
            un = sum(1 for m in b if '\\Seen' not in m['flags'])
            self.send(f'* STATUS "{n}" (MESSAGES {len(b)} UNSEEN {un} UIDNEXT {NEXT.get(n, 1)})\r\n{tag} OK done\r\n')
        elif V == 'UID SEARCH':
            b = BOX[self.box]; u = arg.upper()
            hit = [m['uid'] for m in b if ('UNSEEN' not in u or '\\Seen' not in m['flags']) and ('FLAGGED' not in u or '\\Flagged' in m['flags'])]
            mm = re.search(r'UID (\d+):\*', u)
            if mm: hit = [x for x in hit if x >= int(mm.group(1))]
            self.send('* SEARCH ' + ' '.join(map(str, hit)) + f'\r\n{tag} OK done\r\n')
        elif V == 'UID FETCH':
            rng, _, what = arg.partition(' '); p = parts(rng); out = b''
            for i, m in enumerate(BOX[self.box]):
                if not p(m['uid']): continue
                items = [f'UID {m["uid"]}', 'FLAGS (' + ' '.join(sorted(m['flags'])) + ')']; lit = None
                mm = re.search(r'BODY(?:\.PEEK)?\[([^\]]*)\]', what, re.I)
                if mm:
                    data = section(m['raw'], mm.group(1)); lit = data
                    if 'PEEK' not in what.upper(): m['flags'].add('\\Seen')
                    items.append(f'BODY[{mm.group(1)}] {{{len(data)}}}')
                if 'RFC822.SIZE' in what.upper(): items.append(f'RFC822.SIZE {len(m["raw"])}')
                head = f'* {i + 1} FETCH (' + ' '.join(items)
                out += head.encode() + (b'\r\n' + lit + b')\r\n' if lit is not None else b')\r\n')
            self.t.write(out + f'{tag} OK done\r\n'.encode())
        elif V == 'UID STORE':
            rng, _, rest2 = arg.partition(' '); p = parts(rng); fl = set(re.findall(r'\\\w+', rest2)); add_ = '+FLAGS' in rest2.upper(); sub = '-FLAGS' in rest2.upper()
            for m in BOX[self.box]:
                if p(m['uid']): m['flags'] = (m['flags'] | fl) if add_ else (m['flags'] - fl) if sub else fl
            self.send(f'{tag} OK done\r\n')
        elif V in ('UID COPY', 'UID MOVE'):
            rng, _, dest = arg.partition(' '); dest = dest.strip('"'); p = parts(rng)
            for m in [m for m in BOX[self.box] if p(m['uid'])]:
                add(dest, m['raw'], m['flags'])
                if V == 'UID MOVE': BOX[self.box].remove(m)
            self.send(f'{tag} OK done\r\n')
        elif V == 'EXPUNGE': BOX[self.box][:] = [m for m in BOX[self.box] if '\\Deleted' not in m['flags']]; self.send(f'{tag} OK done\r\n')
        elif V == 'APPEND':
            mm = re.match(r'"?([^"]+?)"? (?:\(([^)]*)\) )?(?:"[^"]*" )?\{(\d+)\+?\}', arg)
            box = mm.group(1); fl = tuple(re.findall(r'\\\w+', mm.group(2) or '')); self.lit = (int(mm.group(3)), tag, box, fl); self.send('+ go\r\n')
        elif V in ('NOOP', 'CHECK'): self.send(f'{tag} OK done\r\n')
        elif V == 'LOGOUT': self.send(f'* BYE\r\n{tag} OK bye\r\n'); self.t.close()
        else: self.send(f'{tag} BAD unknown {V}\r\n')

class Smtp(smtpd.SMTPServer):
    def process_message(self, peer, mailfrom, rcpttos, data, **kw):
        os.makedirs(os.path.join(a.dir, '_sent'), exist_ok=True)
        open(os.path.join(a.dir, '_sent', f'{int(time.time() * 1000)}.eml'), 'wb').write(b'X-Rcpt: ' + ','.join(rcpttos).encode() + b'\r\nX-From: ' + mailfrom.encode() + b'\r\n' + (data if isinstance(data, bytes) else data.encode()))
        print('SMTP mail from', mailfrom, 'to', rcpttos, flush=True)

Smtp(('127.0.0.1', a.smtp), None)
threading.Thread(target=lambda: asyncore.loop(timeout=0.2), daemon=True).start()
loop = asyncio.new_event_loop(); srv = loop.run_until_complete(loop.create_server(Imap, '127.0.0.1', a.imap))
print(f'fake mail server: IMAP {a.imap}, SMTP {a.smtp}, user {a.user}', flush=True)
loop.run_forever()
