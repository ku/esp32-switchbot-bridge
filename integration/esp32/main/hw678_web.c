#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_app_desc.h"
#include "esp_ota_ops.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "nvs.h"
#include "esp_netif_sntp.h"
#include "noise_control.h"
#include "lwip/sockets.h"
#include "hw678_control.h"
#include "hw678.h"
#include "hw678_led.h"

#if !CONFIG_SECURE_SIGNED_ON_UPDATE || !CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
#error HW678 requires signed OTA and rollback
#endif

extern const char ui[] asm("_binary_hw678_ui_html_start");
static atomic_int hue=-1,armed,plan=-1;
static atomic_bool updating,saving;
static int seconds(void){return esp_timer_get_time()/1000000;}
void hue_seen(void){hue=seconds();}
void hw678_arm(void){if(configured()&&!updating)armed=seconds()+60;}
static atomic_bool synced;
static void synced_now(struct timeval *tv){synced=true;}
static int jst(void){
 if(!synced)return -1;
 time_t t=time(NULL);
 return t<1735689600?-1:(int)(t/60)+540;
}
static atomic_uint led_word;
void hw678_led_init(void){
 uint32_t value=led_pack((hw678_led_t){25,0,1320,420});
 nvs_handle_t h;
 if(nvs_open("homehub",NVS_READONLY,&h)==ESP_OK){
  uint32_t n;
  if(nvs_get_u32(h,"curtain_led",&n)==ESP_OK && led_valid(led_unpack(n)))value=n;
  nvs_close(h);
 }
 led_word=value;
}
unsigned hw678_led_peak(bool confirm){
 hw678_led_t s=led_unpack(led_word);
 return led_peak(s,s.mode==2?jst()%1440:-1,confirm);
}
static bool save_led(hw678_led_t s){
 if(!led_valid(s)||atomic_exchange(&saving,true))return false;
 uint32_t value=led_pack(s);
 bool ok=value==led_word;
 nvs_handle_t h;
 if(!ok && nvs_open("homehub",NVS_READWRITE,&h)==ESP_OK){
  ok=nvs_set_u32(h,"curtain_led",value)==ESP_OK && nvs_commit(h)==ESP_OK;
  if(ok)led_word=value;
  nvs_close(h);
 }
 saving=false;
 return ok;
}
static bool valid(int p){
 int a=p&65535,b=(unsigned)p>>16;
 return (a<1440||a==65535)&&(b<1440||b==65535)&&(a!=b||a==65535);
}
static bool save_plan(int p){
 if(!valid(p)||atomic_exchange(&saving,true))return false;
 nvs_handle_t h;
 bool ok=false;
 if(nvs_open("homehub",NVS_READWRITE,&h)==ESP_OK){
  ok=nvs_set_i32(h,"curtain_time",p)==ESP_OK&&nvs_commit(h)==ESP_OK;
  if(ok)plan=p;
  nvs_close(h);
 }
 saving=false;
 return ok;
}
void web_tick(void){
 static int seen=-1;
 int now=jst(),p=plan;
 if(now<=seen)return;
 seen=now;
 int m=now%1440;
 if(!updating&&(m==(p&65535)||m==((unsigned)p>>16))){
  if(!request_move(m!=(p&65535)))printf("@TIMER BUSY\n");
 }
}
static bool host_ok(httpd_req_t *r){
 char host[64],ip[16];
 esp_netif_ip_info_t a;
 if(httpd_req_get_hdr_value_str(r,"Host",host,sizeof host)!=ESP_OK)return false;
 char *port=strchr(host,':');
 if(port){
  if(strcmp(port,":80")&&strcmp(port,":443"))return false;
  *port=0;
 }
 if(!strcasecmp(host,"curtain.local"))return true;
 if(!station||esp_netif_get_ip_info(station,&a)!=ESP_OK||!a.ip.addr)return false;
 snprintf(ip,sizeof ip,IPSTR,IP2STR(&a.ip));
 return !strcmp(host,ip);
}
static bool origin_ok(httpd_req_t *r){
 if(!httpd_req_get_hdr_value_len(r,"Origin"))return true;
 char host[64],origin[80];
 if(httpd_req_get_hdr_value_str(r,"Host",host,sizeof host)!=ESP_OK||
    httpd_req_get_hdr_value_str(r,"Origin",origin,sizeof origin)!=ESP_OK)return false;
 return (!strncmp(origin,"http://",7)&&!strcasecmp(origin+7,host))||
        (!strncmp(origin,"https://",8)&&!strcasecmp(origin+8,host));
}
static void snapshot(char *out,size_t cap){
 int l,b,m,a,t=sample_status(&l,&b,&m,&a),now=seconds(),h=hue,p=plan,ttl=armed-now;
 hw678_led_t light=led_unpack(led_word);
 wifi_ap_record_t ap;
 int rssi=esp_wifi_sta_get_ap_info(&ap)==ESP_OK?ap.rssi:0;
 snprintf(out,cap,"{\"version\":\"%.31s\",\"uptime\":%d,\"heap\":%u,\"rssi\":%d,\"muse\":%d,\"hueAge\":%d,"
  "\"level\":%d,\"battery\":%d,\"moving\":%d,\"age\":%d,\"last\":%d,\"ble\":\"%s\",\"open\":%d,\"close\":%d,\"jst\":%d,\"armed\":%d,\"led\":[%d,%d,%d,%d]}",
  esp_app_get_description()->version,now,(unsigned)esp_get_free_heap_size(),rssi,!!noise_ctrl_is_connected(),
  h<0?-1:now-h,l,b,m,t<0?-1:now-t,a,result(),(int)(int16_t)p,(int)(int16_t)((unsigned)p>>16),jst()%1440,ttl>0?ttl:0,
  light.percent,light.mode,light.start,light.end);
}
esp_err_t live(httpd_req_t *r){
 if(r->method==HTTP_GET)return host_ok(r)&&origin_ok(r)?ESP_OK:ESP_FAIL;
 uint8_t data[8];
 httpd_ws_frame_t f={.payload=data};
 if(httpd_ws_recv_frame(r,&f,sizeof data)!=ESP_OK||f.type!=HTTPD_WS_TYPE_TEXT||f.len!=6||memcmp(data,"status",6))return ESP_FAIL;
 char buf[448];snapshot(buf,sizeof buf);
 f.payload=(uint8_t*)buf;f.len=strlen(buf);f.final=true;
 return httpd_ws_send_frame(r,&f);
}
static esp_err_t fail(httpd_req_t *r,const char *status,const char *why){
 httpd_resp_set_status(r,status);
 httpd_resp_set_hdr(r,"Connection","close");
 httpd_resp_sendstr(r,why);
 return ESP_FAIL;
}
static int version(const char *s){
 unsigned x,y,z;
 if(sscanf(s,"%3u.%3u.%3u",&x,&y,&z)!=3||x>999||y>999||z>999)return -1;
 return (int)(x*1000000+y*1000+z);
}
static esp_err_t update(httpd_req_t *r){
 const esp_partition_t *slot=esp_ota_get_next_update_partition(NULL);
 if(!slot||r->content_len<4096||r->content_len>slot->size)return fail(r,"400 Bad Request","SIZE");
 if(!configured()||!noise_ctrl_is_connected()||atomic_exchange(&armed,0)<=seconds()||atomic_exchange(&updating,true))
  return fail(r,"403 Forbidden","LOCKED");
 esp_ota_handle_t h;
 const char *error="BEGIN";
 if(esp_ota_begin(slot,OTA_WITH_SEQUENTIAL_WRITES,&h)==ESP_OK){
  size_t left=r->content_len;
  int deadline=seconds()+180;
  uint8_t buf[1536];
  while(left&&seconds()<deadline){
   int n=httpd_req_recv(r,(char*)buf,left>sizeof buf?sizeof buf:left);
   if(n<=0||esp_ota_write(h,buf,n)!=ESP_OK)break;
   left-=n;
  }
  esp_app_desc_t next;
  const esp_app_desc_t *old=esp_app_get_description();
  if(left){esp_ota_abort(h);error="TRANSFER";}
  else if(esp_ota_end(h)!=ESP_OK)error="SIGNATURE";
  else if(esp_ota_get_partition_description(slot,&next)!=ESP_OK||
          strncmp(next.project_name,old->project_name,sizeof next.project_name)||
          version(next.version)<=version(old->version))error="VERSION";
  else if(esp_ota_set_boot_partition(slot)!=ESP_OK)error="BOOT";
  else{
   httpd_resp_sendstr(r,"{\"restart\":true}");
   vTaskDelay(pdMS_TO_TICKS(800));
   esp_restart();
  }
 }
 updating=false;
 return fail(r,"400 Bad Request",error);
}
static int number(const char *s,int max){
 if(!*s)return -2;
 int v=0;
 while(*s){
  if(*s<'0'||*s>'9')return -2;
  v=v*10+*s++-'0';
  if(v>max)return -2;
 }
 return v;
}
static int minute(const char *s){return !strcmp(s,"off")?-1:number(s,1439);}
esp_err_t dashboard(httpd_req_t *r){
 if(!host_ok(r)||!origin_ok(r))return fail(r,"403 Forbidden","HOST");
 httpd_resp_set_hdr(r,"Cache-Control","no-store");
 if(r->method==HTTP_GET&&!r->content_len){
  if(!strcmp(r->uri,"/")){
   httpd_resp_set_type(r,"text/html; charset=utf-8");
   httpd_resp_set_hdr(r,"Content-Security-Policy","default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'self' ws://curtain.local wss://curtain.local; frame-ancestors 'none'; base-uri 'none'");
   return httpd_resp_sendstr(r,ui);
  }
  if(!strcmp(r->uri,"/v1/status")){
   char out[448];snapshot(out,sizeof out);httpd_resp_set_type(r,"application/json");
   return httpd_resp_sendstr(r,out);
  }
 }
 char header[4];
 if(strncmp(r->uri,"/v1/",4)||r->method!=HTTP_POST||httpd_req_get_hdr_value_str(r,"X-Curtain",header,sizeof header)!=ESP_OK||strcmp(header,"1"))
  return fail(r,"403 Forbidden","HEADER");
 httpd_resp_set_type(r,"application/json");
 if(!strcmp(r->uri,"/v1/update"))return update(r);
 if(r->content_len||updating)return fail(r,"400 Bad Request","REQUEST");
 const char *path=r->uri+4;
 int v=-3;
 if(!strcmp(path,"open"))v=100;
 else if(!strcmp(path,"close"))v=0;
 else if(!strcmp(path,"stop"))v=-1;
 else if(!strcmp(path,"refresh"))v=-2;
 else if(!strncmp(path,"position/",9)){
  v=number(path+9,100);
  if(v<0)return fail(r,"400 Bad Request","POSITION");
 }else if(!strncmp(path,"led/",4)){
  char args[16];
  if(strlen(path+4)>=sizeof args)return fail(r,"400 Bad Request","LED");
  strcpy(args,path+4);
  char *next=args;
  int v[4];
  for(int i=0;i<4;i++){
   char *token=strsep(&next,"/");
   if(!token || (v[i]=number(token,1439))<0)return fail(r,"400 Bad Request","LED");
  }
  hw678_led_t light={v[0],v[1],v[2],v[3]};
  if(next || !led_valid(light))return fail(r,"400 Bad Request","LED");
  if(!save_led(light))return fail(r,"503 Service Unavailable","SAVE");
  return httpd_resp_sendstr(r,"{\"saved\":true}");
 }else if(!strncmp(path,"schedule/",9)){
  char args[12];
  if(strlen(path+9)>=sizeof args)return fail(r,"400 Bad Request","TIME");
  strcpy(args,path+9);
  char *sep=strchr(args,'/');
  if(!sep)return fail(r,"400 Bad Request","TIME");
  *sep=0;
  int a=minute(args),b=minute(sep+1);
  if(a< -1||b< -1||!save_plan((int)((uint16_t)a|((uint32_t)(uint16_t)b<<16))))return fail(r,"400 Bad Request","TIME");
  return httpd_resp_sendstr(r,"{\"saved\":true}");
 }
 if(v==-3)return httpd_resp_send_404(r);
 if(!request_target(v))return fail(r,"409 Conflict","BUSY");
 httpd_resp_set_status(r,"202 Accepted");
 return httpd_resp_sendstr(r,"{\"queued\":true}");
}
// Small IPv4 responder for the single curtain.local A record.
static void mdns_task(void *arg){
 const uint8_t name[]="\007curtain\005local";
 for(;;){
  int fd=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
  struct sockaddr_in local={.sin_family=AF_INET,.sin_port=htons(5353)};
  struct ip_mreq group={.imr_multiaddr.s_addr=inet_addr("224.0.0.251")};
  int one=1;
  uint8_t ttl=255;
  struct timeval wait={.tv_sec=5};
  esp_netif_ip_info_t ip;
  if(fd>=0&&esp_netif_get_ip_info(station,&ip)==ESP_OK&&ip.ip.addr){
   setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&one,sizeof one);
   setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&wait,sizeof wait);
   setsockopt(fd,IPPROTO_IP,IP_MULTICAST_TTL,&ttl,sizeof ttl);
   group.imr_interface.s_addr=ip.ip.addr;
   if(!bind(fd,(void*)&local,sizeof local)&&!setsockopt(fd,IPPROTO_IP,IP_ADD_MEMBERSHIP,&group,sizeof group)){
    while(esp_netif_get_ip_info(station,&ip)==ESP_OK&&ip.ip.addr==group.imr_interface.s_addr){
     uint8_t q[512];
     struct sockaddr_in from;
     socklen_t len=sizeof from;
     int n=recvfrom(fd,q,sizeof q,0,(void*)&from,&len);
     if(n<31||q[2]&128||!q[5]||q[26]||strncasecmp((char*)q+12,(char*)name,14)||
        q[27]||(q[28]!=1&&q[28]!=255)||q[30]!=1||((ip.ip.addr^from.sin_addr.s_addr)&ip.netmask.addr))continue;
     uint8_t ans[41]={0,0,0x84,0,0,0,0,1,0,0,0,0};
     memcpy(ans+12,name,15);
     const uint8_t rr[]={0,1,128,1,0,0,0,60,0,4};
     memcpy(ans+27,rr,sizeof rr);
     memcpy(ans+37,&ip.ip.addr,4);
     if(from.sin_port!=local.sin_port){ans[0]=q[0];ans[1]=q[1];ans[29]=0;}
     else if(!(q[29]&128))from.sin_addr=group.imr_multiaddr;
     sendto(fd,ans,sizeof ans,0,(void*)&from,sizeof from);
    }
   }
  }
  if(fd>=0)close(fd);
  vTaskDelay(pdMS_TO_TICKS(5000));
 }
}
void web_start(void){
 esp_sntp_config_t clock_cfg=ESP_NETIF_SNTP_DEFAULT_CONFIG(CONFIG_HOMEHUB_SNTP_SERVER);
 clock_cfg.sync_cb=synced_now;
 if(esp_netif_sntp_init(&clock_cfg)!=ESP_OK)printf("@CLOCK UNAVAILABLE\n");
 nvs_handle_t h;
 int32_t p;
 if(nvs_open("homehub",NVS_READONLY,&h)==ESP_OK){
  if(nvs_get_i32(h,"curtain_time",&p)==ESP_OK&&valid(p))plan=p;
  nvs_close(h);
 }
 xTaskCreate(mdns_task,"curtain_dns",4096,NULL,3,NULL);
}
