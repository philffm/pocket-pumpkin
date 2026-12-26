#!/usr/bin/env python3
"""spec_components.py: the component reference under docs/spec/system/.

    python3 tools/spec_components.py          write the pages
    python3 tools/spec_components.py --check  write nothing; fail when a file has no group or no description, or a page is out of date

One page per group, one entry per source file git knows. The text of an entry is the file's own header comment, so the code stays the
place where it is written. Files that cannot carry one (patches, data headers, small tools) are described in EXTRA below.
README.md in the same folder is written by hand and is not touched.
"""
import fnmatch
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = 'docs/spec/system'
P = 'pumpkinos-kindle/'

# (page, title, one line, patterns). The first group that matches a file takes it.
GROUPS = [
    ('boot-and-power', 'Start, stop and power', 'How Palm OS starts on the Kindle, sleeps, wakes, locks and hands the device back.',
     [P + n for n in ('run.sh', 'kual.sh', 'bootui/*', 'quiet.sh', 'quiet.h', 'power.sh', 'bedtime.sh', 'alarm.sh', 'pause.sh', 'reset.sh', 'usb.sh',
                      'usbwatch.sh', 'device.sh', 'devices/*', 'watch.sh', 'monitor.sh', 'scriptlets/*')] + ['pkg_run.sh', 'kual/*']),
    ('screen-and-input', 'Screen, touch, keyboard and Bluetooth', 'What draws on the panel and what reads fingers, keys and headsets.',
     [P + n for n in ('libkindle/*', 'libkindlesim/*', 'kbd/*', 'dockgen/*', 'bluetooth/*', 'keyboard.sh', 'keyboard.lua', 'kbt.sh', 'sounds/*', 'btvoice.sh',
                      'pumpkin_kindle.lua', 'pumpkin_sim.lua', 'emoji*')] + ['tools/kbt/*', 'tools/btmic/*', 'tools/btbuttons.sh', 'tools/btsnoop*']),
    ('os-changes', 'Changes to PumpkinOS', 'Patches to the Palm OS reimplementation underneath, applied at build time.', [P + '*.patch']),
    ('storage-and-safety', 'Encryption, secrets and certificates', 'The vault, private files and how servers are checked.',
     [P + n for n in ('vault/*', 'private.sh', 'tlsget.sh', 'syncconf.sh')]),
    ('accounts-and-services', 'Accounts, sync and online services', 'Helpers that talk to servers for the apps.',
     [P + n for n in ('accounts.sh', 'mail.sh', 'mail.lua', 'mastodon*', 'bluesky*', 'rss.sh', 'rss.lua', 'readlater*', 'kaivo*', 'claude.sh', 'ha.sh',
                      'wifi.sh', 'weather.sh', 'games.sh', 'games/*', 'phone.sh', 'message.sh', 'share.sh', 'screen.sh', 'screen/*', 'cast.*', 'ride*', 'ride/*')]
     + ['apps/NCSync/*.sh', 'bridge/*', 'pumpkinos-kindle/lib/*']),
    ('media-and-reading', 'Sound, books and reference', 'Playback, the library, dictionaries and the wiki.',
     [P + n for n in ('audio.sh', 'mpd.sh', 'listen.*', 'books.*', 'booktext.*', 'pdftext.lua', 'dict.sh', 'wiki.*', 'highlights.sh', 'survival-*')]
     + ['tools/dictbuild/*', 'tools/audio*']),
    ('maps-and-travel', 'Maps, transit, offgrid and mesh', 'Offline map packs, live transit, routing and radio nodes.',
     [P + n for n in ('maps.sh', 'departures.*', 'route.sh', 'offgrid.sh', 'mesh.sh')]
     + ['tools/mapbuild/*', 'tools/osmpack/*', 'tools/route/*', 'tools/mesh/*']),
    ('shelf-and-updates', 'App Shelf, updates and own apps', 'How apps and releases reach a device.',
     [P + n for n in ('shelf.sh', 'release.py', 'create.sh', 'create.lua')] + ['store/*.py', 'community/*', 'fetch-sources.sh', 'apps/Create/*.lua', 'apps/Create/examples/*']),
    ('shared-code', 'Code the apps share', 'Headers in apps/ that several apps include.', ['apps/*.h', 'apps/*.py']),
    ('apps', 'Apps', 'One entry for each Palm app, then its own modules.', ['apps/*/*.c']),
    ('tools-and-tests', 'Tools and tests', 'Host tests, mock servers and generators.', ['tools/*', 'web-demo/*', 'apps/*/test/*', 'apps/*/tools/*']),
]
CODE = re.compile(r'\.(sh|lua|py|c|h|patch|awk|go)$')
SKIP = re.compile(r'(_img\.h|_hi2?\.h|_lut\.h|/font\w*\.h|resource\.h|wx_icons\.h|\.min\.|/lib/json\.lua$)')

