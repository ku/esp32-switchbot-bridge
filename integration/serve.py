import json, socket, ipaddress
from pathlib import Path
from http.server import ThreadingHTTPServer,BaseHTTPRequestHandler
root=Path(__file__).resolve().parent/'setup'
class Page(BaseHTTPRequestHandler):
 def log_message(self,*args):pass
 def do_GET(self):
  self.path=self.path.partition('?')[0]
  if self.headers.get('Host') not in ['127.0.0.1:8771','localhost:8771'] or self.path not in ['/','/health.html','/health.js','/health.css','/resolve','/wifi.html','/wifi.js','/token.html','/token.js','/style.css','/ui.js','/sdk-token.js','/version-read.js','/flasher-core.js','/i18n.js']:
   self.send_error(404);return
  if self.path=='/resolve':
   try:
    ips=socket.getaddrinfo('curtain.local.',80,socket.AF_INET,socket.SOCK_STREAM)
    nets=[ipaddress.ip_network(n) for n in ('10.0.0.0/8','172.16.0.0/12','192.168.0.0/16')]
    data=json.dumps(sorted({a[4][0] for a in ips if any(ipaddress.ip_address(a[4][0]) in n for n in nets)})).encode()
   except OSError:
    data=b'[]'
  else:
   data=(root/('index.html' if self.path=='/' else self.path[1:])).read_bytes()
  self.send_response(200)
  self.send_header('Content-Type',{'/health.html':'text/html','/health.css':'text/css','/resolve':'application/json','/':'text/html','/wifi.html':'text/html','/token.html':'text/html','/style.css':'text/css'}.get(self.path,'text/javascript')+'; charset=utf-8')
  connect = "self" if self.path=="/health.html" else "none"
  self.send_header('Content-Security-Policy',f"default-src 'none'; script-src 'self'; style-src 'self'; connect-src '{connect}'; frame-ancestors 'none'; form-action 'none'; base-uri 'none'")
  self.send_header('Cache-Control','no-store')
  self.send_header('Referrer-Policy','no-referrer')
  self.send_header('Content-Length',str(len(data)))
  self.end_headers();self.wfile.write(data)
with ThreadingHTTPServer(('127.0.0.1',8771),Page) as s:s.serve_forever()
