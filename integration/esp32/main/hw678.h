#pragma once
#include <stdbool.h>
#include "cJSON.h"
void hw678_poll(void);
bool hw678_console(const char *line);
cJSON *hw678_command(const char *name, cJSON *params);
void hw678_arm(void);
void hw678_wifi_add(const char *payload);
