#!/usr/bin/env python3
"""A test server for kaivo.sh: one storage folder served the three ways a Kaivou library is reached (test data only).

    python3 serve.py STORAGE PORT [--no-batch]

STORAGE holds the library folders (STORAGE/kaivo-sync/meta.json, STORAGE/kaivo-sync/r/...).
  byPhil Cloud   GET /v1/cloud/list?prefix=P, GET /v1/cloud/file?path=P, POST /v1/cloud/files (the batch answer of
                 cloud.lua: 4-byte big-endian length, the JSON list, then the bytes); "Authorization: Bearer test-token"
  WebDAV         PROPFIND (Depth 1) and GET under /dav/; Basic auth "reader" / "dav pass/ü"
  S3             GET /s3/<bucket>?list-type=2 (ListObjectsV2, 3 keys a page, continuation tokens) and GET of objects;
                 every request must carry a valid AWS SigV4 signature (key "AKTEST", secret "s3/secret+key", region test-1)
Every request is logged to stderr as one line; a request that brings no or a wrong login gets 401/403.
"""
import base64, hashlib, hmac, json, os, sys, urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

STORAGE = os.path.abspath(sys.argv[1])
PORT = int(sys.argv[2])
NO_BATCH = "--no-batch" in sys.argv
TOKEN = "test-token"
DAV_USER, DAV_PASS = "reader", "dav pass/ü"
S3_KEY, S3_SECRET, S3_REGION, S3_BUCKET = "AKTEST", "s3/secret+key", "test-1", "lib"
STATS = {"requests": 0, "cloud_file": 0, "cloud_files": 0, "dav_get": 0, "s3_get": 0, "sigv4_portless": 0}


def etag(path):
    with open(path, "rb") as f: return hashlib.md5(f.read()).hexdigest()


def local(rel):
    p = os.path.normpath(os.path.join(STORAGE, rel.lstrip("/")))
    if not (p == STORAGE or p.startswith(STORAGE + os.sep)): return None
    return p


def rfc3986(s): return urllib.parse.quote(s, safe="-_.~")


