// Host stand-in for ESP-IDF's esp_task_wdt.h.
#ifndef FAKE_IDF_ESP_TASK_WDT_H
#define FAKE_IDF_ESP_TASK_WDT_H

#include "esp_err.h"

esp_err_t esp_task_wdt_reset(void);

#endif
