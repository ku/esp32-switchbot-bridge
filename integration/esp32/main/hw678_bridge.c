#include <string.h>
#include <stdio.h>
#include <strings.h>
#include <ctype.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_http_server.h"
#include "esp_mac.h"
#include "lwip/sockets.h"
#include "cJSON.h"
#include "hw678_control.h"

static char serial[13],uuid[48],uid[32],bridge_id[18];
// Only transient peer numbers go to UART. Do not print URLs, IPs or request bodies.
static uint32_t peers[12];
static portMUX_TYPE peer_lock=portMUX_INITIALIZER_UNLOCKED;
static int peer(uint32_t ip){
 int i;
 portENTER_CRITICAL(&peer_lock);
 for(i=0;i<12;i++)if(!peers[i]||peers[i]==ip){peers[i]=ip;break;}
 portEXIT_CRITICAL(&peer_lock);
 return i==12?0:i+1;
}
static bool address(char *ip){
 esp_netif_ip_info_t info;
 if(esp_netif_get_ip_info(station,&info)!=ESP_OK||!info.ip.addr)return false;
 snprintf(ip,16,IPSTR,IP2STR(&info.ip));return true;
}
static void discovery(void *arg){
 const char *group="239.255.255.250";
 while(1){
  int sock=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
  struct sockaddr_in bindaddr={.sin_family=AF_INET,.sin_port=htons(1900),.sin_addr.s_addr=INADDR_ANY};
  struct ip_mreq m={.imr_multiaddr.s_addr=inet_addr(group),.imr_interface.s_addr=INADDR_ANY};
  if(sock>=0 && !bind(sock,(void*)&bindaddr,sizeof bindaddr)&&!setsockopt(sock,IPPROTO_IP,IP_ADD_MEMBERSHIP,&m,sizeof m)){
   for(;;){
    char buf[1100],ip[16];
    struct sockaddr_in remote;socklen_t len=sizeof remote;
    int n=recvfrom(sock,buf,sizeof(buf)-1,0,(void*)&remote,&len);
    if(n<0)break;
    buf[n]=0;
    if(n<12||strncasecmp(buf,"M-SEARCH ",9)||!address(ip))continue;
    for(int i=0;i<n;i++)buf[i]=tolower((unsigned char)buf[i]);
    if(!strstr(buf,"ssdp:discover"))continue;
    const char *basic="urn:schemas-upnp-org:device:Basic:1";
    bool all=strstr(buf,"ssdp:all")!=NULL;
    const char *st[2]={"upnp:rootdevice",basic};
    bool reply[]={all||strstr(buf,"upnp:rootdevice"),all||strstr(buf,"urn:schemas-upnp-org:device:basic:1")};
    for(int k=0;k<2;k++){
     if(!reply[k])continue;
     n=snprintf(buf,sizeof buf,"HTTP/1.1 200 OK\r\nCACHE-CONTROL: max-age=100\r\nEXT:\r\nLOCATION: http://%s:80/description.xml\r\nSERVER: Linux/3.14.0 UPnP/1.0 IpBridge/1.24.0\r\nhue-bridgeid: %s\r\nST: %s\r\nUSN: uuid:%s::%s\r\n\r\n",ip,bridge_id,st[k],uuid,st[k]);
     int sent=sendto(sock,buf,n,0,(void*)&remote,len);
     printf("@NET %d SSDP %s %s\n",peer(remote.sin_addr.s_addr),k?"BASIC":"ROOT",sent==n?"SENT":"ERROR");
     printf("@DISCOVERY\n");
    }
   }
  }
  if(sock>=0)close(sock);
  vTaskDelay(pdMS_TO_TICKS(3000));
 }
}
static esp_err_t respond(httpd_req_t *r){
 char ip[16],out[1800];
 if(!address(ip))return ESP_FAIL;
 const char *uri=r->uri;
 httpd_resp_set_type(r,"application/json");
 if(r->method==HTTP_GET && !strcmp(uri,"/description.xml")){
  httpd_resp_set_type(r,"text/xml");
  snprintf(out,sizeof out,"<?xml version=\"1.0\" encoding=\"UTF-8\"?><root xmlns=\"urn:schemas-upnp-org:device-1-0\"><specVersion><major>1</major><minor>0</minor></specVersion><URLBase>http://%s:80/</URLBase><device><deviceType>urn:schemas-upnp-org:device:Basic:1</deviceType><friendlyName>Philips hue (%s)</friendlyName><manufacturer>Royal Philips Electronics</manufacturer><modelDescription>Philips hue Personal Wireless Lighting</modelDescription><modelName>Philips hue bridge 2012</modelName><modelNumber>929000226503</modelNumber><serialNumber>%s</serialNumber><UDN>uuid:%s</UDN><presentationURL>index.html</presentationURL></device></root>",ip,ip,serial,uuid);
  printf("@DESCRIBE\n");
  return httpd_resp_sendstr(r,out);
 }
 if(strncmp(uri,"/api",4)||(uri[4]&&uri[4]!='/'))return httpd_resp_send_404(r);
 char body[512]={0};
 if(r->content_len>=sizeof body)return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"size");
 int pos=0;
 while(pos<r->content_len){
  int n=httpd_req_recv(r,body+pos,r->content_len-pos);
  if(n<=0)return ESP_FAIL;
  pos+=n;
 }
 if(r->method==HTTP_POST && (!strcmp(uri,"/api")||!strcmp(uri,"/api/"))){
  return httpd_resp_sendstr(r,"[{\"success\":{\"username\":\"hw678local\"}}]");
 }
 const char *path=strstr(uri,"/lights");
 if(r->method==HTTP_PUT && path && !strcmp(path,"/lights/1/state")){
  if(strchr(body,'[')||!strchr(body,'{')||strchr(strchr(body,'{')+1,'{'))return httpd_resp_sendstr(r,"[]");
  cJSON *j=cJSON_ParseWithOpts(body,NULL,true);
  cJSON *on=cJSON_GetObjectItemCaseSensitive(j,"on");
  if(!cJSON_IsBool(on)){cJSON_Delete(j);return httpd_resp_sendstr(r,"[]");}
  bool trigger=cJSON_IsTrue(on);cJSON_Delete(j);
  if(!request_move(trigger))return httpd_resp_sendstr(r,"[{\"error\":{\"type\":901,\"address\":\"/lights/1/state/on\",\"description\":\"busy\"}}]");
  hue_seen();
  printf(trigger?"@ALEXA_ON\n":"@ALEXA_OFF\n");
  snprintf(out,sizeof out,"[{\"success\":{\"/lights/1/state/on\":%s}}]",trigger?"true":"false");
  return httpd_resp_sendstr(r,out);
 }
 if(r->method!=HTTP_GET)return httpd_resp_send_404(r);
 bool on_state=last_closed();
 char light[400];
 snprintf(light,sizeof light,"{\"state\":{\"on\":%s,\"bri\":%d,\"alert\":\"none\",\"reachable\":true},\"type\":\"Dimmable light\",\"name\":\"Curtain\",\"modelid\":\"LWB010\",\"manufacturername\":\"Philips\",\"uniqueid\":\"%s\",\"swversion\":\"1.3.0\"}",on_state?"true":"false",on_state?254:0,uid);
 if(path && !strcmp(path,"/lights/1"))return httpd_resp_sendstr(r,light);
 if(path){snprintf(out,sizeof out,"{\"1\":%s}",light);printf("@LIGHTS\n");}
 else {
  char cfg[350];
  snprintf(cfg,sizeof cfg,"{\"name\":\"HW678\",\"bridgeid\":\"%s\",\"ipaddress\":\"%s\",\"modelid\":\"BSB002\",\"swversion\":\"1941132080\",\"apiversion\":\"1.24.0\"}",bridge_id,ip);
  if(strstr(uri,"/config"))return httpd_resp_sendstr(r,cfg);
  snprintf(out,sizeof out,"{\"lights\":{\"1\":%s},\"groups\":{},\"config\":%s,\"sensors\":{},\"scenes\":{},\"schedules\":{},\"rules\":{}}",light,cfg);
 }
 return httpd_resp_sendstr(r,out);
}
static esp_err_t api(httpd_req_t *r){
 if(!strcmp(r->uri,"/")||!strncmp(r->uri,"/v1/",4))return dashboard(r);
 struct sockaddr_in addr={0};socklen_t len=sizeof addr;
 int id=0;
 if(!getpeername(httpd_req_to_sockfd(r),(struct sockaddr*)&addr,&len)&&addr.sin_family==AF_INET)id=peer(addr.sin_addr.s_addr);
 const char *u=r->uri;
 const char *kind=!strcmp(u,"/description.xml")?"XML":strstr(u,"/state")?"STATE":strstr(u,"/lights/")?"LIGHT":strstr(u,"/lights")?"LIST":strstr(u,"/config")?"CONFIG":!strncmp(u,"/api",4)?"API":"OTHER";
 const char *method=r->method==HTTP_PUT?"PUT":r->method==HTTP_POST?"POST":"GET";
 const char *proto=r->user_ctx?"HTTPS":"HTTP";
 printf("@NET %d %s %s %s\n",id,proto,method,kind);
 esp_err_t err=respond(r);
 printf("@NET %d %s TX %s\n",id,proto,err==ESP_OK?"DONE":"ERROR");
 return err;
}
bool install_routes(httpd_handle_t h,bool secure){
 static int marker;
 httpd_uri_t ws={.uri="/ws",.method=HTTP_GET,.handler=live,.is_websocket=true};
 if(httpd_register_uri_handler(h,&ws)!=ESP_OK)return false;
 httpd_method_t methods[]={HTTP_GET,HTTP_POST,HTTP_PUT};
 for(int i=0;i<3;i++){
  httpd_uri_t route={.uri="/*",.method=methods[i],.handler=api,.user_ctx=secure?&marker:NULL};
  if(httpd_register_uri_handler(h,&route)!=ESP_OK)return false;
 }
 return true;
}
void network_start(void){
 uint8_t m[6];ESP_ERROR_CHECK(esp_read_mac(m,ESP_MAC_WIFI_STA));
 snprintf(serial,sizeof serial,"%02x%02x%02x%02x%02x%02x",m[0],m[1],m[2],m[3],m[4],m[5]);
 snprintf(uuid,sizeof uuid,"2f402f80-da50-11e1-9b23-%s",serial);
 snprintf(uid,sizeof uid,"%02x:%02x:%02x:%02x:%02x:%02x:00:01-01",m[0],m[1],m[2],m[3],m[4],m[5]);
 snprintf(bridge_id,sizeof bridge_id,"%02X%02X%02XFFFE%02X%02X%02X",m[0],m[1],m[2],m[3],m[4],m[5]);
 httpd_config_t config=HTTPD_DEFAULT_CONFIG();
 config.uri_match_fn=httpd_uri_match_wildcard;config.stack_size=10240;
 config.lru_purge_enable=true;config.max_open_sockets=4;config.ctrl_port=32768;
 httpd_handle_t h=NULL;if(httpd_start(&h,&config)!=ESP_OK){printf("@NET HTTP_FAILED\n");return;}
 if(!install_routes(h,false)){printf("@NET HTTP_FAILED\n");return;}
 xTaskCreate(discovery,"ssdp",5120,NULL,4,NULL);
 tls_start(bridge_id);
 web_start();
}
