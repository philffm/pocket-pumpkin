#!/usr/bin/env python3
"""release.py STAGING [REPO]: build the Kindle package and the update file for the System app.

STAGING is the folder holding pumpkin/ and extensions/ (see docs/BUILDING.md). The version and the
"What's new" lines come from the first section of CHANGELOG.md ("## 0.28: title" and its "- " lines).
Writes pumpkin/VERSION, dist/pumpkin-kindle-armhf.tar.gz and dist/latest.txt:

  version 0.28
  file pumpkin-kindle-armhf.tar.gz
  size 2345678
  sha256 ...
  - What changed, one line each
"""
import hashlib, os, re, shutil, subprocess, sys

staging = sys.argv[1]
repo = sys.argv[2] if len(sys.argv) > 2 and not sys.argv[2].startswith('--') else os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
log = open(os.path.join(repo, 'CHANGELOG.md'), encoding='utf-8').read().splitlines()
heads = [i for i, l in enumerate(log) if l.startswith('## ')]
m = re.match(r'## ([0-9][0-9.]*)', log[heads[0]])
if not m: sys.exit(f'release.py: the top section of CHANGELOG.md is "{log[heads[0]]}", not a number: it is the next release. Name it "## X.Y: title" (minor for a feature, patch for a fix) to cut it, see docs/VERSIONING.md')
version = m.group(1)
section = log[heads[0] + 1:heads[1] if len(heads) > 1 else len(log)]


def plain(t):  # markdown to the Palm screen: no stars, backticks or links; Windows-1252 at most
    t = re.sub(r'\[([^\]]*)\]\([^)]*\)', r'\1', t)
    t = t.replace('**', '').replace('`', '').replace('▸', '>').replace('→', '->').replace('—', '-').replace('–', '-')
    t = t.replace('’', "'").replace('“', '"').replace('”', '"')
    s = t.split('. ')   # the first two sentences (one when they are long): the What's new page of System shows them
    t = '. '.join(s[:2]) if len('. '.join(s[:2])) <= 330 else s[0]
    t = t.rstrip('.')
    return t.encode('cp1252', 'replace').decode('cp1252')


notes = [plain(l[2:]) for l in section if l.startswith('- ')][:8]
def vkey(v): return [int(x) for x in v.split('.')]
try: old = re.search(r'^version (\S+)', open(os.path.join(repo, 'dist', 'latest.txt'), encoding='cp1252').read(), re.M).group(1)
except Exception: old = '0'
if vkey(version) <= vkey(old) and '--force' not in sys.argv:   # a Kindle on the old number would never see the same one again
    sys.exit(f'release.py: {version} is not higher than {old} (dist/latest.txt); raise the version in CHANGELOG.md or use --force')
# The cadence rule (docs/VERSIONING.md): a new number at most once in MINGAP hours after the last one that was published
# (origin/main), unless --urgent (a crash, lost data, a broken start: say so in the CHANGELOG title). The same number again
# (a rebuild before it is pushed) is not a new release.
MINGAP = 20
def git(*a):
    try: return subprocess.run(['git', '-C', repo] + list(a), capture_output=True, text=True, timeout=20).stdout.strip()
    except Exception: return ''
pub = re.search(r'^version (\S+)', git('show', 'origin/main:dist/latest.txt'), re.M)
when = git('log', '-1', '--format=%ct', 'origin/main', '--', 'dist/latest.txt')
if pub and when.isdigit() and pub.group(1) != version and '--urgent' not in sys.argv:
    import time
    hours = (time.time() - int(when)) / 3600
    if hours < MINGAP:
        sys.exit(f'release.py: {pub.group(1)} went out {hours:.1f} hours ago; the next number waits until {MINGAP} hours have passed '
                 f'(collect the changes under "## Next" in CHANGELOG.md), or use --urgent for a fix to a crash, lost data or a broken start')
# The staging folder must hang together, before anything is written (1.8 shipped a new System app in base/ only, and
# updates install the copy in vfs/app_install/):
pp = os.path.join(staging, 'pumpkin')
def read(*f):
    with open(os.path.join(pp, *f), 'rb') as h: return h.read()
wrong = []
base = os.path.join(pp, 'base')
for n in sorted(os.listdir(base)) if os.path.isdir(base) else []:
    if os.path.exists(os.path.join(pp, 'vfs', 'app_install', n)) and read('base', n) != read('vfs', 'app_install', n):
        wrong.append(f'base/{n} and vfs/app_install/{n} differ')
if os.path.exists(os.path.join(pp, 'run.sh')):   # what run.sh reads in must come with it
    for n in sorted(set(re.findall(rb'(?:^|[;&|{]|then)\s*\. (?:\./|"\$P/)([A-Za-z0-9_./-]+\.sh)', read('run.sh'), re.M))):
        if not os.path.exists(os.path.join(pp, n.decode())): wrong.append(f'run.sh reads {n.decode()}, which is missing')
if wrong: sys.exit('release.py: the staging folder is not consistent:\n  ' + '\n  '.join(wrong))
# what differs from the repository is only listed: it is meant when a change waits for its binary
differ = [n for n in sorted(os.listdir(os.path.join(repo, 'pumpkinos-kindle'))) if n.endswith(('.sh', '.lua'))
          and os.path.exists(os.path.join(pp, n)) and read(n) != open(os.path.join(repo, 'pumpkinos-kindle', n), 'rb').read()]
if differ: print('release.py: not as in the repository:', ', '.join(differ))
open(os.path.join(staging, 'pumpkin', 'VERSION'), 'w').write(version + '\n')
name = 'pumpkin-kindle-armhf.tar.gz'
pkg = os.path.join(repo, 'dist', name)
# macOS tar writes extended attributes (com.apple.provenance) that the Kindle's busybox tar lists as files named ._pumpkin,
# ._extensions, pumpkin/._x: run.sh then rejects the package as "damaged or not ours". So: no attributes, no AppleDouble files.
subprocess.run(['xattr', '-rc', staging], check=False, stderr=subprocess.DEVNULL)
subprocess.run(['tar', 'czf', pkg, '--no-xattrs', '--no-mac-metadata', '-C', staging, 'pumpkin', 'extensions'], check=True,
               env=dict(os.environ, COPYFILE_DISABLE='1')) if sys.platform == 'darwin' else \
    subprocess.run(['tar', 'czf', pkg, '-C', staging, 'pumpkin', 'extensions'], check=True)
bad = subprocess.run(['sh', '-c', 'tar tzf "$0" | grep -Ev "^(pumpkin|extensions)(/|$)|/\\._"; tar tzf "$0" | grep -E "(^|/)\\._"', pkg], capture_output=True, text=True).stdout
if bad.strip(): sys.exit('release.py: the package lists entries the Kindle would refuse:\n' + bad[:400])
data = open(pkg, 'rb').read()
with open(os.path.join(repo, 'dist', 'latest.txt'), 'w', encoding='cp1252') as f:
    f.write(f'version {version}\nfile {name}\nsize {len(data)}\nsha256 {hashlib.sha256(data).hexdigest()}\n')
    for n in notes: f.write(f'- {n}\n')
print(f'{version}: {len(data)} bytes, {len(notes)} notes')
