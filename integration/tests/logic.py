"""Run inside the SDK's esp32 directory with Python and a host C compiler."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess as sp
src=Path('main/hw678_web.c').read_text()
stub=r'''
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
static int plan=-1,now=-1,count,closing;
static bool updating;
static int jst(void){return now;}
static bool request_move(bool close_it){count++;closing=close_it;return true;}
'''
for start,end in [('static bool valid','static bool save_plan'),('void web_tick','static bool host_ok'),('static int version','static esp_err_t update'),('static int number','esp_err_t dashboard')]:
 stub+=src[src.index(start):src.index(end)]
curtain=Path('main/hw678_curtain.c').read_text()
stub+=r'''
struct ble_gatt_error { int status; };
struct ble_gatt_attr;
static int action,tx,writes;
static const char *state;
static bool current(void *arg){return true;}
static void finish(const char *reason){assert(0);}
static int ble_gattc_write_no_rsp_flat(uint16_t h,int handle,const uint8_t *data,int len){
 const uint8_t read[]={0x57,0x02}, stop[]={0x57,0x0f,0x45,0x01,0x00,0xff};
 const uint8_t move[]={0x57,0x0f,0x45,0x01,0x05,0x01,100-action};
 if(action==-2)assert(len==sizeof read&&!memcmp(data,read,len));
 else if(action==-1)assert(len==sizeof stop&&!memcmp(data,stop,len));
 else assert(len==sizeof move&&!memcmp(data,move,len));
 writes++;
 return 0;
}
'''
stub+=curtain[curtain.index('static int subscribed('):curtain.index('static int descriptor(')]
stub+=r'''
int main(void){
 struct ble_gatt_error ok={0};
 for(action=-2;action<=100;action++){
  subscribed(0,&ok,NULL,NULL);
  assert(writes==action+3);
 }
 assert(valid(-1)&&valid(0xffff0000)&&valid(0x059fffff));
 assert(!valid(0)&&!valid(0x05a00000)&&!valid(0x000005a0));
 assert(minute("off")==-1&&minute("1439")==1439&&minute("1440")==-2);
 assert(number("100",100)==100&&number("101",100)==-2&&number("-1",100)==-2);
 assert(number("50/",100)==-2&&number("",100)==-2);
 assert(version("1.4.0+ge09d853c.dirty")>version("1.3.9"));
 assert(version("1.10.0")>version("1.9.20")&&version("bad")==-1);
 plan=420|(1080<<16);
 web_tick();assert(!count);
 now=420;web_tick();web_tick();assert(count==1&&!closing);
 now=1080;web_tick();web_tick();assert(count==2&&closing);
 now=1440+421;web_tick();assert(count==2);
 now=2880+420;web_tick();assert(count==3&&!closing);
}
'''
with TemporaryDirectory() as td:
 f=Path(td)/'test.c';f.write_text(stub)
 exe=Path(td)/'test'
 lib='managed_components/espressif__cjson/cJSON'
 for args in [[str(f)],['-Imain','-I'+lib,'tests/hw678_commands_test.c',lib+'/cJSON.c','-lm']]:
  sp.run(['cc',*args,'-o',str(exe)],check=True)
  sp.run([str(exe)],check=True)
print('C BLE packets, scheduling, parsing, version and Muse tests passed')
