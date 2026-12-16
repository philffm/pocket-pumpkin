#!/usr/bin/env python3
"""A fake server for testing accounts.sh: made-up user "anna" with password "secret" (nothing real).
Answers like a Nextcloud (files, calendars, address books, Notes), like a plain CalDAV/CardDAV server (well-known,
principal, home sets), like a WebDAV folder, and like an S3 bucket (checks only that the request is signed).
   python3 tools/accounts_fake_server.py 8931"""
import base64, sys
from http.server import BaseHTTPRequestHandler, HTTPServer
AUTH = "Basic " + base64.b64encode(b"anna:secret").decode()
def ms(body): return ('<?xml version="1.0"?><d:multistatus xmlns:d="DAV:" xmlns:c="urn:ietf:params:xml:ns:caldav" '
                       'xmlns:a="urn:ietf:params:xml:ns:carddav">' + body + '</d:multistatus>').encode()
NC = ["/remote.php/dav/files/anna/", "/remote.php/dav/calendars/anna/", "/remote.php/dav/addressbooks/users/anna/"]
class H(BaseHTTPRequestHandler):
    def send(self, code, body=b""):
        self.send_response(code); self.send_header("Content-Length", str(len(body))); self.end_headers(); self.wfile.write(body)
    def log_message(self, *a): pass
    def handle_any(self):
        n = int(self.headers.get("Content-Length") or 0); self.rfile.read(n) if n else b""
        path = self.path.split("?")[0]
        if path.startswith("/bucket"):   # S3: signed, whatever the signature
            return self.send(200 if (self.headers.get("Authorization") or "").startswith("AWS4-HMAC-SHA256") else 403, b"<ListBucketResult/>")
        if self.headers.get("Authorization") != AUTH: return self.send(401)
        if self.command == "PROPFIND":
            if path in NC or path == "/dav/": return self.send(207, ms("<d:response><d:href>%s</d:href></d:response>" % path))
            if path in ("/.well-known/caldav", "/.well-known/carddav"):
                return self.send(207, ms("<d:response><d:href>%s</d:href><d:propstat><d:prop><d:current-user-principal><d:href>/dav/principals/anna/</d:href></d:current-user-principal></d:prop></d:propstat></d:response>" % path))
            if path == "/dav/principals/anna/":
                return self.send(207, ms("<d:response><d:href>%s</d:href><d:propstat><d:prop><c:calendar-home-set><d:href>/dav/calendars/anna/</d:href></c:calendar-home-set><a:addressbook-home-set><d:href>/dav/contacts/anna/</d:href></a:addressbook-home-set></d:prop></d:propstat></d:response>" % path))
            return self.send(404)
        if self.command == "GET" and path == "/index.php/apps/notes/api/v1/notes": return self.send(200, b"[]")
        return self.send(404)
    do_GET = do_PROPFIND = do_POST = do_PUT = handle_any
HTTPServer(("127.0.0.1", int(sys.argv[1])), H).serve_forever()
