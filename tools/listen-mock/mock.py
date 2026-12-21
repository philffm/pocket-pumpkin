#!/usr/bin/env python3
"""A stand-in for the servers listen.sh talks to, for tools/listen_test.sh. All data is invented.

    python3 -I mock.py PORT

  radio-browser.info shape: GET /json/servers, /json/stations/search?name=|country=|language=|tag=, /json/url/<uuid>
  gpodder.net directory:    GET /search.json?q=
  podcast feeds:            GET /feeds/<name>.xml (slow, latin1, atom, big), /feeds/notafeed.xml, /media/<x>.mp3
  GPodderSync (Nextcloud):  /index.php/apps/gpoddersync/subscriptions, subscription_change/create, episode_action,
                            episode_action/create, with HTTP basic auth (user "tester", password "app-pass-123")
  for the test:             GET /mock/state (JSON: clicks, user agents seen, subscriptions, actions),
                            POST /mock/device (JSON {"add":[], "remove":[], "actions":[]}: another device syncs)
"""
import base64, json, sys, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse, parse_qs, unquote

USER, PASS = "tester", "app-pass-123"
lock = threading.Lock()
STATE = {"clicks": {}, "agents": [], "subs": {}, "actions": [], "clock": 1800000000, "auth_fail": 0, "posts": []}

STATIONS = [
    dict(stationuuid="11111111-aaaa-4bbb-8ccc-000000000001", name="Kiez Jazz Radio", url="http://example.org/kiezjazz.m3u",
         url_resolved="http://stream.example.org/kiezjazz-128.mp3", codec="MP3", bitrate=128, country="Germany", countrycode="DE",
         state="Berlin", language="german", tags="jazz,smooth jazz", hls=0, lastcheckok=1, clickcount=900),
    dict(stationuuid="11111111-aaaa-4bbb-8ccc-000000000002", name="Radio \u00d1and\u00fa Caf\u00e9 \u2013 Jazz", url="https://stream.example.org/nandu.aac",
         url_resolved="https://stream.example.org/nandu.aac", codec="AAC", bitrate=64, country="Spain", countrycode="ES",
         state="Val\u00e8ncia", language="spanish", tags="jazz", hls=0, lastcheckok=1, clickcount=800),
    dict(stationuuid="11111111-aaaa-4bbb-8ccc-000000000003", name="Lo-Fi \U0001F3A7 Jazz Beats | 24/7", url="https://stream.example.org/lofi.opus",
         url_resolved="https://stream.example.org/lofi.opus", codec="OPUS", bitrate=0, country="", countrycode="NL",
         state="", language="", tags="lofi,jazz", hls=0, lastcheckok=1, clickcount=700),
    dict(stationuuid="11111111-aaaa-4bbb-8ccc-000000000004", name="Jazz HLS Only", url="https://stream.example.org/hls/master.m3u8",
         url_resolved="https://stream.example.org/hls/master.m3u8", codec="AAC", bitrate=96, country="France", countrycode="FR",
         state="", language="french", tags="jazz", hls=1, lastcheckok=1, clickcount=600),
    dict(stationuuid="11111111-aaaa-4bbb-8ccc-000000000005", name="Broken Jazz", url="http://stream.example.org/broken.mp3",
         url_resolved="http://stream.example.org/broken.mp3", codec="MP3", bitrate=128, country="Austria", countrycode="AT",
         state="", language="german", tags="jazz", hls=0, lastcheckok=0, clickcount=500),
    dict(stationuuid="11111111-aaaa-4bbb-8ccc-000000000006", name="Jazz WMA Classic", url="http://stream.example.org/wma",
         url_resolved="http://stream.example.org/wma", codec="WMA", bitrate=64, country="Italy", countrycode="IT",
         state="", language="italian", tags="jazz", hls=0, lastcheckok=1, clickcount=400),
    dict(stationuuid="11111111-aaaa-4bbb-8ccc-000000000007", name="Nordsee Welle", url="http://stream.example.org/nordsee.ogg",
         url_resolved="http://stream.example.org/nordsee.ogg", codec="OGG", bitrate=160, country="Germany", countrycode="DE",
         state="Hamburg", language="german", tags="pop,news", hls=0, lastcheckok=1, clickcount=300),
]

