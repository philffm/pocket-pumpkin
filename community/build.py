#!/usr/bin/env python3
"""The community apps: community/<id>.lua -> store/apps/community-<id>.prc and their lines in store/apps.txt.

  build.py --check     validate and run every app (needs lua; CI builds the Kindle's, see .github/workflows)
  build.py             validate and pack (does not run the apps); then run store/make_index.py

Only the source is ever taken from a contributor: the database is packed here, with the kit of this repository.
"""
import glob, hashlib, os, re, struct, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
STORE, KIT = os.path.join(ROOT, "store"), os.path.join(ROOT, "apps", "Create")
MARK = "# community apps: written by community/build.py, do not edit below"
NEEDS = "0.100"


class Bad(Exception):
    pass


def meta(path):
    ident = os.path.basename(path)[:-4]
    if not re.fullmatch(r"[a-z0-9][a-z0-9-]{1,13}", ident):
        raise Bad("the file name is the id: 2 to 14 of a-z, 0-9 and -")
    data = open(path, "rb").read()
    if len(data) > 16000:
        raise Bad("longer than 16000 bytes")
    try:
        text = data.decode("utf-8")
        text.encode("latin-1")
    except UnicodeError:
        raise Bad("UTF-8 with Latin-1 characters only (no emoji, no typographic quotes)")
    head = dict(re.findall(r"^-- (name|by|about): *(.+?) *$", text, re.M))
    for key, most in (("name", 23), ("by", 24), ("about", 60)):
        value = head.get(key, "")
        if not value or len(value) > most or "|" in value:
            raise Bad('needs a line "-- %s: ..." of at most %d characters, without |' % (key, most))
    if not re.search(r"\bapp\s*[{(]", text):
        raise Bad("no app{ ... }")
    return ident, head, text


def creators():
    """'Y' and three letters from the id: the same on every build, never one of the store's own"""
    taken = set()
    for line in open(os.path.join(STORE, "apps.txt"), encoding="utf-8").read().split(MARK)[0].splitlines():
        if line and not line.startswith("#"):
            taken.add(line.split("|")[4])
    def make(ident):
        n = int.from_bytes(hashlib.sha256(ident.encode()).digest()[:6], "big")
        while True:
            c = "Y" + "".join(chr(ord("A") + (n // 26 ** i) % 26) for i in range(3))
            if c not in taken:
                taken.add(c)
                return c
            n += 1
    return make


def icon():
    """the Create app's icon, for Home"""
    prc = open(os.path.join(STORE, "apps", "Create.prc"), "rb").read()
    count = struct.unpack_from(">H", prc, 76)[0]
    entries = [struct.unpack_from(">4sHI", prc, 78 + 10 * i) for i in range(count)]
    ends = sorted(e[2] for e in entries) + [len(prc)]
    for kind, rid, at in entries:
        if kind == b"tAIB" and rid == 1000:
            return prc[at:ends[ends.index(at) + 1]]
    raise Bad("Create.prc has no icon")


def pack(ident, head, text, creator, out, image):
    with tempfile.NamedTemporaryFile("wb", delete=False) as f:
        f.write(image)
    try:
        subprocess.run([sys.executable, os.path.join(KIT, "mkprc.py"), head["name"], creator,
                        os.path.join(HERE, ident + ".lua"), out, f.name],
                       check=True, env={**os.environ, "SOURCE_DATE_EPOCH": "1"})
    finally:
        os.remove(f.name)


def run(prc):
    lua = os.environ.get("LUA") or "lua"
    def limit():   # one big call inside the app must not take the machine's memory
        if sys.platform.startswith("linux"):
            import resource
            resource.setrlimit(resource.RLIMIT_AS, (512 << 20, 512 << 20))
    r = subprocess.run([lua, os.path.join(KIT, "check.lua"), prc], capture_output=True, encoding="latin-1", timeout=30,
                       preexec_fn=limit)
    print("    " + r.stdout.strip().replace("\n", "\n    "))
    if r.returncode:
        raise Bad("it does not run: " + (r.stdout + r.stderr).strip()[-300:])


def main():
    checking = "--check" in sys.argv
    sources = sorted(glob.glob(os.path.join(HERE, "*.lua")))
    creator, image, lines, made, failed = creators(), icon(), [], set(), 0
    with tempfile.TemporaryDirectory() as tmp:
        for path in sources:
            try:
                ident, head, text = meta(path)
                crid, name = creator(ident), "community-%s.prc" % ident
                out = os.path.join(tmp if checking else os.path.join(STORE, "apps"), name)
                print("%s: %s by %s" % (ident, head["name"], head["by"]))
                pack(ident, head, text, crid, out, image)
                if checking:
                    run(out)
                made.add(name)
                lines.append("%s|%s|Community|%s|%s|%s By %s (needs %s)" % (ident, head["name"], name, crid, head["about"], head["by"], NEEDS))
            except (Bad, subprocess.SubprocessError) as e:
                failed += 1
                print("FAILED %s: %s" % (os.path.basename(path), e))
    ids = [l.split("|")[0] for l in open(os.path.join(STORE, "apps.txt"), encoding="utf-8").read().split(MARK)[0].splitlines()
           if l and not l.startswith("#")]
    for l in lines:
        if l.split("|")[0] in ids:
            failed += 1
            print("FAILED %s: the store has an app with this id" % l.split("|")[0])
    if failed:
        sys.exit("%d of %d failed" % (failed, len(sources)))
    if not checking:
        path = os.path.join(STORE, "apps.txt")
        own = open(path, encoding="utf-8").read().split(MARK)[0].rstrip("\n")
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write("\n".join([own, MARK] + lines) + "\n")
        for old in glob.glob(os.path.join(STORE, "apps", "community-*.prc")):
            if os.path.basename(old) not in made:
                os.remove(old)
    print("%d community apps %s" % (len(lines), "run" if checking else "packed"))


if __name__ == "__main__":
    main()
