#pragma once

#include "esp_log.h"
#include "esp_pm.h"
#include "esp_wifi.h"

#if !CONFIG_PM_ENABLE || !CONFIG_BT_CTRL_MODEM_SLEEP || CONFIG_HOMEHUB_WIFI_MIN_MODEM
#error "Use the HW678 power profile for DFS, Bluetooth modem sleep and awake Wi-Fi startup"
#endif

// Called only from the serialised ESP event loop. Keep the boot and join
// path at full frequency. No automatic light sleep or changes to DTIM.
static inline void hw678_power_link(bool online)
{
    const esp_pm_config_t cpu = {
        .min_freq_mhz = online ? 80 : CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ,
        .max_freq_mhz = CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ,
        .light_sleep_enable = false,
    };
    esp_err_t err = esp_wifi_set_ps(online ? WIFI_PS_MIN_MODEM : WIFI_PS_NONE);
    if (err != ESP_OK) {
        ESP_LOGW("hw678.pm", "Wi-Fi policy change failed: %s", esp_err_to_name(err));
    }
    err = esp_pm_configure(&cpu);
    if (err != ESP_OK) {
        ESP_LOGW("hw678.pm", "CPU policy change failed: %s", esp_err_to_name(err));
    }
}
