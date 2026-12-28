#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_netif.h"
#include "host/ble_hs.h"
void set_target(ble_addr_t address);
bool request_move(bool close_it);
bool last_closed(void);
bool configured(void);
const char *result(void);
void network_start(void);
extern esp_netif_t *station;
#include "esp_http_server.h"
void tls_start(const char *id);
bool tls_ready(void);
bool install_routes(httpd_handle_t server,bool secure);
bool request_target(int value);
int sample_status(int *level,int *battery,int *moving,int *last_action);
void web_tick(void);
void web_start(void);
void hue_seen(void);
esp_err_t dashboard(httpd_req_t *r);
esp_err_t live(httpd_req_t *r);
