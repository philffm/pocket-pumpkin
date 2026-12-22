#!/usr/bin/env python3
"""A stand-in for the Wikipedia API in tools/library_test.sh: answers /<lang>.<site>/api.php on 127.0.0.1:PORT.
  prop=extracts      a short made-up article; titles starting with "Nope" are missing; "Hypothermy" is a redirect
                     to "Hypothermia"; titles starting with "Down" give HTTP 500 (no answer)
  prop=categories... categories, links and the Wikidata item
  action=parse       section 0 without an infobox
Every question is logged as "lang<TAB>what<TAB>title" to LOG.
Run: python3 -I mock.py PORT LOG"""
import http.server, json, sys, urllib.parse

LOG = sys.argv[2]


class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def answer(self, code, obj):
        data = json.dumps(obj).encode()
        self.send_response(code)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        u = urllib.parse.urlparse(self.path)
        q = dict(urllib.parse.parse_qsl(u.query))
        lang = u.path.strip('/').split('.')[0]
        title = q.get('titles') or q.get('page') or q.get('srsearch') or ''
        what = 'parse' if q.get('action') == 'parse' else 'extract' if q.get('prop') == 'extracts' else 'meta' if 'prop' in q else 'other'
        with open(LOG, 'a', encoding='utf-8') as f:
            f.write(f'{lang}\t{what}\t{title}\n')
        if title.startswith('Down'):
            self.answer(500, {})
            return
        real = 'Hypothermia' if title == 'Hypothermy' else title
        if what == 'parse':
            self.answer(200, {'parse': {'title': real, 'text': {'*': '<p>No infobox here.</p>'}}})
        elif title.startswith('Nope'):
            self.answer(200, {'query': {'pages': {'-1': {'ns': 0, 'title': title, 'missing': ''}}}})
        elif what == 'extract':
            text = f'{real} is an article for the test.\n\n== Use ==\n' + ('Some words about it. ' * 40) + '\n'
            self.answer(200, {'query': {'pages': {'7': {'pageid': 7, 'ns': 0, 'title': real, 'extract': text}}}})
        else:
            self.answer(200, {'query': {'pages': {'7': {'pageid': 7, 'ns': 0, 'title': real,
                                                        'pageprops': {'wikibase_item': 'Q7'},
                                                        'categories': [{'ns': 14, 'title': 'Category:Survival'}],
                                                        'links': [{'ns': 0, 'title': 'First aid'}]}}}})


http.server.ThreadingHTTPServer(('127.0.0.1', int(sys.argv[1])), H).serve_forever()