EXTRA = {
    'crashtrace.patch': 'A crash leaves the call stack and the code mappings in crash.log.',
    'homekey.patch': 'Several Home presses no longer quit Palm OS; crashes leave more behind.',
    'kbdbar.patch': 'With a real keyboard connected, typing shows only a slim bar; light keys; Tab on Home.',
    'kbdclosed.patch': 'The on-screen keyboard is closed at start unless asked for (Accessibility).',
    'kbdfit.patch': 'The keyboard strip is stretched across the whole screen; wider keys.',
    'kbdhid.patch': 'Key presses from a Bluetooth keyboard and the power button reach Palm OS.',
    'kbdhold.patch': 'How long a key is held before its variants show (PALM/holdms).',
    'kbdholdnear.patch': 'The variants of a held key open above that key.',
    'kbdrepeat.patch': 'A held delete key repeats.',
    'keyfx.patch': 'Feedback on the key under the pen, switched by PALM/keyfx.',
    'keyfxdefault.patch': 'The outline is the default key feedback.',
    'keyoutline.patch': 'Key press shown as an outline, an inverted key or nothing (System menu).',
    'keys.patch': 'Holding Cmd or the Windows key shows the shortcuts sheet.',
    'landdock.patch': 'The dock on a screen turned on its side.',
    'lefthand.patch': 'Mirrored dock for the left hand (PALM/lefthand).',
    'menutouch.patch': 'Pull-down menu rows tall enough for a finger.',
    'pagekeys.patch': 'Tall page keys in the gap of the split dock row.',
    'pixelstyle.patch': 'Sharp pixel style: a taller app area and screen.',
    'pumpkinos-kindle.patch': 'The base: Palm input area at panel width, collapsible Graffiti, inverted for e-ink, simulator, database fixes.',
    'puzzles.patch': 'Window bounds are right whatever coordinate system the caller uses (fixes Puzzles).',
    'readbar.patch': 'A slim bar in place of the dock while a book is open.',
    'rotate.patch': 'The picture can be turned by 90, 180 or 270 degrees (PALM/rotate).',
    'sharpalt.patch': 'Sharp keyboard: one picture per page at the panel resolution.',
    'sharpkbd.patch': 'libkindle draws panel-resolution keyboard textures one to one.',
    'shortcuts.patch': 'Shortcuts on a real keyboard; copy and paste.',
    'splitrow.patch': 'Split icon row at the full dock width.',
    'pkg_run.sh': 'The Lua start script of the package: the logical Palm screen, scaled by a whole factor to fill the panel.',
    'tools/btmic/btstack_config.h': 'BTstack build settings for the microphone experiment.',
    'apps/Intro/tools/stills.py': 'Cuts the still pictures of the intro from a video.',
    'apps/Listen/mpdview.h': 'Listen: the Speakers view, a remote for MPD.',
    'apps/NCSync/debug.h': 'Debug macros for the sync app.',
    'apps/Graffiti/test/test_grail.c': 'Host test: feeds pen strokes into the Graffiti recogniser.',
    'apps/Graffiti/test/run.sh': 'Checks every Graffiti stroke against the recogniser of PumpkinOS.',
    'tools/calc_test.c': 'Host test of the calculator logic.',
    'tools/iconset/pack.py': 'Packs the icon set into one picture.',
    'tools/iconset/render_sheets.py': 'Renders preview sheets of the icons.',
    'tools/mainhattan_art/chars.py': 'Draws the characters of the Mainhattan game.',
    'tools/mainhattan_art/lib.py': 'Small drawing library for the Mainhattan art.',
    'tools/mainhattan_art/scenes.py': 'Draws the scenes of the Mainhattan game.',
    'apps/Create/examples/hostile.lua': 'Test app for the Create sandbox: things a bad generation might try.',
    'apps/Create/examples/tally.lua': 'Example app for Create: a tally counter.',
    'web-demo/pumpkinos-web.patch': 'Changes to PumpkinOS for the WebAssembly demo in the browser.',
    'apps/appmain.h': 'The entry point and event loop shared by the small games.',
    'apps/common.h': 'Small drawing and file helpers shared by the older apps.',
    'apps/ktokens.h': 'Sizes and spacing of the design language, as constants (design/tokens.json).',
    P + 'emoji.awk': 'Replaces emoji in text by the codes the Palm fonts can draw.',
    P + 'emoji_pic.lua': 'Turns emoji into small pictures for the Palm screen.',
    P + 'release.py': 'Builds a release: the package, latest.txt and the store entries.',
    P + 'ride/navstate.lua': 'Keeps the navigation state the Ride app shows.',
    P + 'sounds/gen_sounds.py': 'Makes the short system sounds.',
    P + 'bootui/gen_font.py': 'Makes the boot screen font header.',
    P + 'vault/gen_font.py': 'Makes the passphrase screen font header.',
    'apps/Bluesky/game.c': 'Bluesky: the app logic.',
    'apps/FourRow/game.c': 'Four in a row: rules and drawing.',
    'apps/LightsOut/game.c': 'Lights Out: rules and drawing.',
    'apps/T2048/game.c': '2048: rules and drawing.',
    'apps/Cards/cards_test.c': 'Host test of the Cards logic.',
    'apps/Family/test_famsync.c': 'Host test of the Family merge.',
    'apps/MentalMath/mathtest.c': 'Host test of the Mental Math logic.',
    'apps/Type/typetest.c': 'Host test of the Type logic.',
    'tools/btmic/cvsd_decode.py': 'Decodes headset microphone audio from a capture.',
    'tools/dictbuild/build.sh': 'Builds the dictionary converter for the Kindle.',
    'tools/kbt/build.sh': 'Builds the Bluetooth program.',
    'tools/mesh/build.sh': 'Builds the mesh daemon.',
    'tools/route/build.sh': 'Builds the router.',
    'tools/mesh/fake_node.py': 'A stand-in mesh radio for tests.',
    'tools/kaivo-mock/serve.py': 'A stand-in Kaivou server for tests.',
    'tools/kaivo-mock/make_place.py': 'Makes test data for the Kaivou mock.',
    'tools/listen-mock/mock.py': 'Stand-in radio and podcast servers for tests.',
    'tools/maps-mock/mock.py': 'A stand-in map server for tests.',
    'tools/wiki-mock/mock.py': 'A stand-in Wikipedia for tests.',
    'tools/mailtest/fake_mail_server.py': 'A stand-in IMAP and SMTP server for tests.',
    'tools/osmpack/osmpack.py': 'Turns OpenStreetMap data into an offline map pack.',
    'tools/osmpack/graph.py': 'Builds the road graph of a map pack for routing.',
    'tools/osmpack/make_catalog.py': 'Writes the list of map packs that can be downloaded.',
}