FEED_SLOW = """<?xml version="1.0" encoding="UTF-8"?>
<rss version="2.0" xmlns:itunes="http://www.itunes.com/dtds/podcast-1.0.dtd">
<channel>
  <title>Slow Radio Testkiez</title>
  <link>https://example.org/slow</link>
  <image><title>not the title</title><url>https://example.org/slow.png</url></image>
  <itunes:author>Invented People</itunes:author>
  <item>
    <title><![CDATA[212 · Night trams & <quiet> streets]]></title>
    <guid isPermaLink="false">slow-212</guid>
    <pubDate>Sat, 12 Dec 2026 08:00:00 +0100</pubDate>
    <enclosure url="http://HOST/media/slow-212.mp3" length="1000" type="audio/mpeg"/>
    <itunes:duration>41:05</itunes:duration>
  </item>
  <item>
    <title>211 &#183; The last kiosk &amp; caf&#233;</title>
    <guid>slow-211</guid>
    <pubDate>Sat, 05 Dec 2026 08:00:00 GMT</pubDate>
    <enclosure type="audio/mpeg" url='http://HOST/media/slow-211.mp3' length="1000"></enclosure>
    <itunes:duration>2280</itunes:duration>
  </item>
  <item>
    <title>210 · Canal sounds 🚤</title>
    <pubDate>Sat, 28 Nov 2026 08:00:00 EST</pubDate>
    <enclosure url="http://HOST/media/slow%20210.mp3" length="1000" type="audio/mpeg"/>
    <itunes:duration>0:52:00</itunes:duration>
  </item>
  <item>
    <title>Bonus without audio</title>
    <guid>slow-bonus</guid>
    <pubDate>Sat, 21 Nov 2026 08:00:00 +0000</pubDate>
  </item>
</channel>
</rss>
"""

FEED_LATIN1 = """<?xml version="1.0" encoding="ISO-8859-1"?>
<rss version="2.0"><channel><title>Kleine Wissenschaft f\u00fcr \u00dcberall</title>
<item><title>M\u00f6wen und Gr\u00fc\u00dfe</title><guid>kw-2</guid><pubDate>Mon, 14 Dec 2026 06:00:00 +0100</pubDate>
<enclosure url="http://HOST/media/kw-2.mp3" type="audio/mpeg" length="10"/></item>
<item><title>Der \u00c4rger mit dem Wetter</title><guid>kw-1</guid><pubDate>Mon, 07 Dec 2026 06:00:00 +0100</pubDate>
<enclosure url="http://HOST/media/kw-1.mp3" type="audio/mpeg" length="10"/></item>
</channel></rss>
"""

FEED_ATOM = """<?xml version="1.0" encoding="utf-8"?>
<feed xmlns="http://www.w3.org/2005/Atom"><title>Deep Time Atom</title>
<entry><title>Rocks, slowly</title><id>urn:deep:2</id><published>2026-12-10T10:00:00Z</published>
<link rel="enclosure" href="http://HOST/media/deep-2.mp3" type="audio/mpeg"/></entry>
<entry><title>Ice</title><id>urn:deep:1</id><updated>2026-11-26T10:00:00+01:00</updated>
<link rel="alternate" href="http://HOST/deep/1"/><link rel="enclosure" href="http://HOST/media/deep-1.mp3"/></entry>
</feed>
"""


def big_feed():
    items = []
    for i in range(300, 0, -1):
        day = 1 + i % 28
        items.append(f"<item><title>Daily {i}</title><guid>kiez-{i}</guid><pubDate>Tue, {day:02d} Sep 2026 07:{i % 60:02d}:00 +0200</pubDate>"
                     f"<enclosure url=\"http://HOST/media/kiez-{i}.mp3\" type=\"audio/mpeg\"/><itunes:duration>{600 + i}</itunes:duration></item>")
    return "<?xml version=\"1.0\"?><rss><channel><title>The Kiez Hour</title>" + "".join(items) + "</channel></rss>"


