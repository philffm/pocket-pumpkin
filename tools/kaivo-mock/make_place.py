#!/usr/bin/env python3
"""Builds an encrypted Kaivou sync place for the tests of kaivo.sh / kaivo-dec (test data only, all invented).

    python3 make_place.py OUTDIR [--iterations N] [--passphrase TEXT]

OUTDIR gets meta.json and r/<opaque name> files in the extension's format (crypto.lua / syncCrypto.js):
    master  = PBKDF2-HMAC-SHA256(passphrase, salt, iterations)
    encKey  = HKDF-SHA256(master, info "aish-sync-enc-v1"), nameKey = HKDF(master, "aish-sync-name-v1") (empty salt)
    file    = 0x01 | nonce[12] | AES-256-GCM(gzip(JSON)) + tag[16];  name = hex HMAC(nameKey, "type:id")
AES-GCM comes from Python's `cryptography` when it is installed, otherwise from the small pure-Python one below.
The default passphrase is six BIP-39 words; the tests type it as "Ocean-Pilot ..." to check the spelling rule.
The place holds every case kaivo.sh must handle; expected.json says which articles should become files.
"""
import argparse, base64, gzip, hashlib, hmac, json, os, sys

PASSPHRASE = "ocean pilot garden moment silver window"


# ---------------------------------------------------------------- AES-256-GCM
def _aes_gcm_py(key, nonce, plain):
    sbox = [0] * 256
    p = q = 1
    while True:
        p = (p ^ (p << 1) ^ (0x1B if p & 0x80 else 0)) & 0xFF
        q ^= q << 1; q ^= q << 2; q ^= q << 4; q &= 0xFF
        if q & 0x80: q ^= 0x09
        r = lambda v, n: ((v << n) | (v >> (8 - n))) & 0xFF
        sbox[p] = q ^ r(q, 1) ^ r(q, 2) ^ r(q, 3) ^ r(q, 4) ^ 0x63
        if p == 1: break
    sbox[0] = 0x63
    w = [list(key[4 * i:4 * i + 4]) for i in range(8)]
    rcon = 1
    for i in range(8, 60):
        t = list(w[i - 1])
        if i % 8 == 0:
            t = [sbox[t[1]] ^ rcon, sbox[t[2]], sbox[t[3]], sbox[t[0]]]
            rcon = ((rcon << 1) ^ (0x1B if rcon & 0x80 else 0)) & 0xFF
        elif i % 8 == 4:
            t = [sbox[x] for x in t]
        w.append([a ^ b for a, b in zip(w[i - 8], t)])
    rk = [sum(w[4 * r:4 * r + 4], []) for r in range(15)]
    xt = lambda v: ((v << 1) ^ (0x1B if v & 0x80 else 0)) & 0xFF

    def enc(block):
        s = [a ^ b for a, b in zip(block, rk[0])]
        for r in range(1, 15):
            u = [sbox[s[(i + 4 * (i % 4)) % 16]] for i in range(16)]
            if r < 14:
                for c in range(4):
                    a0, a1, a2, a3 = u[4 * c:4 * c + 4]; al = a0 ^ a1 ^ a2 ^ a3
                    u[4 * c:4 * c + 4] = [a0 ^ al ^ xt(a0 ^ a1), a1 ^ al ^ xt(a1 ^ a2), a2 ^ al ^ xt(a2 ^ a3), a3 ^ al ^ xt(a3 ^ a0)]
            s = [a ^ b for a, b in zip(u, rk[r])]
        return bytes(s)

    H = int.from_bytes(enc(bytes(16)), "big")

    def gmul(x):
        z, v = 0, H
        for i in range(127, -1, -1):
            if (x >> i) & 1: z ^= v
            v = (v >> 1) ^ (0xE1 << 120) if v & 1 else v >> 1
        return z
    j0 = nonce + b"\0\0\0\1"
    out = bytearray()
    for i in range(0, len(plain), 16):
        ctr = nonce + (2 + i // 16).to_bytes(4, "big")
        out += bytes(a ^ b for a, b in zip(plain[i:i + 16], enc(ctr)))
    y = 0
    data = bytes(out) + b"\0" * (-len(out) % 16) + (0).to_bytes(8, "big") + (len(out) * 8).to_bytes(8, "big")
    for i in range(0, len(data), 16):
        y = gmul(y ^ int.from_bytes(data[i:i + 16], "big"))
    tag = (y ^ int.from_bytes(enc(j0), "big")).to_bytes(16, "big")
    return bytes(out) + tag


def aes_gcm(key, nonce, plain):
    try:
        from cryptography.hazmat.primitives.ciphers.aead import AESGCM
        return AESGCM(key).encrypt(nonce, plain, None)
    except ImportError:
        return _aes_gcm_py(key, nonce, plain)


# ---------------------------------------------------------------- the scheme
def keys_of(passphrase, salt, iterations):
    master = hashlib.pbkdf2_hmac("sha256", passphrase.encode(), salt, iterations)
    prk = hmac.new(b"\0" * 32, master, "sha256").digest()
    return {"enc": hmac.new(prk, b"aish-sync-enc-v1\1", "sha256").digest(),
            "name": hmac.new(prk, b"aish-sync-name-v1\1", "sha256").digest()}


def encrypt_file(keys, text):
    nonce = os.urandom(12)
    return b"\1" + nonce + aes_gcm(keys["enc"], nonce, gzip.compress(text.encode()))


def name_of(keys, key):
    return hmac.new(keys["name"], key.encode(), "sha256").hexdigest()


def record(key, values=None, deleted=False, t=1797800000000):
    r = {"aish": "rec/1", "key": key, "rev": {"t": t, "d": "d_mock"}, "f": {}}
    if deleted: r["deleted"] = True
    else: r["values"] = values
    return r


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("--iterations", type=int, default=1000)
    ap.add_argument("--passphrase", default=PASSPHRASE)
    ap.add_argument("--bulk", type=int, default=0, help="so many more articles (half of them read) and as many highlights")
    ap.add_argument("--big", type=int, default=0, help="so many articles of 1-3 MB (an image inside, base64)")
    a = ap.parse_args()
    salt = os.urandom(16)
    keys = keys_of(a.passphrase, salt, a.iterations)
    os.makedirs(os.path.join(a.out, "r"), exist_ok=True)
    meta = {"aish": "sync/1", "mode": "encrypted", "kdf": "pbkdf2-sha256", "iterations": a.iterations,
            "salt": base64.b64encode(salt).decode(), "check": base64.b64encode(encrypt_file(keys, '"aish-sync-ok"')).decode()}
    with open(os.path.join(a.out, "meta.json"), "w") as f: json.dump(meta, f, indent=2)

    def put(rec, name=None, raw=None):
        name = name or name_of(keys, rec["key"])
        with open(os.path.join(a.out, "r", name), "wb") as f: f.write(raw if raw is not None else encrypt_file(keys, json.dumps(rec)))
        return name

    nasty = ('<p onclick="steal()">Tide tables <b>matter</b> for the harbour.</p><script>alert("x")</script>'
             '<style>p{color:red}</style><p><img src="data:image/png;base64,' + "A" * 4000 + '" alt="A tide chart"></p>'
             '<p><a href="javascript:alert(1)">bad link</a> <a href="https://tides.example/more" style="x">good link</a></p>'
             '<iframe src="https://ads.example"></iframe><p>Grüße aus dem Hafen 🌊 &amp; more.</p>')
    arts = [
        ("article:m-new", {"id": "m-new", "title": "Tides <of> the North Sea", "url": "https://tides.example/north",
                           "timestamp": "2026-12-10T08:00:00.000Z", "content": nasty, "summaryBase": "<ul><li>Tides follow the moon.</li></ul>"}),
        ("article:m-null-read", {"id": "m-null-read", "title": "A null read mark", "url": "https://x.example/1",
                                 "timestamp": "2026-12-09T08:00:00.000Z", "content": "<p>Still unread.</p>", "readAt": None, "archived": False}),
        ("article:m-summary", {"id": "m-summary", "title": "Only the gist", "url": "https://x.example/2",
                               "timestamp": "2026-12-08T08:00:00.000Z", "summary": "<p>Just the gist.</p>"}),
        ("article:m-read", {"id": "m-read", "title": "Already read", "timestamp": "2026-12-11T08:00:00.000Z",
                            "content": "<p>x</p>", "readAt": "2026-12-12T08:00:00.000Z"}),
        ("article:m-arch", {"id": "m-arch", "title": "Archived", "timestamp": "2026-12-11T09:00:00.000Z",
                            "content": "<p>x</p>", "archived": True}),
        ("article:m-stub", {"id": "m-stub", "title": "Feed stub", "timestamp": "2026-12-12T08:00:00.000Z", "feedStub": True}),
        ("article:m-saved", {"id": "m-saved", "title": "Saved only", "timestamp": "2026-12-12T09:00:00.000Z", "savedOnly": True, "content": "<p>x</p>"}),
        ("article:m-empty", {"id": "m-empty", "title": "Nothing in it", "timestamp": "2026-12-12T10:00:00.000Z"}),
    ]
    for i in range(1, 8):   # older ones: with KV_MAX=6 only the newest of them get files
        arts.append(("article:m-old%d" % i, {"id": "m-old%d" % i, "title": "Old article %d" % i, "url": "https://old.example/%d" % i,
                                             "timestamp": "2026-11-%02dT08:00:00.000Z" % (10 + i), "content": "<p>Old text %d.</p>" % i}))
    for i in range(a.bulk):   # a library of a real size: older articles, half of them read, and their highlights
        v = {"id": "b-%d" % i, "title": "Bulk %d" % i, "url": "https://bulk.example/%d" % i, "timestamp": "2025-%02d-%02dT08:00:00.000Z" % (1 + i % 12, 1 + i % 28),
             "content": "<p>" + ("Bulk text %d. " % i) * 200 + "</p>", "summaryBase": "<p>Gist %d.</p>" % i}
        if i % 2: v["readAt"] = "2026-01-01T00:00:00.000Z"
        arts.append(("article:b-%d" % i, v))
        put(record("hl:bh-%d" % i, {"id": "bh-%d" % i, "url": v["url"], "text": "Bulk text", "type": "user"}))
    for i in range(a.big):   # large ones, newer than the rest, so they are written
        img = base64.b64encode(os.urandom((i + 1) * 700 * 1024)).decode()
        arts.append(("article:big-%d" % i, {"id": "big-%d" % i, "title": "Big %d" % i, "timestamp": "2026-12-15T08:00:%02d.000Z" % i,
                                            "content": '<p>Big article %d.</p><img src="data:image/png;base64,%s" alt="Big picture %d"><p>End %d.</p>' % (i, img, i, i)}))
    for key, v in arts: put(record(key, v))
    put(record("article:m-gone", deleted=True))
    put(record("hl:h-1", {"id": "h-1", "url": "https://tides.example/north", "text": "Tides", "type": "user"}))
    put(record("note:n-1", {"id": "n-1", "kind": "note", "text": "Ask about the harbour."}))
    # a record copied under another record's name: refused
    put(record("article:m-swapped", {"id": "m-swapped", "title": "Swapped", "timestamp": "2026-12-20T08:00:00.000Z", "content": "<p>evil</p>"}),
        name=name_of(keys, "article:m-victim"))
    # a damaged file: skipped, never a deletion
    good = encrypt_file(keys, json.dumps(record("article:m-damaged", {"id": "m-damaged", "title": "Damaged", "timestamp": "2026-12-20T09:00:00.000Z", "content": "<p>x</p>"})))
    put(None, name=name_of(keys, "article:m-damaged"), raw=good[:40] + bytes([good[40] ^ 1]) + good[41:])
    # files that are not records of r/: ignored
    with open(os.path.join(a.out, "r", "README.txt"), "w") as f: f.write("not a record")
    expected = {"all": ["m-new", "m-null-read", "m-summary"] + ["m-old%d" % i for i in range(7, 0, -1)],
                "max6": ["m-new", "m-null-read", "m-summary", "m-old7", "m-old6", "m-old5"]}
    with open(os.path.join(a.out, "..", os.path.basename(a.out.rstrip("/")) + ".expected.json"), "w") as f: json.dump(expected, f)
    print("place made: %d files" % len(os.listdir(os.path.join(a.out, "r"))))


if __name__ == "__main__":
    sys.exit(main())
