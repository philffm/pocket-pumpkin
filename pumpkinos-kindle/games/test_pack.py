#!/usr/bin/env python3
"""Builds a small Dict pack (format 1, docs/DICT.md) and checks that pumpkin-games takes its headwords as the word
list (Tilewords). Usage: python3 test_pack.py PATH_TO_pumpkin-games   (a computer, port 8813)"""
import json, os, struct, subprocess, sys, tempfile, time, urllib.parse, urllib.request
exe = sys.argv[1]
words = sorted(set(["tea", "teas", "eat", "it", "cat", "cats", "house", "alphabet", "keyboard", "wonderfully", "international",
                    "internationally", "interstate", "interstellarly", "zz"]))
d = tempfile.mkdtemp()
ent = bytearray(); recs = []
for w in words:   # keytail, then the headword as shown (empty), newline, one sense
    off = len(ent)
    ent += w[12:].encode() + b"\0" + b"\n=\t\t\nTx\n\0"
    recs.append((w[:12].encode().ljust(12, b"\0"), off))
recs.sort(key=lambda r: (r[0], ent[r[1]:ent.index(b"\0", r[1])]))
open(d + "/entries", "wb").write(ent)
open(d + "/index", "wb").write(b"KDI1" + struct.pack("<III", len(recs), 12, len(ent)) + b"".join(k + struct.pack("<I", o) for k, o in recs))
open(d + "/info", "w").write("format 1\nname test\n")
out = subprocess.run([exe, "check", "en=" + d, "--"] + [w.upper() for w in words] + ["TEAZ", "TE", "HOUS", "HOUSES", "ALPHABETS", "WONDERFULLY", "WONDERFULL", "WONDERFULLYS", "INTERNATIONALLY", "INTERNATIONALLX", "INTERSTATE", "INTERSTATES", "ZZ", "ZY", "A"], capture_output=True, text=True).stdout.split("\n")
res = dict(l.split() for l in out if l)
bad = [w for w in words if res.get(w.upper()) != "yes"]
bad += [w for w in ("TEAZ", "TE", "HOUS", "HOUSES", "ALPHABETS", "WONDERFULL", "WONDERFULLYS", "INTERNATIONALLX", "INTERSTATES", "ZY", "A") if res.get(w) != "no"]
print("pack lookups: %d words in, 12 near misses out ->" % len(words), "ALL RIGHT" if not bad else "WRONG: %s" % bad)
sys.exit(1 if bad else 0)
