#include "hw678.h"
#include "esp_pm.h"
#include "esp_wifi.h"
#include "config_store.h"
#include "ble_server.h"
#include "nvs.h"
#include "esp_system.h"
#include "hw678_commands.inc"

esp_netif_t *station;
static bool allowed(void){
 return !config_setup_held()&&config_setup_complete()&&config_is_provisioned()&&ble_server_is_synced();
}
void hw678_poll(void){
 static bool listening;
 if(!allowed())return;
 if(listening){web_tick();return;}
 if(!ready){
  nvs_handle_t h;
  if(nvs_open("homehub",NVS_READONLY,&h)!=ESP_OK)return;
  ble_addr_t addr={0};
  size_t size=sizeof addr;
  esp_err_t rc=nvs_get_blob(h,"curtain_ble",&addr,&size);
  nvs_close(h);
  if(rc==ESP_OK&&size==sizeof addr&&addr.type<=1)set_target(addr);
  if(xTaskCreate(run,"curtain",5632,NULL,5,&worker)!=pdPASS)return;
  ready=true;
 }
 if(!listening&&paired){
  station=esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  esp_netif_ip_info_t ip;
  if(station&&esp_netif_get_ip_info(station,&ip)==ESP_OK&&ip.ip.addr){
   listening=true;
   network_start();
  }
 }
}
// Only the wired console can bind. Match both candidate index and suffix.
bool hw678_console(const char *s){
 if(strncmp(s,"curtain.",8))return false;
 if(!strncmp(s,"curtain.wifi ",13)){hw678_wifi_add(s+13);return true;}
 if(!strcmp(s,"curtain.power")){
  esp_pm_config_t cfg={0};
  wifi_ps_type_t ps;
  if(esp_pm_get_configuration(&cfg)!=ESP_OK || esp_wifi_get_ps(&ps)!=ESP_OK){
   printf("@POWER WAIT\n");
   return true;
  }
  printf("@POWER cpu=%d-%dMHz wifi=%s light_sleep=%d ble_sleep_config=%d\n",
         cfg.min_freq_mhz,cfg.max_freq_mhz,
         ps==WIFI_PS_MIN_MODEM?"MIN_MODEM":ps==WIFI_PS_NONE?"NONE":"MAX_MODEM",
         (int)cfg.light_sleep_enable,CONFIG_BT_CTRL_MODEM_SLEEP);
  return true;
 }
 if(!strcmp(s,"curtain.url")){
  esp_netif_ip_info_t ip;
  if(station&&esp_netif_get_ip_info(station,&ip)==ESP_OK&&ip.ip.addr)printf("@URL http://" IPSTR "/\n",IP2STR(&ip.ip));
  else printf("@WAIT\n");
  return true;
 }
 if(!strcmp(s,"curtain.status")){
  printf("@CURTAIN %s %s %s\n",ready?(paired?"BOUND":"UNBOUND"):"WAIT",result(),tls_ready()?"HTTPS":"WAIT");
  return true;
 }
 if(!ready||!allowed()||busy||scanning){printf("@BUSY\n");return true;}
 if(!strcmp(s,"curtain.scan")&&!paired){scan();return true;}
 bool clear=!strcmp(s,"curtain.forget")&&paired;
 ble_addr_t found_addr={0};
 if(!clear){
  bool match=false;
  for(int i=0;!paired&&i<count;i++){
   ble_addr_t a=candidates[i];
   char expected[48];
   snprintf(expected,sizeof expected,"curtain.bind %d %02X%02X%02X",i,a.val[2],a.val[1],a.val[0]);
   if(!strcmp(expected,s)){found_addr=a;match=true;break;}
  }
  if(!match){printf("@INVALID\n");return true;}
 }
 nvs_handle_t h;
 if(nvs_open("homehub",NVS_READWRITE,&h)!=ESP_OK){printf("@INVALID\n");return true;}
 esp_err_t rc=clear?nvs_erase_key(h,"curtain_ble"):nvs_set_blob(h,"curtain_ble",&found_addr,sizeof found_addr);
 if(clear&&rc==ESP_OK){
  rc=nvs_erase_key(h,"curtain_time");
  if(rc==ESP_ERR_NVS_NOT_FOUND)rc=ESP_OK;
 }
 if(rc==ESP_OK)rc=nvs_commit(h);
 nvs_close(h);
 if(rc!=ESP_OK){printf("@INVALID\n");return true;}
 if(clear){
  ready=false;
  printf("@FORGOTTEN\n");
  vTaskDelay(pdMS_TO_TICKS(200));esp_restart();
 }else{set_target(found_addr);printf("@BOUND\n");}
 return true;
}
