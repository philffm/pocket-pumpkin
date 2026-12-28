# gendata.py <out dir>: what Shelf in the browser build installs from. Writes <out>/PALM/Shelf/store/ (the store's
# files), index.txt (store/index.txt without what has no code here) and PALM/System/info. Copy <out>/PALM into
# src/emscripten/vfs/app_card/ before linking. The page (docs/demo/index.html) answers Shelf in shelf.sh's place.
import os, shutil, sys
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
NOT_HERE = {'puzzles', 'vexed', 'unicode',   # no source in apps/, and a plug-in the browser build has no loader for
            # not linked into the page: they need a node, a server, an AI or the Create runtime, which the browser lacks
            'mesh', 'bluesky', 'listen', 'offgrid', 'create', 'coffee-tally', 'games'}
shelf = os.path.join(sys.argv[1], 'PALM', 'Shelf')
os.makedirs(os.path.join(shelf, 'store'), exist_ok=True)
os.makedirs(os.path.join(sys.argv[1], 'PALM', 'System'), exist_ok=True)
lines = []
for l in open(os.path.join(root, 'store', 'index.txt'), encoding='utf-8').read().splitlines():
    f = l.split('|')
    if l.startswith('#') or len(f) < 8 or f[0] in NOT_HERE: continue
    lines.append(l)
    for name in f[4].split(','): shutil.copy(os.path.join(root, 'store', 'apps', name), os.path.join(shelf, 'store', name))
open(os.path.join(shelf, 'index.txt'), 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
version = open(os.path.join(root, 'dist', 'latest.txt')).readline().split()[1]
open(os.path.join(sys.argv[1], 'PALM', 'System', 'info'), 'w').write('version ' + version + '\n')
print(len(lines), 'apps in the browser store')