class H(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def send(self, code, body, ctype="application/json"):
        if isinstance(body, (dict, list)):
            body = json.dumps(body)
        if isinstance(body, str):
            body = body.encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def authed(self):
        h = self.headers.get("Authorization", "")
        if not h.startswith("Basic "):
            return False
        try:
            u, p = base64.b64decode(h[6:]).decode("utf-8").split(":", 1)
        except Exception:
            return False
        return u == USER and p == PASS

    def tick(self):
        with lock:
            STATE["clock"] += 10
            return STATE["clock"]

    def do_GET(self):
        u = urlparse(self.path)
        q = {k: v[0] for k, v in parse_qs(u.query).items()}
        host = self.headers.get("Host", "127.0.0.1")
        p = u.path
        if not p.startswith("/mock/"):
            with lock:
                STATE["agents"].append(self.headers.get("User-Agent", ""))
        if p == "/json/servers":
            return self.send(200, [{"ip": "127.0.0.1", "name": "mock1.api.radio-browser.info"}])
        if p == "/json/stations/search":
            by = [k for k in ("name", "country", "language", "tag") if k in q]
            if not by:
                return self.send(200, [])
            k = by[0]
            w = q[k].lower()
            src = {"name": "name", "country": "country", "language": "language", "tag": "tags"}[k]
            out = [s for s in STATIONS if w in s[src].lower()]
            out.sort(key=lambda s: -s["clickcount"])
            return self.send(200, out[: int(q.get("limit", 100))])
        if p.startswith("/json/url/"):
            uuid = p[len("/json/url/"):]
            st = [s for s in STATIONS if s["stationuuid"] == uuid]
            if not st:
                return self.send(200, {"ok": False, "message": "did not find station with matching uuid", "stationuuid": uuid, "name": "", "url": ""})
            with lock:
                STATE["clicks"][uuid] = STATE["clicks"].get(uuid, 0) + 1
            return self.send(200, {"ok": True, "message": "retrieved station url", "stationuuid": uuid, "name": st[0]["name"], "url": st[0]["url_resolved"].replace(".mp3", "-today.mp3")})
        if p == "/search.json":
            w = q.get("q", "").lower()
            dirs = [
                {"url": f"http://{host}/feeds/slow.xml", "title": "Slow Radio Testkiez", "author": "Invented People", "description": "", "subscribers": 212, "logo_url": "", "website": "", "mygpo_link": ""},
                {"url": f"http://{host}/feeds/latin1.xml", "title": "Kleine Wissenschaft f\u00fcr \u00dcberall", "author": "", "description": "", "subscribers": 0, "logo_url": "", "website": "", "mygpo_link": ""},
                {"url": "ftp://example.org/not-http.xml", "title": "Not http", "author": "", "subscribers": 1},
            ]
            return self.send(200, [d for d in dirs if any(x in d["title"].lower() for x in w.split())])
        if p.startswith("/feeds/"):
            name = p[len("/feeds/"):]
            if name == "slow.xml":
                return self.send(200, FEED_SLOW.replace("HOST", host), "application/rss+xml")
            if name == "latin1.xml":
                return self.send(200, FEED_LATIN1.replace("HOST", host).encode("latin-1"), "application/rss+xml")
            if name == "atom.xml":
                return self.send(200, FEED_ATOM.replace("HOST", host), "application/atom+xml")
            if name == "big.xml":
                return self.send(200, big_feed().replace("HOST", host), "application/rss+xml")
            if name == "notafeed.xml":
                return self.send(200, "<html><body>Hello</body></html>", "text/html")
            return self.send(404, "no")
        if p.startswith("/media/"):
            return self.send(200, b"ID3" + b"\0" * 64, "audio/mpeg")
        if p == "/mock/state":
            with lock:
                return self.send(200, STATE)
        if p.startswith("/index.php/apps/gpoddersync/"):
            if not self.authed():
                with lock:
                    STATE["auth_fail"] += 1
                return self.send(401, {"message": "Current user is not logged in"})
            what = p[len("/index.php/apps/gpoddersync/"):]
            since = int(q.get("since", "0") or 0)
            now = self.tick()
            if what == "subscriptions":
                with lock:
                    add = [f for f, (on, t) in STATE["subs"].items() if on and t > since]
                    rem = [f for f, (on, t) in STATE["subs"].items() if not on and t > since]
                return self.send(200, {"add": add, "remove": rem, "timestamp": now})
            if what == "episode_action":
                with lock:
                    acts = [a for (t, a) in STATE["actions"] if t > since and (q.get("allActions") == "true" or a["action"].lower() == "play")]
                return self.send(200, {"actions": acts, "timestamp": now})
            return self.send(404, {"message": "no route"})
        self.send(404, "no")

    def do_POST(self):
        u = urlparse(self.path)
        n = int(self.headers.get("Content-Length", "0") or 0)
        raw = self.rfile.read(n)
        try:
            body = json.loads(raw.decode("utf-8")) if raw else None
        except Exception:
            return self.send(400, {"message": "bad json"})
        if u.path == "/mock/device":
            now = self.tick()
            with lock:
                for f in body.get("add", []):
                    STATE["subs"][f] = (True, now)
                for f in body.get("remove", []):
                    STATE["subs"][f] = (False, now)
                for a in body.get("actions", []):
                    STATE["actions"].append((now, a))
            return self.send(200, {"timestamp": now})
        if u.path.startswith("/index.php/apps/gpoddersync/"):
            if not self.authed():
                with lock:
                    STATE["auth_fail"] += 1
                return self.send(401, {"message": "Current user is not logged in"})
            what = u.path[len("/index.php/apps/gpoddersync/"):]
            now = self.tick()
            with lock:
                STATE["posts"].append({"what": what, "body": body})
            if what == "subscription_change/create":
                if not isinstance(body, dict):
                    return self.send(400, {"message": "bad body"})
                with lock:
                    for f in body.get("add", []):
                        STATE["subs"][f] = (True, now)
                    for f in body.get("remove", []):
                        STATE["subs"][f] = (False, now)
                return self.send(200, {"timestamp": now})
            if what == "episode_action/create":
                if not isinstance(body, list):
                    return self.send(400, {"message": "bad body"})
                with lock:
                    for a in body:
                        STATE["actions"].append((now, a))
                return self.send(200, {"timestamp": now})
            return self.send(404, {"message": "no route"})
        self.send(404, "no")


if __name__ == "__main__":
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8765
    srv = ThreadingHTTPServer(("127.0.0.1", port), H)
    print("listening", port, flush=True)
    srv.serve_forever()
