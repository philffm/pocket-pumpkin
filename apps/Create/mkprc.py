#!/usr/bin/env python3
"""mkprc.py Name Crtr app.lua out.prc [icon] : pack a described app with the Create kit into a Palm database."""
import os, struct, sys, time

name, creator, src, out = sys.argv[1:5]
icon = open(sys.argv[5], "rb").read() if len(sys.argv) > 5 else None   # a tAIB resource, for Home
app = open(src, encoding="utf-8").read()
# the icon drawn in the app's "--|" lines: one 22 x 22, 1-bit Palm bitmap (version 1), centred
rows = [l[3:].rstrip()[:22] for l in app.split("\n") if l.startswith("--|")][:22]
if len(rows) >= 8:
    left, top = (22 - max(len(r) for r in rows)) // 2, (22 - len(rows)) // 2
    bits = [0] * 22
    for y, r in enumerate(rows):
        for x, c in enumerate(r):
            if c == "#":
                bits[top + y] |= 1 << (31 - left - x)
    if any(bits):
        icon = struct.pack(">HHHHBBHI", 22, 22, 4, 0, 1, 1, 0, 0) + struct.pack(">22I", *bits)
eq = "="
while "]" + eq + "]" in app + "]":
    eq += "="
kit = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "kit.lua"), encoding="utf-8").read()
code = ("local SOURCE = [%s[\n%s]%s]\nlocal ID = \"%s\"\n%s" % (eq, app, eq, creator, kit)).encode("latin-1", "replace")
now = int(os.environ.get("SOURCE_DATE_EPOCH") or time.time()) + 2082844800
# The database name must be the app's own (installing replaces by name); Home shows the tAIN title.
res = [(b"LuaS", 1, code), (b"tAIN", 1000, name.encode("latin-1", "replace")[:31] + b"\0")] + ([(b"tAIB", 1000, icon)] if icon else [])
head = struct.pack(">32sHHIIIIII4s4sIIH", ("Create " + creator).encode("latin-1"), 1, 1, now, now, 0, 0, 0, 0,
                   b"appl", creator.encode("latin-1"), 0, 0, len(res))
at, entries, body = len(head) + 10 * len(res) + 2, b"", b""
for kind, rid, data in res:
    entries += struct.pack(">4sHI", kind, rid, at + len(body))
    body += data
open(out, "wb").write(head + entries + b"\0\0" + body)
