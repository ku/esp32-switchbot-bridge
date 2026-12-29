import os,sys,termios as t,fcntl,struct,subprocess as sp,select,time,tty,threading,pathlib
from pathlib import Path
os.umask(0o077)
baud,mode=sys.argv[1:]
if not __debug__: raise SystemExit('Python assertions required')
assert baud in ['115200','230400','460800','921600'] and mode == 'install'
port=os.environ['HW678_PORT']
info=sp.check_output(['ioreg','-r','-n','USB Single Serial','-l','-w0'])
assert port.startswith('/dev/cu.') and (b'"IOCalloutDevice" = "'+port.encode()+b'"') in info
assert all(x in info for x in [port.encode(),b'"idVendor" = 6790',b'"idProduct" = 21971']) and b'"bInterfaceClass" = 3' not in info
assert sp.run(['lsof','-n',port,port.replace('cu.','tty.')],stdout=sp.DEVNULL).returncode==1
import hashlib
image=Path(__file__).resolve().parents[2]/'firmware'/'muse-gadget.bin'
if hashlib.sha256(image.read_bytes()).hexdigest()!='f10e0a51725c203e07d4c227e73b2ec7c4dd99cd23521ca8fddd22c180c07e46':
 raise SystemExit('Wrong firmware file: use the matching release checkout')
total=0
def session(total):
 fd=os.open(port,os.O_RDWR|os.O_NOCTTY|os.O_NONBLOCK)
 fcntl.ioctl(fd,t.TIOCEXCL)
 old=t.tcgetattr(fd)
 def speed(b):
  a=t.tcgetattr(fd);a[2]=t.CLOCAL|t.CREAD|t.CS8;a[4]=a[5]=min(b,115200)
  t.tcsetattr(fd,t.TCSANOW,a)
  if b>115200:fcntl.ioctl(fd,0x80045402,struct.pack('I',b))
 def pump():
  try:
   while not stop.is_set():
    if select.select([fd],[],[],.15)[0]:
     d=os.read(fd,16384)
     if not d:break
     p.stdin.write(d);p.stdin.flush()
  except (OSError,ValueError):pass
 def exact(n):
  b=p.stdout.read(n)
  if len(b)!=n:raise RuntimeError('container ended')
  return b
 try:
  tty.setraw(fd);speed(115200);t.tcflush(fd,t.TCIOFLUSH)
  guest=Path(__file__).with_name('guest.py').read_text()
  p=sp.Popen(['docker','run','--rm','--network','none','--log-driver','none','-i','-v',str(Path(__file__).resolve().parents[2]/'firmware')+':/parts:ro','--entrypoint','/opt/esp/python_env/idf6.0_py3.12_env/bin/python','espressif/idf:v6.0.3','-c',guest,baud,mode,str(total)],stdin=sp.PIPE,stdout=sp.PIPE)
  stop=threading.Event();thr=threading.Thread(target=pump,daemon=True);thr.start()
  try:

   while True:
    op=exact(1);n=struct.unpack('<I',exact(4))[0];assert n<=65536;d=exact(n)
    if op==b'S': print(d.decode(),flush=True)
    elif op==b'W':
     while d:
      if not select.select([],[fd],[],3)[1]:raise TimeoutError('write')
      d=d[os.write(fd,d):]
    elif op in [b'D',b'R']:
     fcntl.ioctl(fd,t.TIOCMBIS if d[0] else t.TIOCMBIC,struct.pack('I',t.TIOCM_DTR if op==b'D' else t.TIOCM_RTS))
    elif op==b'B':speed(struct.unpack('<I',d)[0])
    elif op==b'X':
     assert mode!='full' or total==33554432
     return total
    else:raise ValueError('unknown op')
  finally:
   stop.set();thr.join(.5);p.stdin.close();p.wait(timeout=10)
 finally:
  t.tcsetattr(fd,t.TCSANOW,old);os.close(fd)

session(0)
