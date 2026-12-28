"""Run the client against a private, temporary WebDAV fixture."""
import subprocess, threading, os, sys
from http.server import BaseHTTPRequestHandler,HTTPServer
class WebDAV(BaseHTTPRequestHandler):
    def do_PROPFIND(self):
        assert self.path=='/fixtures/' and self.headers['Depth']=='1'
        self.send_response(207)
        self.end_headers()
        self.wfile.write(b'<D:multistatus xmlns:D="DAV:"><D:response><D:href>/fixtures/</D:href></D:response><D:response><D:href>/fixtures/my%20file.txt</D:href><D:propstat><D:prop><D:getcontentlength>5</D:getcontentlength></D:prop></D:propstat></D:response></D:multistatus>')
    def do_GET(self):
        assert self.path=='/fixtures/my%20file.txt'
        self.send_response(200)
        self.end_headers()
        self.wfile.write(b'hello')
with HTTPServer(('127.0.0.1',0),WebDAV) as http:
    threading.Thread(target=http.serve_forever,daemon=True).start()
    try:
        subprocess.run([sys.argv[1]],env=dict(os.environ,IZ_DAV='http://127.0.0.1:%d/fixtures'%http.server_port),check=True,timeout=45)
    finally:
        http.shutdown()
