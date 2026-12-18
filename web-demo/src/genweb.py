# genweb.py: links the apps into the browser build. Run where the source tree is (the VM):
#   python3 genweb.py Home,Clock,... [source tree]        then: make OSNAME=Emscripten pumpkin.html
# Writes emscripten/webapps.c (which PilotMain belongs to which creator) and webapps.mk, compiles the apps and,
# where two of them define the same global name, renames it per app (webren.mk): in one linked program the
# second would silently use the first one's.
import collections, os, re, subprocess, sys
apps = sys.argv[1].split(',')
src = os.path.abspath(sys.argv[2] if len(sys.argv) > 2 else os.path.expanduser('~/PumpkinOSweb/src'))
out = src + '/emscripten'
NM = os.path.expanduser('~/emsdk/upstream/bin/llvm-nm')
rows = []
for a in apps:
    mk = open(f'{src}/{a}/Makefile').read()
    srcs = re.search(r'^SOURCE\s*=\s*(.*)$', mk, re.M).group(1).split()
    cid = re.search(r'^APPID\s*=\s*(\S+)', mk, re.M).group(1)
    rows.append((a, srcs, cid))
mkout, objs, tab = ['-include webren.mk', ''], {}, []
c = ['#include <PalmOS.h>', 'typedef UInt32 (*PM)(UInt16, MemPtr, UInt16);']
for a, srcs, cid in rows:
    c.append(f'extern UInt32 {a}_PilotMain(UInt16, MemPtr, UInt16);')
    tab.append(f'  {{ 0x{int.from_bytes(cid.encode(), "big"):08x}, {a}_PilotMain }}, /* {cid} */')
    for s in srcs:
        o = f'web_{a}_{s[:-2]}.wasm'
        objs.setdefault(a, []).append(o)
        mkout.append(f'{o}: ../{a}/{s} $(wildcard webren.mk)\n\t@echo Compiling {a}/{s}\n\t@cd ../{a} && $(EM_CC) $(CFLAGS) -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration -Wno-incompatible-function-pointer-types -DPilotMain={a}_PilotMain $(REN_{a}) -c {s} -o ../emscripten/{o}\n')
c.append('extern UInt32 LauncherPilotMain(UInt16, MemPtr, UInt16);')
c.append('static struct { UInt32 creator; PM main; } table[] = {')
c += tab + ['  { 0x6c6e6368, LauncherPilotMain }, /* lnch */', '  { 0, 0 }\n};']
c.append('void *web_builtin_find(UInt32 creator) {\n  int i;\n  for (i = 0; table[i].creator; i++) if (table[i].creator == creator) return (void *)table[i].main;\n  return 0;\n}')
every = [o for a in objs for o in objs[a]]
open(f'{out}/webapps.c', 'w').write('\n'.join(c) + '\n')
open(f'{out}/webapps.mk', 'w').write('WEBOBJS=' + ' '.join(every) + '\n\n' + '\n'.join(mkout))
def build():
    subprocess.check_call(['make', '-s', 'OSNAME=Emscripten'] + every, cwd=out, stdout=subprocess.DEVNULL)
def defined(o):   # global names an object defines
    t = subprocess.check_output([NM, '--defined-only', '--extern-only', f'{out}/{o}'], text=True)
    return {l.split()[-1] for l in t.splitlines() if l.split()}
if os.path.exists(f'{out}/webren.mk'): os.remove(f'{out}/webren.mk')
for o in every:
    if os.path.exists(f'{out}/{o}'): os.remove(f'{out}/{o}')
build()
names = {a: set().union(*(defined(o) for o in objs[a])) for a in objs}
count = collections.Counter(n for s in names.values() for n in s)
dup = {n for n, k in count.items() if k > 1}
open(f'{out}/webren.mk', 'w').write(''.join(f'REN_{a}=' + ' '.join(f'-D{n}={a}_{n}' for n in sorted(names[a] & dup)) + '\n' for a in objs))
for o in every: os.remove(f'{out}/{o}')
build()
left = collections.Counter(n for a in objs for n in set().union(*(defined(o) for o in objs[a])))
print(len(apps), 'apps,', len(every), 'objects,', len(dup), 'shared names renamed,', sum(1 for k in left.values() if k > 1), 'left')
