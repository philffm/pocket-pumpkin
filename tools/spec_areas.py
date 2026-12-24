"""Which area a design board belongs to, for docs/spec/ (and as the proposal for the canvas pages).

The canvas pages grew in the order the work happened; the areas here are what a reader looks for: one area per thing a person
uses. area_of(canvas_page_name, board_title) returns the area; the first matching rule wins, the page decides otherwise.
"""
import re

AREAS = [  # in the order of the index
    ('Start and first run', 'Boot animation, the intro, the setup wizard, the cover and the mascots'),
    ('Home, lock screen and widgets', 'What you see when you pick the Kindle up: launcher, lock screen, weather, widgets, sleep'),
    ('System, settings and keyboard', 'Settings, quick settings, reset, the keyboard and its shortcuts, switching apps'),
    ('Search and design rules', 'How search finds things, and the patterns, tokens and principles every screen follows'),
    ('Accounts and sync', 'Nextcloud and other accounts, storage, Deck'),
    ('Shelf, store and updates', 'Getting apps and updating the system'),
    ('Reading and books', 'Reader, highlights, dictionary, the Kaivou library'),
    ('Audio, voice and phone', 'Listen (radio, podcasts, library), alarms, Bluetooth, voice memos, the Phone'),
    ('Games', 'The game hub, multiplayer, Mainhattan, Office sim'),
    ('Family', 'Today for everyone, lists, eating, the family book'),
    ('On the road', 'Offgrid, departures, the travel card, almanac'),
    ('Connected apps', 'Mastodon, RSS, ntfy, Home Assistant, shopping, tasks, the Claude app'),
    ('Mesh and messages', 'Meshtastic and MeshCore over Wi-Fi'),
    ('Calendar and contacts', 'Date Book and Address Book'),
    ('Tools', 'Calculator, clock and timers, expenses, notes'),
    ('Safety and privacy', 'Body (first aid), emergency card, encryption'),
    ('Share and screen', 'Beam to Palm, the screen in a browser'),
    ('Archive', 'Ideas that were dropped, kept for the record'),
]

# (page regex or None, title regex, area): first match wins
RULES = [
    (None, r'^(Body \d|Emergency \d)', 'Safety and privacy'),
    (None, r'Turn it on \(Home|Choose a passphrase|Repeat, and the warning|Encrypting|Unlock at start|Wrong passphrase|^\d+ · Unlocking|Settings when on', 'Safety and privacy'),
    (None, r'^Highlights', 'Reading and books'),
    (None, r'^\d+\s*·?\s*(Library|Radio|Podcast|One podcast|Add podcast|Now playing|Source menu)|headphones', 'Audio, voice and phone'),
    (None, r'^(Messages|A channel|Nodes|Set up)$', 'Mesh and messages'),
    (None, r'^(Mainhattan|Office sim|Character)', 'Games'),
    (None, r'^(Claude app)', 'Connected apps'),
    (None, r'^(Level display|Shortcuts|Alt-Tab|Reset)', 'System, settings and keyboard'),
    (None, r'^(Sleep)', 'Home, lock screen and widgets'),
    (None, r'^(Travel card|Almanac|Departures)', 'On the road'),
    (None, r'^(Book \d|Eat \d|Family)', 'Family'),
    (None, r'^(Address Book|Calendar|Contacts)', 'Calendar and contacts'),
    (None, r'^(Launcher|Lock [A-C])', 'Home, lock screen and widgets'),
    (None, r'^(Nextcloud preferences|Deck)', 'Accounts and sync'),
    ('Palm OS, redirected', r'(Variant|In an app|Everywhere|feed the search)', 'Search and design rules'),
    ('Palm OS, redirected', r'^(Settings top|Accessibility|Keyboard page|Touch size|Quick settings|One screen|About this device|Toggle row)', 'System, settings and keyboard'),
    ('Palm OS, redirected', r'.', 'Search and design rules'),
    ('Shipped: what made it in', r'^What made it in', 'Start and first run'),
]
PAGES = {
    'Palm native': 'Calendar and contacts', 'On the Kindle': 'Home, lock screen and widgets', 'Kaivo look': 'Reading and books',
    'New apps': 'Games', 'Boot animation': 'Start and first run', 'Intro, 90s office': 'Start and first run',
    'Tools (offline)': 'Tools', 'Beam and Send to Palm': 'Share and screen', 'Keyboard': 'System, settings and keyboard',
    'Weather and quote': 'Home, lock screen and widgets', 'Setup wizard': 'Start and first run',
    'App Shelf, store and updates': 'Shelf, store and updates', 'FOSS apps': 'Connected apps', 'Deck, again': 'Accounts and sync',
    'Games': 'Games', 'Audio, Music and Podcasts': 'Audio, voice and phone', 'Phone': 'Audio, voice and phone',
    'Account setup': 'Accounts and sync', 'Kaivou on Palm': 'Reading and books', 'System and Settings': 'System, settings and keyboard',
    'Offgrid': 'On the road', 'Screen link': 'Share and screen', 'Widgets': 'Home, lock screen and widgets',
    'Reader: Aa': 'Reading and books', 'Family, sleep screen, Alt-Tab': 'Family', 'Voice memos': 'Audio, voice and phone',
    'Multiplayer games': 'Games', 'Archive (scrapyard)': 'Archive',
}
# in a mixed page a few titles belong to a tool or app of their own
RULES_TOOLS = [(r'^(Calculator|Clock|Expense|Note Pad)', 'Tools'), (r'^Dictionary', 'Reading and books')]


def area_of(page, title):
    t = re.sub(r'^[\u2713\u25d0]\s*', '', title).strip()
    for pg, rx, area in RULES:
        if (pg is None or pg == page) and re.search(rx, t):
            return area
    if page == 'Tools (offline)':
        for rx, area in RULES_TOOLS:
            if re.search(rx, t): return area
    if page == 'FOSS apps':
        if re.match(r'^Music', t): return 'Audio, voice and phone'
        if re.match(r'^Departures', t): return 'On the road'
    if page == 'Archive (scrapyard)': return 'Archive'
    if page in PAGES: return PAGES[page]
    return 'Archive' if page.startswith('Archive') else page


if __name__ == '__main__':   # python3 tools/spec_areas.py canvas.json: the counts per area and the boards that fall through
    import json, sys, collections
    c = json.load(open(sys.argv[1], encoding='utf-8'))
    pages = {p['id']: p['name'] for p in c['pages']}
    names = [a for a, _ in AREAS]
    n = collections.Counter(); loose = []
    for fn, b in c['boards'].items():
        a = area_of(pages[b['page']], b['title']); n[a] += 1
        if a not in names: loose.append((pages[b['page']], b['title'][:50]))
    for a in names: print('%3d  %s' % (n[a], a))
    print('not in any area:', loose[:10])
