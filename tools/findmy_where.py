#!/usr/bin/env python3
"""Where was my Kindle last seen? For the Find My app (apps/FindMy).

usage: findmy_where.py [folder]     folder: where accessory.json is (default: the current one)

Needs FindMy.py (pip install findmy; Python 3.10 to 3.14). Asks for your Apple Account and the two-factor code
once; the password is not saved. The folder then holds account.json (the sign-in), anisette.bin (Apple's library,
fetched by FindMy.py on the first run) and accessory.state.json. All are private: they stay readable by you only.
"""
import getpass, os, sys

from findmy import AppleAccount, FindMyAccessory, LocalAnisetteProvider, LoginState

os.umask(0o077)
folder = sys.argv[1] if len(sys.argv) > 1 else '.'
key, state, session, libs = (os.path.join(folder, n) for n in ('accessory.json', 'accessory.state.json', 'account.json', 'anisette.bin'))
if not os.path.exists(key):
    sys.exit('No accessory.json in %s' % os.path.abspath(folder))
tracker = FindMyAccessory.from_json(state if os.path.exists(state) else key)

if os.path.exists(session):
    account = AppleAccount.from_json(session, anisette_libs_path=libs)
else:
    account = AppleAccount(LocalAnisetteProvider(libs_path=libs))
    email, password = input('Apple Account (email): '), getpass.getpass('Password (not shown, not saved): ')
    try:
        step = account.login(email, password)
    except KeyError as e:
        if e.args != ('ptm',):
            raise
        sys.exit('Apple refused to register this computer, before your password was sent. A known fault of FindMy.py since\n'
                 'late November 2026: https://github.com/malmeloo/FindMy.py/issues/286')
    if step == LoginState.REQUIRE_2FA:
        ways = account.get_2fa_methods()
        for i, way in enumerate(ways):
            print('  %d  %s' % (i, getattr(way, 'phone_number', None) or 'code on your Apple devices'))
        way = ways[int(input('Send the code how? ') or 0)]
        way.request()
        step = way.submit(input('Code: '))
    if step != LoginState.LOGGED_IN:
        sys.exit('Not signed in: %s' % step)
    account.to_json(session)

seen = account.fetch_location(tracker)
tracker.to_json(state)
account.to_json(session)
if not seen:
    sys.exit('No reports yet. The Kindle must be on, with Find My switched on, near Apple devices; the first can take half an hour.')
print('Last seen %s, within about %d m' % (seen.timestamp.astimezone().strftime('%d %b %H:%M'), seen.horizontal_accuracy))
print('https://www.openstreetmap.org/?mlat=%.5f&mlon=%.5f#map=16/%.5f/%.5f' % ((seen.latitude, seen.longitude) * 2))
