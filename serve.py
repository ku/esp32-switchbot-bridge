from pathlib import Path
from http.server import ThreadingHTTPServer,BaseHTTPRequestHandler
root=Path(__file__).resolve().parent/'setup'
class Page(BaseHTTPRequestHandler):
 def log_message(self,*args):pass
 def do_GET(self):
  if self.headers.get('Host') not in ['127.0.0.1:8768','localhost:8768'] or self.path not in ['/','/ui.js','/style.css']:
   self.send_error(404);return
  data=(root/('index.html' if self.path=='/' else self.path[1:])).read_bytes()
  self.send_response(200)
  self.send_header('Content-Type',{'/':'text/html','/ui.js':'text/javascript','/style.css':'text/css'}[self.path]+'; charset=utf-8')
  self.send_header('Content-Security-Policy',"default-src 'none'; script-src 'self'; style-src 'self'; connect-src 'none'; frame-ancestors 'none'; form-action 'none'; base-uri 'none'")
  self.send_header('Cache-Control','no-store')
  self.send_header('Referrer-Policy','no-referrer')
  self.send_header('Content-Length',str(len(data)))
  self.end_headers();self.wfile.write(data)
with ThreadingHTTPServer(('127.0.0.1',8768),Page) as s:s.serve_forever()
