#!/usr/bin/env python3
"""mkprc.py Name Crtr app.lua out.prc : pack a described app with the Create kit into a Palm database."""
import os, struct, sys, time

name, creator, src, out = sys.argv[1:5]
app = open(src, encoding="utf-8").read()
eq = "="
while "]" + eq + "]" in app + "]":
    eq += "="
kit = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "kit.lua"), encoding="utf-8").read()
code = ("local SOURCE = [%s[\n%s]%s]\n%s" % (eq, app, eq, kit)).encode("latin-1", "replace")
now = int(time.time()) + 2082844800
# The database name must be the app's own (installing replaces by name); Home shows the tAIN title.
res = [(b"LuaS", 1, code), (b"tAIN", 1000, name.encode("latin-1", "replace")[:31] + b"\0")]
head = struct.pack(">32sHHIIIIII4s4sIIH", ("Create " + creator).encode("latin-1"), 1, 1, now, now, 0, 0, 0, 0,
                   b"appl", creator.encode("latin-1"), 0, 0, len(res))
at, entries, body = len(head) + 10 * len(res) + 2, b"", b""
for kind, rid, data in res:
    entries += struct.pack(">4sHI", kind, rid, at + len(body))
    body += data
open(out, "wb").write(head + entries + b"\0\0" + body)
