# make_fixture.py: writes tst-eng.dict and tst-eng.index (a tiny made-up dictd pair in the shape of FreeDict's
# eng-deu) from entries.txt. Entries there are separated by lines "%%"; a line "@keys a|b" before an entry gives extra
# index keys (as dictd lists an entry under every form). The index keys are folded the way dictfmt does it:
# lowercase, everything but letters, digits and spaces dropped, accents kept. Run: python3 make_fixture.py (in this folder).
import os
here = os.path.dirname(os.path.abspath(__file__))
B = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"
def b64(n):
    s = ""
    while True:
        s = B[n % 64] + s; n //= 64
        if not n: return s
def dkey(s):
    return " ".join("".join(c for c in s.lower() if c.isalnum() or c.isspace()).split()) if s.strip() else ""
src = open(os.path.join(here, "entries.txt"), encoding="utf-8").read().split("\n%%\n")
data = b""; idx = []
for e in src:
    extra = []
    lines = e.strip("\n").split("\n")
    if lines[0].startswith("@keys "): extra = lines[0][6:].split("|"); lines = lines[1:]
    text = ("\n".join(lines) + "\n").encode("utf-8")
    off = len(data); data += text
    first = lines[0]
    if first.startswith("00-database-"):
        keys = [first.replace("-", "")]          # 00databaseinfo, as dictfmt 1.13 writes it
        text = ("\n".join(lines[1:]) + "\n").encode("utf-8")
        data = data[:off] + text;
    else:
        hw = first.split(" /")[0].split(" <")[0]
        keys = [dkey(hw)] + [dkey(k) if k != "RAW" else k for k in extra]
    for k in keys: idx.append((k, off, len(text)))
idx.sort(key=lambda t: (t[0], t[1]))
open(os.path.join(here, "tst-eng.dict"), "wb").write(data)
with open(os.path.join(here, "tst-eng.index"), "w", encoding="utf-8") as f:
    for k, o, n in idx: f.write("%s\t%s\t%s\n" % (k, b64(o), b64(n)))
print(len(idx), "index lines,", len(data), "bytes")
