#!/bin/sh
# books_opds_test.sh: Reader's own catalogues (books.sh opds, opds-search, opds-get) against a fake OPDS server
# with a password, on this computer. Needs python3, curl, lua. Run from the repo: sh tools/books_opds_test.sh
cd "$(cd "$(dirname "$0")" && pwd)/../pumpkinos-kindle" || exit 1
W=$(mktemp -d /tmp/books_opds.XXXXXX); trap 'kill $SRV 2>/dev/null; rm -rf "$W"' EXIT
cat > "$W/srv.py" <<'P'
import http.server,sys,base64,zipfile,io
b=io.BytesIO(); z=zipfile.ZipFile(b,"w"); z.writestr("mimetype","application/epub+zip"); z.close(); EPUB=b.getvalue()
ROOT='''<?xml version="1.0"?><feed xmlns="http://www.w3.org/2005/Atom"><title>Home</title>
<link rel="search" type="application/opensearchdescription+xml" href="/opds/osd"/>
<link rel="start" href="/opds" type="application/atom+xml;profile=opds-catalog"/>
<entry><title>By &amp; author</title><link type="application/atom+xml;profile=opds-catalog" href="/opds/authors"/></entry>
<entry><title>New</title><link type="application/atom+xml;profile=opds-catalog;kind=acquisition" rel="subsection" href="opds/new?page=1"/></entry>
</feed>'''
def book(n,t,a): return '<entry><title>%s</title><author><name>%s</name></author><link rel="http://opds-spec.org/image" type="image/jpeg" href="/c/%d"/><link rel="http://opds-spec.org/acquisition" type="application/x-mobipocket-ebook" href="/get/mobi/%d"/><link rel="http://opds-spec.org/acquisition" type="application/epub+zip" href="/get/epub/%d"/></entry>'%(t,a,n,n,n)
NEW='<?xml version="1.0"?><feed><link rel="next" type="application/atom+xml" href="?page=2"/>'+book(1,"Emma | Vol. 1","Jane Austen")+book(2,"../../x","$(touch HACK)")+'<entry><title>Only PDF</title><link rel="http://opds-spec.org/acquisition" type="application/pdf" href="/get/pdf/3"/></entry></feed>'
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self,*a): pass
    def send(self,b):
        self.send_response(200); self.send_header("Content-Length",str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_GET(self):
        p=self.path
        if self.headers.get("Authorization")!="Basic "+base64.b64encode(b'ann:p"w\\d x|y').decode():
            self.send_response(401); self.send_header("WWW-Authenticate",'Basic realm="o"'); self.end_headers(); return
        if p=="/opds": self.send(ROOT.encode())
        elif p=="/opds/osd": self.send(b'<OpenSearchDescription><Url type="text/html" template="/no?q={searchTerms}"/><Url type="application/atom+xml" template="/opds/search?q={searchTerms}&amp;p={startPage?}"/></OpenSearchDescription>')
        elif p.startswith("/opds/search?q=aus%74") or p.startswith("/opds/search?q=%61%75%73%74"): self.send(NEW.encode())
        elif p.startswith("/opds/new"): self.send(NEW.encode())
        elif p=="/opds/page": self.send(b"<html>login</html>")
        elif p.startswith("/get/epub/"): self.send(EPUB)
        else: self.send_response(404); self.end_headers()
s=http.server.HTTPServer(("127.0.0.1",0),H); open(sys.argv[1],"w").write(str(s.server_port)); s.serve_forever()
P
python3 "$W/srv.py" "$W/port" & SRV=$!
i=0; while [ ! -s "$W/port" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i+1)); done
export RDDIR="$W/rd" RDTMP="$W/tmp" RDGET="$W/books"
mkdir -p "$RDDIR"
. ./books.sh source
fail=0
check() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: wanted [$3], got [$2]"; fail=1; fi; }
S="http://127.0.0.1:$(cat "$W/port")"
open_feed "$S/opds"
check "no password" "$(cat "$RDDIR/status")" "error: wrong user name or password"
printf '%s|ann|p"w\\d x|y\n' "$S/opds" > "$RDDIR/catalogs"
open_feed "$S/opds"
check "open" "$(cat "$RDDIR/status")" "ok opds"
check "folders" "$(cat "$RDDIR/cat")" "f|$S/opds/authors|By & author|
f|$S/opds/new?page=1|New|"
check "search kept" "$(cat "$RDDIR/cat.search")" "$S|$S/opds/osd|osd"
open_feed "$S/opds/new?page=1"
check "books" "$(cat "$RDDIR/cat")" "b|$S/get/epub/1|Emma   Vol. 1|Jane Austen
b|$S/get/epub/2|../../x|\$(touch HACK)"
check "next page" "$(cat "$RDDIR/cat.next")" "$S/opds/new?page=2"
feed_book 1
check "download" "$(cat "$RDDIR/status" | cut -d' ' -f1,2)" "ok get"
feed_book 2
check "hostile name" "$(ls -A "$RDGET" | wc -l | tr -d ' ')$(ls -A "$RDGET" | grep -c '^\.')" "20"
check "nothing was run" "$(ls HACK "$W/HACK" 2>/dev/null)" ""
check "no password file left" "$(ls "$RDTMP/curl.cfg" 2>/dev/null)" ""
search_feed "aust"
check "search" "$(cat "$RDDIR/status") $(grep -c '^b|' "$RDDIR/cat")" "ok opds 2"
check "where Back returns to" "$(cut -d'?' -f1 "$RDDIR/cat.url")" "$S/opds/search"
check "no part file left" "$(ls "$RDGET/.download.part" 2>/dev/null)" ""
open_feed "$S/opds/page"
check "not a catalogue" "$(cat "$RDDIR/status")" "error: that is not an OPDS catalogue"
open_feed "http://books.example.org/opds"
check "http on the internet" "$(cat "$RDDIR/status")" "error: this catalogue needs https"
for h in http://192.168.1.5:8083/x http://10.0.0.2 http://nas.local:8080/opds http://172.20.1.1; do home_host "$h"; check "home $h" $? 0; done
for h in http://192.168.1.5.evil.com http://172.32.0.1 http://10.0.0.1@evil.com http://evil.com http://localhost.evil.com; do home_host "$h"; check "not home $h" $? 1; done
exit $fail