def header(path):
    """The comment at the top of a file, as running text."""
    lines = open(os.path.join(ROOT, path), encoding='utf-8', errors='replace').read().split('\n')
    if lines and lines[0].startswith('#!'):
        lines = lines[1:]
    hash_ok = not path.endswith(('.c', '.h', '.go'))
    out, block = [], False
    for line in lines[:90]:
        s = line.strip()
        if block or s.startswith('/*'):
            block = '*/' not in s
            s = re.sub(r'^/\*+|\*+/$|^\*+', '', s)
        elif s.startswith('//'):
            s = s[2:]
        elif hash_ok and s.startswith('#'):
            s = s[1:]
        elif hash_ok and s.startswith('--') and path.endswith('.lua'):
            s = s[2:]
        elif path.endswith('.py') and s.startswith('"""'):
            if out:
                break
            body = [s[3:]]
            if not (len(s) > 5 and s.endswith('"""')):
                for more in lines[lines.index(line) + 1:]:
                    body.append(more)
                    if '"""' in more:
                        break
            return [b.replace('"""', '').rstrip() for b in body]
        elif not s and not out:
            continue
        else:
            break
        out.append(s.rstrip())
    return out


def entry(path):
    name = path[len(P):] if path.startswith(P) else path
    given = EXTRA.get(path) or (EXTRA.get(os.path.basename(path)) if path.startswith(P) and path.endswith('.patch') else None)
    lines = [] if path.endswith('.patch') or (given and path.endswith(('.py', '.h', '.c', '.lua', '.sh')) and len(header(path)) < 2) else header(path)
    while lines and not lines[0].strip():
        lines.pop(0)
    while lines and not lines[-1].strip():
        lines.pop()
    if given and len(lines) < 2:
        return '## %s\n\n`%s`\n\n%s\n' % (name, path, given)
    if not lines:
        return None
    base = min(len(x) - len(x.lstrip()) for x in lines if x.strip())
    text = '\n'.join(x[base:] for x in lines).replace('```', "'''")
    return '## %s\n\n`%s`\n\n```text\n%s\n```\n' % (name, path, text)


