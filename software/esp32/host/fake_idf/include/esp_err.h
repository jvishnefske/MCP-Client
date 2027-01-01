// Host stand-in for ESP-IDF's esp_err.h (v4.4 values), for the firmware tests only.
#ifndef FAKE_IDF_ESP_ERR_H
#define FAKE_IDF_ESP_ERR_H

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef int esp_err_t;

#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NO_MEM 0x101
#define ESP_ERR_INVALID_ARG 0x102
#define ESP_ERR_INVALID_STATE 0x103
#define ESP_ERR_INVALID_SIZE 0x104
#define ESP_ERR_NOT_FOUND 0x105
#define ESP_ERR_NOT_SUPPORTED 0x106
#define ESP_ERR_TIMEOUT 0x107

#define ESP_ERR_NVS_NOT_INITIALIZED 0x1101
#define ESP_ERR_NVS_NOT_FOUND 0x1102
#define ESP_ERR_NVS_TYPE_MISMATCH 0x1103
#define ESP_ERR_NVS_READ_ONLY 0x1104
#define ESP_ERR_NVS_NOT_ENOUGH_SPACE 0x1105
#define ESP_ERR_NVS_INVALID_NAME 0x1106
#define ESP_ERR_NVS_INVALID_HANDLE 0x1107
#define ESP_ERR_NVS_REMOVE_FAILED 0x1108
#define ESP_ERR_NVS_KEY_TOO_LONG 0x1109
#define ESP_ERR_NVS_PAGE_FULL 0x110a
#define ESP_ERR_NVS_INVALID_STATE 0x110b
#define ESP_ERR_NVS_INVALID_LENGTH 0x110c
#define ESP_ERR_NVS_NO_FREE_PAGES 0x110d
#define ESP_ERR_NVS_NEW_VERSION_FOUND 0x1110

#define ESP_ERR_WIFI_NOT_INIT 0x3001
#define ESP_ERR_WIFI_NOT_STARTED 0x3002
#define ESP_ERR_WIFI_IF 0x3004
#define ESP_ERR_WIFI_MODE 0x3005
#define ESP_ERR_WIFI_STATE 0x3006
#define ESP_ERR_WIFI_CONN 0x3007
#define ESP_ERR_WIFI_NVS 0x3008
#define ESP_ERR_WIFI_MAC 0x3009
#define ESP_ERR_WIFI_SSID 0x300A
#define ESP_ERR_WIFI_PASSWORD 0x300B
#define ESP_ERR_WIFI_TIMEOUT 0x300C
#define ESP_ERR_WIFI_WAKE_FAIL 0x300D

const char* esp_err_to_name(esp_err_t code);

// The real macro aborts; the fake reports the failed call to the test (fake_idf::esp_error_check_failed throws).
void fake_idf_error_check_failed(esp_err_t rc, const char* expr);
#define ESP_ERROR_CHECK(x)                                   \
    do {                                                     \
        esp_err_t fake_idf_rc_ = (x);                        \
        if (fake_idf_rc_ != ESP_OK) {                        \
            fake_idf_error_check_failed(fake_idf_rc_, #x);   \
        }                                                    \
    } while (0)

#endif
