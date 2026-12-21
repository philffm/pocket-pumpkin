#!/usr/bin/env python3
"""make_catalog: an Offgrid map pack (a folder made by osmpack.py) to a tarball for download, and its line for store/maps.txt.

  python3 -I tools/osmpack/make_catalog.py PACKDIR ID OUT.tar URL [--name "Frankfurt am Main"] [--catalog store/maps.txt]

The tarball is plain (uncompressed) ustar, so busybox tar on the Kindle needs no gzip and the size on the card is known
before the download. It is made the same every time from the same files: names sorted, no folder, mtime 0, owner 0,
mode 0644 (macOS's tar would add ._ files and extended headers). Only the pack's own files go in: info, lN.idx, lN.dat,
graph (the bike routes, graph.py) and places (the places list, osmpack.py) when they are there.
The line printed (and, with --catalog, put into that file in place of a line with the same ID):
  id|Name|bytes|sha256|url|files
Name comes from the pack's info file unless given; the catalog is Windows-1252, as store/index.txt (the app shows it as is).
Only the Python standard library.
"""
import hashlib, io, os, re, sys, tarfile

PACK_FILES = re.compile(r'^(info|graph|places|l[0-9]\.(idx|dat))$')


def build(packdir, out):
    names = sorted(n for n in os.listdir(packdir) if PACK_FILES.match(n))
    if 'info' not in names or 'l0.idx' not in names:
        sys.exit('make_catalog: %s is not a map pack (no info or l0.idx)' % packdir)
    with open(out, 'wb') as f, tarfile.open(fileobj=f, mode='w', format=tarfile.USTAR_FORMAT) as t:
        for n in names:
            data = open(os.path.join(packdir, n), 'rb').read()
            ti = tarfile.TarInfo(n)
            ti.size, ti.mtime, ti.mode, ti.uid, ti.gid, ti.uname, ti.gname = len(data), 0, 0o644, 0, 0, '', ''
            t.addfile(ti, io.BytesIO(data))
    h = hashlib.sha256(open(out, 'rb').read()).hexdigest()
    return names, os.path.getsize(out), h


def pack_name(packdir):
    for line in open(os.path.join(packdir, 'info'), encoding='cp1252'):
        if line.startswith('name '):
            return line[5:].strip()
    return None


def main(a):
    opts = {}
    pos = []
    i = 0
    while i < len(a):
        if a[i] in ('--name', '--catalog') and i + 1 < len(a):
            opts[a[i][2:]] = a[i + 1]; i += 2
        else:
            pos.append(a[i]); i += 1
    if len(pos) != 4:
        sys.exit(__doc__)
    packdir, pid, out, url = pos
    if not re.match(r'^[a-z0-9_-]{1,31}$', pid):
        sys.exit('make_catalog: the id is 1 to 31 of a-z 0-9 _ -')
    if not re.match(r'^https?://[^|\s]+$', url):
        sys.exit('make_catalog: the url is http(s):// without | or spaces')
    name = opts.get('name') or pack_name(packdir) or pid
    name = name.replace('|', ' ')
    name.encode('cp1252')   # fails here rather than on the Kindle
    names, size, h = build(packdir, out)
    line = '|'.join([pid, name, str(size), h, url, ','.join(names)])
    print(line)
    cat = opts.get('catalog')
    if cat:
        old = open(cat, encoding='cp1252').read().splitlines() if os.path.exists(cat) else []
        new, done = [], False
        for l in old:
            if l.split('|', 1)[0] == pid:
                if not done:
                    new.append(line); done = True
            else:
                new.append(l)
        if not done:
            new.append(line)
        open(cat, 'w', encoding='cp1252', newline='\n').write('\n'.join(new) + '\n')


if __name__ == '__main__':
    main(sys.argv[1:])
