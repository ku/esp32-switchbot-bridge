#include <stdio.h>
#include <string.h>
#include <stdatomic.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_timer.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "hw678_control.h"

#define SB(n) BLE_UUID128_INIT(0x1b,0xc5,0xd5,0xa5,0x02,0,0xb8,0x9f,0xe6,0x11,0x4d,0x22,n,0,0xa2,0xcb)
static const ble_uuid128_t tx_uuid=SB(2), rx_uuid=SB(3);
static ble_addr_t target, candidates[12];
static int count;
static atomic_bool ready,busy,paired,scanning;
static _Atomic(const char *) state="IDLE";
static uint16_t tx,rx,end_handle,cccd;
static atomic_int conn=BLE_HS_CONN_HANDLE_NONE;
static atomic_uint generation;
static TaskHandle_t worker;
static int64_t last;
static atomic_bool closed;
static atomic_int action,last_action=-3;
static bool pending;
static int level=-1,battery=-1,moving=-1,measured=-1;
bool last_closed(void){return closed;}
static portMUX_TYPE lock=portMUX_INITIALIZER_UNLOCKED;

bool configured(void){return ready && paired;}
const char *result(void){return state;}
void set_target(ble_addr_t address){target=address;paired=true;}
static int found(struct ble_gap_event *e,void *arg){
 if(e->type==BLE_GAP_EVENT_DISC_COMPLETE){scanning=false;printf("@DONE\n");return 0;}
 if(e->type!=BLE_GAP_EVENT_DISC || !scanning || count>=12)return 0;
 const uint8_t *p=e->disc.data;int len=e->disc.length_data;
 for(int i=0;i<len && p[i]>0 && i+1+p[i]<=len;i+=1+p[i]){
  if(p[i]<6 || p[i+1]!=0x16 || p[i+2]!=0x3d || p[i+3]!=0xfd)continue;
  int model=p[i+4]&127;
  if(model!=0x5b && model!=0x7b)continue;
  ble_addr_t a=e->disc.addr;
  for(int k=0;k<count;k++)if(!memcmp(a.val,candidates[k].val,6))return 0;
  int id=count++;candidates[id]=a;
  printf("@FOUND %d %02X%02X%02X %d %d\n",id,a.val[2],a.val[1],a.val[0],e->disc.rssi,!!(p[i+5]&64));
  break;
 }
 return 0;
}
static void scan(void){
 uint8_t own;
 if(!ready || busy || scanning || ble_hs_id_infer_auto(0,&own)){printf("@BUSY\n");return;}
 struct ble_gap_disc_params params={.itvl=96,.window=64,.passive=0,.filter_duplicates=0};
 count=0;scanning=true;
 if(ble_gap_disc(own,8500,&params,found,NULL)){scanning=false;printf("@SCANFAIL\n");}
}
static bool current(void *arg){return (uintptr_t)arg==generation && busy;}
static void finish(const char *status){
 state=status;
 int handle=conn;
 if(handle!=BLE_HS_CONN_HANDLE_NONE)ble_gap_terminate(handle,BLE_ERR_REM_USER_CONN_TERM);
 xTaskNotifyGive(worker);
}
static int subscribed(uint16_t h,const struct ble_gatt_error *err,struct ble_gatt_attr *attr,void *arg){
 if(!current(arg))return 0;
 if(err->status){finish("SUBSCRIBE");return 0;}
 // Curtain 3: unified action, low speed (0x01), 0% open, 100% closed.
 int a=action;
 uint8_t command[]={0x57,0x0f,0x45,0x01,0x05,0x01,0};
 int len=7;
 if(a==-2){command[1]=2;len=2;}
 else if(a==-1){command[4]=0;command[5]=0xff;len=6;}
 else command[6]=100-a;
 state="SENT";
 if(ble_gattc_write_no_rsp_flat(h,tx,command,len))finish("WRITE");
 return 0;
}
static int descriptor(uint16_t h,const struct ble_gatt_error *err,uint16_t val,const struct ble_gatt_dsc *d,void *arg){
 if(!current(arg))return 0;
 if(!err->status){if(ble_uuid_u16(&d->uuid.u)==0x2902)cccd=d->handle;return 0;}
 const uint8_t enable[]={1,0};
 if(err->status!=BLE_HS_EDONE || !cccd || ble_gattc_write_flat(h,cccd,enable,2,subscribed,arg))finish("CCCD");
 return 0;
}
static int characteristic(uint16_t h,const struct ble_gatt_error *err,const struct ble_gatt_chr *c,void *arg){
 if(!current(arg))return 0;
 if(!err->status){
  if(rx && c->def_handle>rx && end_handle==0xffff)end_handle=c->def_handle-1;
  if(!ble_uuid_cmp(&c->uuid.u,&tx_uuid.u))tx=c->val_handle;
  if(!ble_uuid_cmp(&c->uuid.u,&rx_uuid.u))rx=c->val_handle;
  return 0;
 }
 if(err->status!=BLE_HS_EDONE || !tx || !rx || ble_gattc_disc_all_dscs(h,rx,end_handle,descriptor,arg))finish("SERVICE");
 return 0;
}
static int connected(struct ble_gap_event *e,void *arg){
 if(!current(arg)){
  if(e->type==BLE_GAP_EVENT_CONNECT && !e->connect.status)ble_gap_terminate(e->connect.conn_handle,BLE_ERR_REM_USER_CONN_TERM);
  return 0;
 }
 switch(e->type){
 case BLE_GAP_EVENT_CONNECT:
  if(e->connect.status){finish("CONNECT");break;}
  conn=e->connect.conn_handle;
  if(ble_gattc_disc_all_chrs(conn,1,0xffff,characteristic,arg))finish("SERVICE");
  break;
 case BLE_GAP_EVENT_NOTIFY_RX:
  if(e->notify_rx.attr_handle==rx && !strcmp(state,"SENT")){
   uint8_t code=0;
   if(OS_MBUF_PKTLEN(e->notify_rx.om))os_mbuf_copydata(e->notify_rx.om,0,1,&code);
   if(code==1){
    int a=action;
    if(a==-2){
     uint8_t data[7];
     if(os_mbuf_copydata(e->notify_rx.om,0,7,data)||data[6]>100||data[1]>100){finish("FORMAT");break;}
     int now=esp_timer_get_time()/1000000;
     portENTER_CRITICAL(&lock);
     level=100-data[6];battery=data[1];moving=!!(data[5]&0x43);measured=now;
     portEXIT_CRITICAL(&lock);
    }else{
     last_action=a;
     if(a>=0)closed=a==0;
    }
   }
   finish(code==1?"ACCEPTED":code==3?"DEVICE_BUSY":"REJECTED");
  }
  break;
 case BLE_GAP_EVENT_DISCONNECT:
  conn=BLE_HS_CONN_HANDLE_NONE;
  if(!strcmp(state,"SENT")||!strcmp(state,"CONNECTING"))finish("DISCONNECTED");
  break;
 }
 return 0;
}
static void run(void *arg){
 for(;;){
  ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
  uint8_t own;tx=rx=cccd=0;end_handle=0xffff;conn=BLE_HS_CONN_HANDLE_NONE;
  state="CONNECTING";
  uintptr_t g=++generation;
  if(ble_hs_id_infer_auto(0,&own)||ble_gap_connect(own,&target,7000,NULL,connected,(void *)g))state="CONNECT";
  else if(!ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(13500))){
   ++generation;
   if(conn!=BLE_HS_CONN_HANDLE_NONE)ble_gap_terminate(conn,BLE_ERR_REM_USER_CONN_TERM);
   else ble_gap_conn_cancel();
   state="TIMEOUT";
  }
  ++generation;
  printf("@RESULT %s\n",result());
  vTaskDelay(pdMS_TO_TICKS(400));ulTaskNotifyTake(pdTRUE,0);
  portENTER_CRITICAL(&lock);
  bool again=pending;
  pending=false;
  if(again)action=-1;
  else busy=false;
  portEXIT_CRITICAL(&lock);
  if(again)xTaskNotifyGive(worker);
 }
}
static bool allowed(void);
bool request_move(bool close_it){
 return request_target(close_it?0:100);
}
int sample_status(int *l,int *b,int *m,int *a){
 portENTER_CRITICAL(&lock);
 *l=level;*b=battery;*m=moving;*a=last_action;
 int t=measured;
 portEXIT_CRITICAL(&lock);
 return t;
}
bool request_target(int value){
 if(value < -2||value>100||!allowed())return false;
 int64_t now=esp_timer_get_time();
 portENTER_CRITICAL(&lock);
 if(value==-1&&busy){
  pending=action!=-1;
  portEXIT_CRITICAL(&lock);
  return true;
 }
 bool ok=ready && paired && !busy && !scanning && (value==-1||!last || now-last>5000000);
 if(ok){action=value;busy=true;last=now;state="QUEUED";}
 portEXIT_CRITICAL(&lock);
 if(ok)xTaskNotifyGive(worker);
 return ok;
}
#include "hw678_runtime.inc"
