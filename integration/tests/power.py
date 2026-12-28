"""Run inside the ESP-IDF container in the patched esp32 directory."""
from pathlib import Path
import subprocess, tempfile
config = set(Path('build-hw678-n16r8/sdkconfig').read_text().splitlines())
for setting in ['PM_ENABLE','BT_CTRL_MODEM_SLEEP','BT_CTRL_LPCLK_SEL_MAIN_XTAL','SECURE_SIGNED_ON_UPDATE']:
    assert 'CONFIG_'+setting+'=y' in config, setting
for setting in ['PM_DFS_INIT_AUTO','FREERTOS_USE_TICKLESS_IDLE','HOMEHUB_WIFI_MIN_MODEM']:
    assert 'CONFIG_'+setting+'=y' not in config, setting
src = Path('main/wifi_mgr.c').read_text()
assert 'hw678_power_link(true)' in src.split('id == IP_EVENT_STA_GOT_IP')[1].split('s_retry = 0;')[0]
assert 'hw678_power_link(false)' in src.split('id == WIFI_EVENT_STA_DISCONNECTED')[1].split('s_ip_lost_us =')[0]
test = r'''
#include <stdbool.h>
#include <assert.h>
#define CONFIG_PM_ENABLE 1
#define CONFIG_BT_CTRL_MODEM_SLEEP 1
#define CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ 240
#define ESP_OK 0
typedef int esp_err_t;
typedef struct {int min_freq_mhz,max_freq_mhz; bool light_sleep_enable;} esp_pm_config_t;
static esp_pm_config_t cpu;
enum {WIFI_PS_NONE, WIFI_PS_MIN_MODEM};
static int ps,fail,warnings;
#define ESP_LOGW(...) (++warnings)
static int esp_wifi_set_ps(int mode) {ps=mode; return fail;}
static int esp_pm_configure(const esp_pm_config_t *cfg){cpu=*cfg;return fail;}
#include "hw678_power.h"
int main(void){
 for(int i=0;i<4;i++){
  hw678_power_link(true);
  assert(cpu.min_freq_mhz==80 && cpu.max_freq_mhz==240 && !cpu.light_sleep_enable);
  assert(ps==WIFI_PS_MIN_MODEM);
  hw678_power_link(false);
  assert(cpu.min_freq_mhz==240 && cpu.max_freq_mhz==240 && !cpu.light_sleep_enable);
  assert(ps==WIFI_PS_NONE);
 }
 assert(!warnings);
 fail=1;
 hw678_power_link(true);
 assert(warnings==2);
}
'''
with tempfile.TemporaryDirectory() as temp:
    for name in ['esp_log.h','esp_pm.h','esp_wifi.h']:
        (Path(temp)/name).touch()
    binary=Path(temp)/'test'
    subprocess.run(['cc','-Wall','-Werror','-I'+temp,'-Imain','-x','c','-','-o',binary],input=test,text=True,check=True)
    subprocess.run([binary],check=True)
print('Power build settings, transitions and error paths passed')
