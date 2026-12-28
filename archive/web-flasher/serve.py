from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlsplit
from functools import partial
import hashlib
root=Path(__file__).resolve().parent
site=root/'WebFlasher'
for row in (root/'SHA256.txt').read_text().splitlines()[1:]:
    offset,length,digest,_,filename=row.split()
    data=(root/filename).read_bytes()
    if len(data)!=int(length) or hashlib.sha256(data).hexdigest()!=digest: raise ValueError(filename)
class Local(SimpleHTTPRequestHandler):
    def log_message(self,*args): pass
    def list_directory(self,path): return self.send_error(403)
    def send_head(self):
        if self.headers.get('Host') not in ('127.0.0.1:8765','localhost:8765') or not Path(self.translate_path(self.path)).resolve().is_relative_to(site):
            return self.send_error(403)
        return super().send_head()
    def end_headers(self):
        self.send_header('Cache-Control','no-store')
        self.send_header('X-Frame-Options','DENY')
        self.send_header('Cross-Origin-Resource-Policy','same-origin')
        super().end_headers()
with ThreadingHTTPServer(('127.0.0.1',8765),partial(Local,directory=site)) as server:
    print('http://127.0.0.1:8765/',flush=True)
    server.serve_forever()