class H(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, fmt, *args): sys.stderr.write("mock: " + (fmt % args) + "\n")

    def send(self, code, body=b"", ctype="application/octet-stream", headers=None):
        if isinstance(body, str): body = body.encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        for k, v in (headers or {}).items(): self.send_header(k, v)
        self.end_headers()
        self.wfile.write(body)

    def body(self):
        n = int(self.headers.get("Content-Length") or 0)
        return self.rfile.read(n) if n else b""

    def route(self, method):
        STATS["requests"] += 1
        u = urllib.parse.urlsplit(self.path)
        data = self.body()
        if u.path == "/stats": return self.send(200, json.dumps(STATS), "application/json")
        if u.path.startswith("/v1/cloud"): return self.cloud(method, u, data)
        if u.path.startswith("/dav/"): return self.dav(method, u, data)
        if u.path.startswith("/s3/"): return self.s3(method, u, data)
        self.send(404, "{}")

    # ---- byPhil Cloud
    def cloud(self, method, u, data):
        if self.headers.get("Authorization") != "Bearer " + TOKEN: return self.send(401, '{"error":"unauthorized"}', "application/json")
        q = dict(urllib.parse.parse_qsl(u.query))
        if method == "GET" and u.path == "/v1/cloud/list":
            d = local(q.get("prefix", ""))
            files = []
            if d and os.path.isdir(d):
                for n in sorted(os.listdir(d)):
                    p = os.path.join(d, n)
                    if os.path.isfile(p): files.append({"path": q["prefix"].rstrip("/") + "/" + n, "etag": '"%s"' % etag(p), "size": os.path.getsize(p)})
            return self.send(200, json.dumps({"files": files}), "application/json")
        if method == "GET" and u.path == "/v1/cloud/file":
            STATS["cloud_file"] += 1
            p = local(q.get("path", ""))
            if not p or not os.path.isfile(p): return self.send(404, '{"code":"not_found"}', "application/json")
            with open(p, "rb") as f: return self.send(200, f.read(), headers={"ETag": '"%s"' % etag(p)})
        if method == "POST" and u.path == "/v1/cloud/files":
            if NO_BATCH: return self.send(404, "{}", "application/json")
            STATS["cloud_files"] += 1
            paths = json.loads(data or b"{}").get("paths", [])
            if not isinstance(paths, list) or len(paths) > 50: return self.send(400, "{}")
            lst, blobs = [], b""
            for path in paths:
                p = local(path)
                if p and os.path.isfile(p):
                    with open(p, "rb") as f: b = f.read()
                    lst.append({"path": path, "status": "ok", "size": len(b), "etag": etag(p)}); blobs += b
                else: lst.append({"path": path, "status": "gone"})
            j = json.dumps(lst).encode()
            return self.send(200, len(j).to_bytes(4, "big") + j + blobs)
        self.send(404, '{"code":"nope"}', "application/json")

    # ---- WebDAV
    def dav(self, method, u, data):
        auth = self.headers.get("Authorization", "")
        want = "Basic " + base64.b64encode(("%s:%s" % (DAV_USER, DAV_PASS)).encode()).decode()
        if auth != want: return self.send(401, "no", headers={"WWW-Authenticate": 'Basic realm="dav"'})
        rel = urllib.parse.unquote(u.path[len("/dav/"):])
        p = local(rel)
        if method == "GET":
            STATS["dav_get"] += 1
            if not p or not os.path.isfile(p): return self.send(404, "not found")
            with open(p, "rb") as f: return self.send(200, f.read(), headers={"ETag": '"%s"' % etag(p)})
        if method == "PROPFIND":
            if not p or not os.path.isdir(p): return self.send(404, "not found")
            out = ['<?xml version="1.0"?><d:multistatus xmlns:d="DAV:">']
            base = u.path if u.path.endswith("/") else u.path + "/"
            out.append("<d:response><d:href>%s</d:href><d:propstat><d:prop><d:resourcetype><d:collection/></d:resourcetype></d:prop></d:propstat></d:response>" % base)
            for n in sorted(os.listdir(p)):
                f = os.path.join(p, n)
                if os.path.isdir(f):
                    out.append("<d:response><d:href>%s%s/</d:href><d:propstat><d:prop><d:resourcetype><d:collection/></d:resourcetype></d:prop></d:propstat></d:response>" % (base, urllib.parse.quote(n)))
                else:
                    out.append('<d:response><d:href>%s%s</d:href><d:propstat><d:prop><d:getetag>&quot;%s&quot;</d:getetag><d:getcontentlength>%d</d:getcontentlength><d:getlastmodified>Mon, 21 Dec 2026 10:00:00 GMT</d:getlastmodified><d:resourcetype/></d:prop></d:propstat></d:response>' % (base, urllib.parse.quote(n), etag(f), os.path.getsize(f)))
            out.append("</d:multistatus>")
            return self.send(207, "".join(out), "application/xml; charset=utf-8")
        self.send(405, "")

    # ---- S3 with SigV4 checked
    def sigv4_ok(self, method, u, data):
        a = self.headers.get("Authorization", "")
        if not a.startswith("AWS4-HMAC-SHA256 "): return False
        parts = dict(x.strip().split("=", 1) for x in a[len("AWS4-HMAC-SHA256 "):].split(","))
        cred = parts.get("Credential", "").split("/")
        if len(cred) != 5 or cred[0] != S3_KEY or cred[2] != S3_REGION or cred[3] != "s3": return False
        signed = parts.get("SignedHeaders", "").split(";")
        if "host" not in signed or "x-amz-date" not in signed: return False
        amz = self.headers.get("x-amz-date", "")
        canon_uri = "/".join(rfc3986(urllib.parse.unquote(s)) for s in u.path.split("/"))
        pairs = [(rfc3986(urllib.parse.unquote(k)), rfc3986(urllib.parse.unquote(v))) for k, _, v in
                 (x.partition("=") for x in u.query.split("&") if x)]
        canon_q = "&".join("%s=%s" % kv for kv in sorted(pairs))
        payload = self.headers.get("x-amz-content-sha256") or hashlib.sha256(data).hexdigest()
        k = ("AWS4" + S3_SECRET).encode()
        for m in (cred[1], cred[2], cred[3], "aws4_request"): k = hmac.new(k, m.encode(), "sha256").digest()
        # curl before 7.86 or so signs the host without its port: a real S3 on a port of its own (MinIO :9000) would refuse
        # that; the mock takes it and says so, so the test still checks everything else of the signature
        for portless in (False, True):
            def hv(h):
                v = " ".join((self.headers.get(h) or "").split())
                return v.rsplit(":", 1)[0] if portless and h == "host" else v
            canon_h = "".join("%s:%s\n" % (h, hv(h)) for h in signed)
            creq = "\n".join([method, canon_uri, canon_q, canon_h, ";".join(signed), payload])
            sts = "\n".join(["AWS4-HMAC-SHA256", amz, "/".join(cred[1:]), hashlib.sha256(creq.encode()).hexdigest()])
            if hmac.compare_digest(hmac.new(k, sts.encode(), "sha256").hexdigest(), parts.get("Signature", "")):
                if portless: STATS["sigv4_portless"] = STATS.get("sigv4_portless", 0) + 1
                return True
        sys.stderr.write("mock: sigv4 mismatch, canonical request was:\n" + creq + "\n")
        return False

    def s3(self, method, u, data):
        if not self.sigv4_ok(method, u, data): return self.send(403, "<Error><Code>SignatureDoesNotMatch</Code></Error>", "application/xml")
        rest = urllib.parse.unquote(u.path[len("/s3/"):])
        bucket, _, key = rest.partition("/")
        if bucket != S3_BUCKET: return self.send(404, "<Error><Code>NoSuchBucket</Code></Error>", "application/xml")
        q = dict(urllib.parse.parse_qsl(u.query))
        if not key and q.get("list-type") == "2":
            prefix, start = q.get("prefix", ""), q.get("continuation-token", "")
            keys = []
            for root, _, files in os.walk(STORAGE):
                for n in files:
                    k = os.path.relpath(os.path.join(root, n), STORAGE).replace(os.sep, "/")
                    if k.startswith(prefix) and "/" not in k[len(prefix):]: keys.append(k)
            keys.sort()
            # tokens with + / = in them, so the encoding of the next request is tested too
            if start: keys = [k for k in keys if k > base64.b64decode(start).decode()]
            page, more = keys[:3], len(keys) > 3
            out = ["<?xml version=\"1.0\"?><ListBucketResult><Name>lib</Name><Prefix>%s</Prefix><KeyCount>%d</KeyCount>" % (prefix, len(page))]
            for k in page:
                p = os.path.join(STORAGE, k)
                out.append("<Contents><Key>%s</Key><ETag>&quot;%s&quot;</ETag><Size>%d</Size></Contents>" % (k, etag(p), os.path.getsize(p)))
            out.append("<IsTruncated>%s</IsTruncated>" % ("true" if more else "false"))
            if more: out.append("<NextContinuationToken>%s</NextContinuationToken>" % base64.b64encode(page[-1].encode()).decode())
            out.append("</ListBucketResult>")
            return self.send(200, "".join(out), "application/xml")
        STATS["s3_get"] += 1
        p = local(key)
        if not p or not os.path.isfile(p): return self.send(404, "<Error><Code>NoSuchKey</Code></Error>", "application/xml")
        with open(p, "rb") as f: return self.send(200, f.read(), headers={"ETag": '"%s"' % etag(p)})

    def do_GET(self): self.route("GET")
    def do_POST(self): self.route("POST")
    def do_PROPFIND(self): self.route("PROPFIND")


ThreadingHTTPServer(("127.0.0.1", PORT), H).serve_forever()
