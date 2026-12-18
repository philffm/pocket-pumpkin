#!/usr/bin/env python3
"""mkprc.py Name Crtr app.lua out.prc [icon] : pack a described app with the Create kit into a Palm database."""
import os, struct, sys, time

name, creator, src, out = sys.argv[1:5]
icon = open(sys.argv[5], "rb").read() if len(sys.argv) > 5 else None   # a tAIB resource, for Home
app = open(src, encoding="utf-8").read()
# the icon as shapes in the app's "--|" lines (Home renders them, apps/Home/shapeicon.h), as create.c copies them
shapes = "".join(l[3:].rstrip("\r") + "\n" for l in app.split("\n") if l.startswith("--|"))[:2046]
eq = "="
while "]" + eq + "]" in app + "]":
    eq += "="
kit = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "kit.lua"), encoding="utf-8").read()
code = ("local SOURCE = [%s[\n%s]%s]\nlocal ID = \"%s\"\n%s" % (eq, app, eq, creator, kit)).encode("latin-1", "replace")
now = int(os.environ.get("SOURCE_DATE_EPOCH") or time.time()) + 2082844800
# The database name must be the app's own (installing replaces by name); Home shows the tAIN title.
res = [(b"LuaS", 1, code), (b"tAIN", 1000, name.encode("latin-1", "replace")[:31] + b"\0")] + ([(b"tISH", 1000, shapes.encode("latin-1", "replace") + b"\0")] if shapes else []) + ([(b"tAIB", 1000, icon)] if icon else [])
head = struct.pack(">32sHHIIIIII4s4sIIH", ("Create " + creator).encode("latin-1"), 1, 1, now, now, 0, 0, 0, 0,
                   b"appl", creator.encode("latin-1"), 0, 0, len(res))
at, entries, body = len(head) + 10 * len(res) + 2, b"", b""
for kind, rid, data in res:
    entries += struct.pack(">4sHI", kind, rid, at + len(body))
    body += data
open(out, "wb").write(head + entries + b"\0\0" + body)
