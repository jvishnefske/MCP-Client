// Host stand-in for ESP-IDF's nvs.h: an in-memory key/value store the tests fill.
#ifndef FAKE_IDF_NVS_H
#define FAKE_IDF_NVS_H

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

using nvs_handle_t = uint32_t;
using nvs_open_mode_t = int;  // an enumeration in ESP-IDF
constexpr nvs_open_mode_t NVS_READONLY = 0;
constexpr nvs_open_mode_t NVS_READWRITE = 1;

esp_err_t nvs_open(const char* name, nvs_open_mode_t open_mode, nvs_handle_t* out_handle);
esp_err_t nvs_get_str(nvs_handle_t handle, const char* key, char* out_value, size_t* length);
esp_err_t nvs_get_u32(nvs_handle_t handle, const char* key, uint32_t* out_value);
void nvs_close(nvs_handle_t handle);

#endif
