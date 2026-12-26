"""Serves brass.html and saves the pictures it draws: python render.py <folder>, open http://127.0.0.1:8623 and run  await all(600)  in the console. Then make_brass.py brings them into the game"""
import http.server, os, re, sys
HERE, OUT = os.path.dirname(os.path.abspath(__file__)), os.path.abspath(sys.argv[1])


class Page(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_): pass

    def done(self, data=b'', kind='text/plain'):
        self.send_response(200); self.send_header('Content-Type', kind); self.send_header('Content-Length', str(len(data))); self.end_headers(); self.wfile.write(data)

    def do_GET(self): self.done(open(os.path.join(HERE, 'brass.html'), 'rb').read(), 'text/html; charset=utf-8')

    def do_POST(self):
        name = re.fullmatch(r'/save/(T_Brass(?:_\d|_Turn|_Stamp)?)', self.path)
        data = self.rfile.read(int(self.headers['Content-Length']))
        if name and data[:4] == b'\x89PNG': open(os.path.join(OUT, name[1] + '.png'), 'wb').write(data)
        self.done()


os.makedirs(OUT, exist_ok=True)
http.server.ThreadingHTTPServer(('127.0.0.1', 8623), Page).serve_forever()
