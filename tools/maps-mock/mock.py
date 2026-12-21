#!/usr/bin/env python3
"""A stand-in for GitHub in tools/maps_test.sh: serves the files of DIR on 127.0.0.1:PORT.
  /<name>        the file
  /half/<name>   the file's full Content-Length, then only half of it, then the connection closes
  /slow/<name>   half of it, then nothing for a long while (a download that stalls)
  /drip/<name>   all of it, in ten pieces 0.4 s apart (a download that takes a few seconds)
HEAD gives the headers only (maps.sh asks the size of an extract that way).
Run: python3 -I mock.py PORT DIR"""
import http.server, os, sys, time

ROOT = os.path.abspath(sys.argv[2])


class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def do_GET(self):
        mode, name = '', self.path.lstrip('/')
        if name.startswith(('half/', 'slow/', 'drip/')):
            mode, name = name.split('/', 1)
        p = os.path.join(ROOT, os.path.basename(name))
        if not os.path.isfile(p):
            self.send_response(404); self.send_header('Content-Length', '0'); self.end_headers(); return
        data = open(p, 'rb').read()
        self.send_response(200)
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        if self.command == 'HEAD':
            return
        if mode == 'drip':
            k = len(data) // 10 + 1
            for i in range(0, len(data), k):
                self.wfile.write(data[i:i + k]); self.wfile.flush(); time.sleep(0.4)
            return
        if mode:
            self.wfile.write(data[:len(data) // 2]); self.wfile.flush()
            if mode == 'slow':
                time.sleep(30)
            self.close_connection = True
            return
        self.wfile.write(data)

    do_HEAD = do_GET


http.server.ThreadingHTTPServer(('127.0.0.1', int(sys.argv[1])), H).serve_forever()
