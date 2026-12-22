# verify.py: checks entries of a Dict pack against the dictd source, with the rules of docs/DICT.md written a second
# time here, independent of dictbuild.c (only the pack's reading goes through "dictbuild look").
#   python3 verify.py DICTDIR PACKDIR DICTBUILD WORD...
# DICTDIR holds <x>.index and <x>.dict (plain) or <x>.dict.dz. Prints one line per word, exit status 1 if one differs.
import sys, os, gzip, subprocess, unicodedata, glob

B = {c: i for i, c in enumerate("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/")}
def b64(s):
    n = 0
    for c in s: n = n * 64 + B[c]
    return n

SPECIAL = {"ß": "ss", "æ": "ae", "œ": "oe", "ø": "o", "đ": "d", "ð": "d", "þ": "th", "ł": "l", "ı": "i", "ŀ": "l", "ħ": "h", "ŧ": "t", "ĸ": "k", "ŉ": "n", "ŋ": "n", "ĳ": "ij", "ſ": "s"}
def fold(s):
    out = []
    for ch in s.lower():
        if ch in SPECIAL: out.append(SPECIAL[ch]); continue
        if ch.isspace(): out.append(" "); continue
        for c in unicodedata.normalize("NFKD", ch):
            if unicodedata.combining(c): continue
            if ("a" <= c <= "z") or ("0" <= c <= "9"): out.append(c)
    return " ".join("".join(out).split())[:63]

def header(line):
    i = line.find(" /")
    if i >= 0:
        hw = line[:i]; j = line.find("/", i + 2)
        if j >= 0: pron = line[i + 1:j + 1]; rest = line[j + 1:]
        else: pron = ""; rest = ""
    else:
        cut = [k for k in (line.find(" <"), line.find(" (")) if k >= 0]
        k = min(cut) if cut else len(line)
        hw, pron, rest = line[:k], "", line[k:]
    return " ".join(hw.split()), pron, " ".join(rest.split())

def transform(text):
    lines = text.split("\n")
    hw, pron, rest = header(lines[0].strip(" "))
    out = []; ex = 0
    for L in lines[1:]:
        s = L.strip(" \r"); ind = len(L) - len(L.lstrip(" "))
        if not s or s.startswith("see:"): continue
        if ind == 3 and s.startswith("Synonym") and len(s) > 7:
            c = s.find(":"); t = s[c + 1:] if c >= 0 else s
            out.append("Y" + " ".join(t.replace("{", "").replace("}", "").split()))
        elif 5 <= ind <= 7 and s.startswith('"'):
            ex += 1
            if ex <= 3: out.append("E" + " ".join(s.split()))
        elif ind >= 8 and s.startswith("Note:") and len(s) > 5:
            out.append("N" + " ".join(s[5:].replace("{", "").replace("}", "").split()))
        else:
            out.append("T" + " ".join(s.replace("{", "").replace("}", "").split()))
    return hw, pron, rest, out

def main():
    ddir, pack, tool, words = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4:]
    idxf = glob.glob(os.path.join(ddir, "*.index"))[0]
    plain = [p for p in glob.glob(os.path.join(ddir, "*.dict")) if os.path.isfile(p)]
    data = open(plain[0], "rb").read() if plain else gzip.open(glob.glob(os.path.join(ddir, "*.dict.dz"))[0]).read()
    items = []
    for n, l in enumerate(open(idxf, encoding="utf-8")):
        k, o, ln = l.rstrip("\n").split("\t")[:3]
        if k.startswith("00database") or k.startswith("00-database-"): continue
        fk = fold(k)
        if fk and b64(ln): items.append((fk, n, b64(o), b64(ln)))
    bad = 0
    for w in words:
        key = fold(w)
        group = [it for it in items if it[0] == key]
        if not group:
            r = subprocess.run([tool, "look", pack, w], capture_output=True)
            ok = r.returncode != 0
            print(("ok  " if ok else "BAD ") + w + ": not in the dictionary"); bad += not ok; continue
        seen = set(); senses = []
        for _, _, o, ln in group:
            if (o, ln) in seen: continue
            seen.add((o, ln)); senses.append(transform(data[o:o + ln].decode("utf-8")))
        disp = None
        for hw, _, _, _ in senses:
            if hw == key: disp = key; break
        if disp is None:
            for hw, _, _, _ in senses:
                if fold(hw) == key: disp = hw; break
        if disp is None:
            for _, _, rest, _ in senses:
                for part in rest.split("(")[1:]:
                    cand = part
                    for stop in (")", ",", " /"):
                        if stop in cand: cand = cand[:cand.index(stop)]
                    if fold(cand) == key: disp = cand; break
                if disp: break
        if disp is None: disp = key
        exp = (disp if disp != key else "") + "\n"
        prev = None
        for i, (hw, pron, rest, out) in enumerate(senses):
            p = pron if i == 0 else ("" if pron == prev else ("-" if not pron else pron))
            prev = pron
            exp += "=" + ("" if hw == disp else hw) + "\t" + p + "\t" + rest + "\n" + "".join(x + "\n" for x in out)
        r = subprocess.run([tool, "look", pack, w], capture_output=True)
        got = r.stdout.decode("utf-8")
        if got == exp:
            print("ok  %s: %d senses, %d bytes" % (w, len(senses), len(got.encode())))
        else:
            bad += 1
            print("BAD %s" % w)
            import difflib
            sys.stdout.writelines(list(difflib.unified_diff(exp.splitlines(True), got.splitlines(True), "expected", "pack"))[:30])
    sys.exit(1 if bad else 0)

main()
