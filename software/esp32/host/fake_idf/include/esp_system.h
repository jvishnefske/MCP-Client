// Host stand-in for ESP-IDF's esp_system.h.
#ifndef FAKE_IDF_ESP_SYSTEM_H
#define FAKE_IDF_ESP_SYSTEM_H

#include <stdint.h>

#include "esp_err.h"

typedef enum { CHIP_ESP32 = 1 } esp_chip_model_t;

typedef struct {
    esp_chip_model_t model;
    uint32_t features;
    uint8_t cores;
    uint8_t revision;
} esp_chip_info_t;

void esp_chip_info(esp_chip_info_t* out_info);
const char* esp_get_idf_version(void);

#endif
