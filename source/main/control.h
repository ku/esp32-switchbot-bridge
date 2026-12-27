#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_netif.h"
#include "host/ble_hs.h"
void ble_start(void);
void scan(void);
bool select_target(unsigned index,ble_addr_t *address);
void set_target(ble_addr_t address);
bool request_move(bool close_it);
bool last_closed(void);
bool configured(void);
const char *result(void);
void network_start(void);
void show_status(void);
extern esp_netif_t *station;
#include "esp_http_server.h"
void tls_start(const char *id);
bool tls_ready(void);
bool install_routes(httpd_handle_t server,bool secure);
