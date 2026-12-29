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
open(os.path.join(sys.argv[1], 'PALM', 'System', 'info'), 'w').write('version ' + version + '\nwifi CONNECTED\nstorage 9.4\nssh off\n')
# what only a Kindle can report, made up: its Wi-Fi, battery and paired sound devices (documentation addresses)
def put(path, text):
    f = os.path.join(sys.argv[1], 'PALM', path)
    os.makedirs(os.path.dirname(f), exist_ok=True)
    open(f, 'w', encoding='latin-1').write(text)
put('battery', '76 0\n')
put('net', 'state online\nsignal 78\nssid Kiez WLAN\nip 192.0.2.23\nping 18\nrx 1048576\ntx 204800\nanswer \nradio 1\n')
put('dockrow', '')   # the one-row dock, the default
put('dockrow.default', '')
put('Wifi/state', 'now|Kiez WLAN|192.0.2.23|4\nn|1|1|Kiez WLAN\nn|2|0|Cafe Testkiez\n')
put('Audio/bt', 'enabled 1\nconnected Kiez Buds\np|00:00:5E:00:53:01|Kiez Buds\np|00:00:5E:00:53:02|Kitchen Speaker\n')
put('Keyboard/state', 'tool|1\non|1\nstack|kbt\n'
    'a|00:00:5E:00:53:01|classic|Kiez Buds|1\na|00:00:5E:00:53:02|classic|Kitchen Speaker|0\n'
    'p|00:00:5E:00:53:03|le|Folding Keyboard|1\n'
    'xb|00:00:5E:00:53:01|82|0|78|0|54|1\nbat|00:00:5E:00:53:02|60\n')
print(len(lines), 'apps in the browser store')
