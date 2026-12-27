#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "driver/uart.h"
#include "esp_system.h"
#include "control.h"

esp_netif_t *station;
static bool active;
static volatile unsigned reason;
static nvs_handle_t store;
typedef struct {ble_addr_t addr; char ssid[33],pass[65];} config_t;
static void wifi_event(void *a,esp_event_base_t base,int32_t id,void *data){
 if(base==IP_EVENT && id==IP_EVENT_STA_GOT_IP){
  reason=0;
  if(!active){network_start();active=true;}
  show_status();
 }else if(id==WIFI_EVENT_STA_DISCONNECTED){
  reason=((wifi_event_sta_disconnected_t *)data)->reason;
  esp_wifi_connect();
 }else if(id==WIFI_EVENT_STA_START)esp_wifi_connect();
}
static void wifi(config_t *cfg){
 ESP_ERROR_CHECK(esp_netif_init());
 ESP_ERROR_CHECK(esp_event_loop_create_default());
 station=esp_netif_create_default_wifi_sta();
 wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();
 init.nvs_enable=0;
 ESP_ERROR_CHECK(esp_wifi_init(&init));
 ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
 ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,wifi_event,NULL));
 ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,wifi_event,NULL));
 wifi_config_t w={0};
 memcpy(w.sta.ssid,cfg->ssid,sizeof w.sta.ssid);
 memcpy(w.sta.password,cfg->pass,sizeof w.sta.password);
 w.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;
 w.sta.pmf_cfg.capable=true;
 w.sta.sae_pwe_h2e=WPA3_SAE_PWE_BOTH;
 ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
 ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA,&w));
 ESP_ERROR_CHECK(esp_wifi_start());
}
void show_status(void){
 esp_netif_ip_info_t ip={0};
 if(station)esp_netif_get_ip_info(station,&ip);
 printf("@HW678-CLOSE 1.2.0 %d " IPSTR " %u %s\n",configured(),IP2STR(&ip.ip),reason,result());
}
static bool decode(const char *p,char *dst,size_t max){
 size_t len=strlen(p);
 if(!len||len%2 || len>max*2)return false;
 for(size_t i=0;i<len;i+=2){
  const char *digits="0123456789abcdef";
  const char *a=strchr(digits,p[i]),*b=strchr(digits,p[i+1]);
  if(!a||!b)return false;
  dst[i/2]=((a-digits)<<4)|(b-digits);
  if(!dst[i/2])return false;
 }
 return true;
}
static void command(char *s){
 if(!strcmp(s,"STATUS"))show_status();
 else if(!strcmp(s,"DIAG"))printf("@TLS %s %lu\n",tls_ready()?"READY":"WAIT",(unsigned long)esp_get_free_heap_size());
 else if(!strcmp(s,"SCAN"))scan();
 else if((!strcmp(s,"CLOSE")||!strcmp(s,"OPEN")))printf(request_move(s[0]=='C')?"@QUEUED\n":"@BUSY\n");
 else if(!strcmp(s,"CLEAR")){
  if(nvs_erase_all(store)==ESP_OK&&nvs_commit(store)==ESP_OK){printf("@CLEARED\n");vTaskDelay(pdMS_TO_TICKS(200));esp_restart();}
 }else if(!strncmp(s,"SET ",4)){
  char *save=NULL,*idx=strtok_r(s+4," ",&save),*ssid=strtok_r(NULL," ",&save),*pw=strtok_r(NULL," ",&save);
  config_t cfg={0};
  if(!idx||!ssid||!pw||strlen(idx)>2||strspn(idx,"0123456789")!=strlen(idx)||
     !select_target(atoi(idx),&cfg.addr)||!decode(ssid,cfg.ssid,32)||!decode(pw,cfg.pass,63)||strlen(cfg.pass)<8||
     nvs_set_blob(store,"setup",&cfg,sizeof cfg)!=ESP_OK||nvs_commit(store)!=ESP_OK){printf("@INVALID\n");return;}
  printf("@SAVED\n");vTaskDelay(pdMS_TO_TICKS(300));esp_restart();
 }
}
void app_main(void){
 setvbuf(stdout,NULL,_IONBF,0);
 ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0,2048,0,0,NULL,0));
 ESP_ERROR_CHECK(nvs_flash_init());
 ESP_ERROR_CHECK(nvs_open("curtain",NVS_READWRITE,&store));
 config_t cfg={0};size_t n=sizeof cfg;
 bool saved=nvs_get_blob(store,"setup",&cfg,&n)==ESP_OK&&n==sizeof cfg;
 if(saved){set_target(cfg.addr);wifi(&cfg);}
 memset(&cfg,0,sizeof cfg);
 ble_start();
 show_status();
 char line[288];size_t used=0;
 while(true){
  uint8_t b;
  if(uart_read_bytes(UART_NUM_0,&b,1,pdMS_TO_TICKS(500))!=1)continue;
  if(b=='\n'){
   if(used<sizeof line){line[used]=0;command(line);}
   memset(line,0,sizeof line);used=0;
  }else if(b!='\r' && used<sizeof line)line[used++]=b;
 }
}
