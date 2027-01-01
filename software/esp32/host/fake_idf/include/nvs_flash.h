// Host stand-in for ESP-IDF's nvs_flash.h.
#ifndef FAKE_IDF_NVS_FLASH_H
#define FAKE_IDF_NVS_FLASH_H

#include "esp_err.h"

esp_err_t nvs_flash_init(void);
esp_err_t nvs_flash_erase(void);

#endif
