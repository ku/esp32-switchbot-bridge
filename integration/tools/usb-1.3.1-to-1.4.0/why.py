import os,termios,fcntl,select,time,tty,subprocess
path=os.environ['HW678_PORT']
info=subprocess.check_output(['ioreg','-r','-n','USB Single Serial','-l','-w0'])
if not __debug__ or not path.startswith('/dev/cu.') or (b'"IOCalloutDevice" = "'+path.encode()+b'"') not in info:
 raise SystemExit('Expected USB Single Serial')
assert subprocess.run(['lsof','-n',path,path.replace('cu.','tty.')],stdout=subprocess.DEVNULL).returncode==1
fd=os.open(path,os.O_RDWR|os.O_NOCTTY|os.O_NONBLOCK)
old=termios.tcgetattr(fd)
try:
 fcntl.ioctl(fd,termios.TIOCEXCL)
 tty.setraw(fd)
 a=termios.tcgetattr(fd);a[2]=termios.CLOCAL|termios.CREAD|termios.CS8;a[4]=a[5]=115200;termios.tcsetattr(fd,termios.TCSANOW,a)

 import re

 buf=b''
 end=time.monotonic()+24
 ask=0
 while time.monotonic()<end:
  if time.monotonic()>ask:
   os.write(fd,b'\n>curtain.status\n>curtain.url\n')
   ask=time.monotonic()+3
  if not select.select([fd],[],[],.5)[0]:continue
  buf+=os.read(fd,4096)
  while b'\n' in buf:
   line,buf=buf.split(b'\n',1)
   m=re.search(rb'@URL http://[0-9.]+/|scan complete, [0-9]+ APs|starting wifi scan|not joining |join failed: [a-z_]+|no wifi creds|disconnected reason=[0-9]+|scan_start failed: ESP_[A-Z_]+|hb t=\d+s setup=(idle|boot|failed|done|reset|auth|wifi|vm|advertising|confirm|confirmed|[a-z_]{1,15}) wifi=(up|down) ws=(up|down) raw=(up|down) ble=([a-z_]{1,15}) int=\d+K/\d+K|@CURTAIN (WAIT|UNBOUND|BOUND) [A-Z_]+ (HTTPS|WAIT)',line)
   if m:print(m[0].decode(),flush=True)
   for tag in [b'no SDK token',b'Guru Meditation',b'abort()',b'no wifi creds',b'auth_failed',b'wifi_failed',b'no_mem',b'assert failed']:
    if tag in line:print(tag.decode(),flush=True)
  buf=buf[-600:]
finally:termios.tcsetattr(fd,termios.TCSANOW,old);os.close(fd)
