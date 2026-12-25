#!/bin/sh
# books_get_test.sh: Reader's free books (books.sh find and get) against a fake Project Gutenberg on this computer.
# Needs python3, curl, lua. Run from the repo: sh tools/books_get_test.sh
cd "$(cd "$(dirname "$0")" && pwd)/../pumpkinos-kindle" || exit 1
W=$(mktemp -d /tmp/books_get.XXXXXX); trap 'kill $SRV 2>/dev/null; rm -rf "$W"' EXIT
mkdir -p "$W/srv"
cat > "$W/srv/opds.xml" <<'X'
<?xml version="1.0" encoding="utf-8"?>
<feed xmlns="http://www.w3.org/2005/Atom"><title>Books: test</title>
<entry><id>https://www.gutenberg.org/ebooks/1342.opds</id><title>Pride &amp; Prejudice</title><content type="text">Jane Austen</content><link href="/ebooks/1342.opds"/></entry>
<entry><id>https://www.gutenberg.org/ebooks/84.opds</id><title>Frankenstein</title><content type="text">Mary Shelley</content></entry>
<entry><id>https://www.gutenberg.org/authors/search</id><title>An author search</title></entry>
</feed>
X
python3 - "$W/srv" <<'P'
import zipfile,sys
z=zipfile.ZipFile(sys.argv[1]+"/book.epub","w"); z.writestr("mimetype","application/epub+zip"); z.close()
open(sys.argv[1]+"/notepub.epub","w").write("<html>an error page</html>")
P
cat > "$W/srv.py" <<'P'
import http.server,sys,os
D=sys.argv[1]
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self,*a): pass
    def do_GET(self):
        p=self.path
        if p.startswith("/ebooks/search.opds/"): f="opds.xml"; self.server.last=p
        elif p=="/ebooks/1342.epub3.images": self.send_response(302); self.send_header("Location","/cache/book.epub"); self.end_headers(); return
        elif p=="/ebooks/84.epub3.images": f="notepub.epub"
        elif p=="/cache/book.epub": f="book.epub"
        else: self.send_response(404); self.end_headers(); return
        b=open(os.path.join(D,f),"rb").read(); self.send_response(200); self.send_header("Content-Length",str(len(b))); self.end_headers(); self.wfile.write(b)
s=http.server.HTTPServer(("127.0.0.1",0),H); open(sys.argv[2],"w").write(str(s.server_port)); s.serve_forever()
P
python3 "$W/srv.py" "$W/srv" "$W/port" & SRV=$!
i=0; while [ ! -s "$W/port" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i+1)); done
export RDDIR="$W/rd" RDTMP="$W/tmp" RDGUT="http://127.0.0.1:$(cat "$W/port")" RDGET="$W/books"
mkdir -p "$RDDIR"
. ./books.sh source
fail=0
check() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: wanted [$3], got [$2]"; fail=1; fi; }
find_books "pride and prejudice"
check "find status" "$(cat "$RDDIR/status")" "ok find"
check "found lines" "$(cat "$RDDIR/found")" "1342|Pride & Prejudice|Jane Austen
84|Frankenstein|Mary Shelley"
check "found.q" "$(cat "$RDDIR/found.q")" "pride and prejudice"
find_books ""
check "find without words" "$(cat "$RDDIR/status")" "ok find"
get_book 1
check "get status" "$(cat "$RDDIR/status")" "ok get 1342"
check "file name" "$(ls "$RDGET")" "Pride _ Prejudice - Jane Austen (1342).epub"
get_book 1
check "get twice" "$(cat "$RDDIR/status")" "ok get 1342"
get_book 2
check "not an epub" "$(cat "$RDDIR/status")" "error: that was not an EPUB file"
get_book 9
check "no such book" "$(cat "$RDDIR/status")" "error: no such book in the list"
GUT="http://127.0.0.1:1"; find_books "x"
check "server down" "$(cat "$RDDIR/status")" "error: Project Gutenberg did not answer"
exit $fail