def main():
    check = '--check' in sys.argv
    files = subprocess.check_output(['git', 'ls-files', '--cached', '--others', '--exclude-standard'], cwd=ROOT).decode().split('\n')
    files = [f for f in files if CODE.search(f) and not SKIP.search(f) and os.path.isfile(os.path.join(ROOT, f))]
    files = [f for f in files if not f.startswith(('docs/', 'design/', 'store/apps/', 'dist/'))]
    taken, pages, problems = set(), {}, []
    for page, title, about, pats in GROUPS:
        mine = sorted(f for f in files if f not in taken and any(fnmatch.fnmatch(f, p) for p in pats))
        taken.update(mine)
        if page == 'apps':   # the file named after the app first
            mine.sort(key=lambda f: (f.split('/')[1].lower(), os.path.basename(f)[:-2].lower() != f.split('/')[1].lower(), f))
        entries = []
        for f in mine:
            e = entry(f)
            if e is None:
                problems.append('no description: ' + f)
            else:
                entries.append(e)
        pages[page] = '# %s\n\n%s\n\nMade by `tools/spec_components.py` from the header comments of the files; change the text there.\n\n%s' % (title, about, '\n'.join(entries))
    problems += ['in no group: ' + f for f in files if f not in taken]
    out = os.path.join(ROOT, OUT)
    os.makedirs(out, exist_ok=True)
    for page, text in pages.items():
        path = os.path.join(out, page + '.md')
        old = open(path, encoding='utf-8').read() if os.path.exists(path) else ''
        if old != text:
            if check:
                problems.append('out of date: %s/%s.md' % (OUT, page))
            else:
                open(path, 'w', encoding='utf-8').write(text)
    for p in problems:
        print(p)
    print('%d files in %d pages, %d problems' % (len(taken), len(pages), len(problems)))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
