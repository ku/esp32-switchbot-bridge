import sys,os,struct,select,termios,fcntl,time,traceback
out=sys.stdout.buffer
sys.stdout=sys.stderr=open(os.devnull,'w')
def msg(t,b=b''):
 out.write(t+struct.pack('<I',len(b))+b);out.flush()
def status(s):msg(b'S',s.encode())
class Wire:
 name='rfc2217:local-stdio'
 port='/dev/usbmodem'
 timeout=1
 dtr=rts=False
 _baud=115200
 def isOpen(self):return True
 def close(self):pass
 def flushOutput(self):pass
 def flushInput(self):
  while self.inWaiting(): self.read(self.inWaiting())
 reset_input_buffer=flushInput
 def inWaiting(self):return struct.unpack('I',fcntl.ioctl(0,termios.FIONREAD,bytes(4)))[0]
 in_waiting=property(inWaiting)
 def read(self,n=1):
  if not n or not select.select([0],[],[],self.timeout)[0]:return b''
  return os.read(0,n)
 def write(self,data):msg(b'W',data);return len(data)
 def setDTR(self,state):self.dtr=state;msg(b'D',bytes([state]))
 def setRTS(self,state):self.rts=state;msg(b'R',bytes([state]))
 @property
 def baudrate(self):return self._baud
 @baudrate.setter
 def baudrate(self,b):
  self._baud=b;msg(b'B',struct.pack('<I',b))
def main():
 import esptool
 from esptool.targets.esp32s3 import ESP32S3ROM
 from esptool.cmds import attach_flash
 status('esptool '+esptool.__version__+' connecting')
 rom=ESP32S3ROM(Wire(),115200)
 rom.cache.update(usb_vid=0x1a86,usb_pid=0x55d3)
 rom.connect(attempts=3)
 status('connected '+rom.get_chip_description())
 esp=rom.run_stub()
 status('RAM stub ready')
 attach_flash(esp)
 fid=esp.flash_id()
 status('JEDEC %06x'%fid)
 if (fid>>16)&255!=24: raise ValueError('size')
 b=int(sys.argv[1])
 if b!=115200:esp.change_baud(b)
 import json,hashlib
 from pathlib import Path
 from esptool.cmds import write_flash,erase_region
 assert fid==0x1840c8 and not esp.get_secure_boot_enabled() and not esp.get_flash_encryption_enabled()
 def read(addr,size):
  return b''.join(esp.read_flash(addr+j,min(65536,size-j)) for j in range(0,size,65536))
 def sha(x):return hashlib.sha256(x).hexdigest()
 data=Path('/parts/muse-gadget.bin').read_bytes()
 assert len(data)==1576960 and sha(data)=='5fbcc8ab1b1ce43ddceab65b6ab360877f9fca41d01f52fdac692b3d69eb1ae5'
 assert sha(read(0x10000,3072))=='bb6de32cd892ff0e9930d513e561858b46081c48d1e571bdb3b6077851a1e385'
 assert sha(read(0,21312))=='90de9ab52ac17d9343fd641564070dfcf3eabdeae70c4d81d28e4bf37212d668'
 ota=read(0x17000,8192)
 seq=[int.from_bytes(ota[i:i+4],'little') for i in (0,4096)]
 status('OTA sequences '+str(seq))
 assert seq[1]==0xffffffff and seq[0]%2==1
 nvs=read(0x11000,0x6000)
 assert b'curtain_ble\x00' in nvs and b'homehub\x00' in nvs
 status('partition, bootloader and binding present; checking entire 1.4.0 app')
 assert sha(read(0x20000,1576960))=='a434d1bc48a52324cbd1209c117bcccf015beaaa1d7a2b812dd630b1907c2ef4'
 assert sys.argv[2]=='install'
 status('v1.4.0 matched; writing 1.4.1 app only')
 write_flash(esp,[(0x20000,data)],flash_mode='keep',flash_freq='keep',flash_size='keep',compress=True)
 status('comparing app and NVS')
 assert read(0x20000,len(data))==data
 assert read(0x11000,len(nvs))==nvs
 status('application and NVS verified; resetting')
 rom._port.baudrate=115200
 time.sleep(.2)
 esp.hard_reset()
 wire=rom._port;wire.timeout=.18
 import re
 logs=bytearray();start=time.monotonic()
 while time.monotonic()-start<36:
  if int((time.monotonic()-start)*5)%12==4:wire.write(b'\n>version\n>curtain.status\n>curtain.url\n')
  logs.extend(wire.read(4096))
  if b'@version 1.4.1+ge09d853c.dirty' in logs and b'@CURTAIN BOUND' in logs and b'wifi=up ws=up' in logs and b'@TLS READY' in logs and b'@URL http://' in logs:break
 for pat in [rb'@JOIN [a-z_=0-9 ]+',rb'disconnected reason=\d+',rb'join failed: [a-z_]+',rb'ch\d+ .rssi -\d+',rb'@URL http://[0-9.]+/',rb'@NET HTTP_FAILED',rb'HW678 Wi-Fi country=[A-Z0-9]{2} ch=\d+-\d+ policy=[a-z]+',rb'@version 1\.4\.1\+ge09d853c.dirty',rb'@CURTAIN (?:BOUND|WAIT|UNBOUND) [A-Z_]+ (?:HTTPS|WAIT)',rb'wifi=(?:up|down) ws=(?:up|down)',rb'@TLS READY',rb'Guru Meditation|abort\(\)|assert failed']:
  for val in sorted(set(re.findall(pat,logs))):status(val.decode())
 msg(b'X')
try: main()
except Exception as e:
 err=str(e).lower()
 kind=next((k for k in ['invalid head','invalid slip','timeout','timed out','stopped','no serial','corrupt data','digest mismatch','compare','size','failed to connect'] if k in err),'other')
 status('error '+type(e).__name__+' '+kind+' '+','.join(f.name+'@'+str(f.lineno) for f in traceback.extract_tb(e.__traceback__)[-5:]))
 sys.exit(1)
