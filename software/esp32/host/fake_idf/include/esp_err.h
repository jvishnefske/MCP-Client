// Host stand-in for ESP-IDF's esp_err.h (v4.4 values), for the firmware tests only. The error codes are
// constants rather than macros; the firmware only compares and passes them.
#ifndef FAKE_IDF_ESP_ERR_H
#define FAKE_IDF_ESP_ERR_H

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

using esp_err_t = int;

constexpr esp_err_t ESP_OK = 0;
constexpr esp_err_t ESP_FAIL = -1;
constexpr esp_err_t ESP_ERR_NO_MEM = 0x101;
constexpr esp_err_t ESP_ERR_INVALID_ARG = 0x102;
constexpr esp_err_t ESP_ERR_INVALID_STATE = 0x103;
constexpr esp_err_t ESP_ERR_INVALID_SIZE = 0x104;
constexpr esp_err_t ESP_ERR_NOT_FOUND = 0x105;
constexpr esp_err_t ESP_ERR_NOT_SUPPORTED = 0x106;
constexpr esp_err_t ESP_ERR_TIMEOUT = 0x107;

constexpr esp_err_t ESP_ERR_NVS_NOT_INITIALIZED = 0x1101;
constexpr esp_err_t ESP_ERR_NVS_NOT_FOUND = 0x1102;
constexpr esp_err_t ESP_ERR_NVS_TYPE_MISMATCH = 0x1103;
constexpr esp_err_t ESP_ERR_NVS_READ_ONLY = 0x1104;
constexpr esp_err_t ESP_ERR_NVS_NOT_ENOUGH_SPACE = 0x1105;
constexpr esp_err_t ESP_ERR_NVS_INVALID_NAME = 0x1106;
constexpr esp_err_t ESP_ERR_NVS_INVALID_HANDLE = 0x1107;
constexpr esp_err_t ESP_ERR_NVS_REMOVE_FAILED = 0x1108;
constexpr esp_err_t ESP_ERR_NVS_KEY_TOO_LONG = 0x1109;
constexpr esp_err_t ESP_ERR_NVS_PAGE_FULL = 0x110a;
constexpr esp_err_t ESP_ERR_NVS_INVALID_STATE = 0x110b;
constexpr esp_err_t ESP_ERR_NVS_INVALID_LENGTH = 0x110c;
constexpr esp_err_t ESP_ERR_NVS_NO_FREE_PAGES = 0x110d;
constexpr esp_err_t ESP_ERR_NVS_NEW_VERSION_FOUND = 0x1110;

constexpr esp_err_t ESP_ERR_WIFI_NOT_INIT = 0x3001;
constexpr esp_err_t ESP_ERR_WIFI_NOT_STARTED = 0x3002;
constexpr esp_err_t ESP_ERR_WIFI_IF = 0x3004;
constexpr esp_err_t ESP_ERR_WIFI_MODE = 0x3005;
constexpr esp_err_t ESP_ERR_WIFI_STATE = 0x3006;
constexpr esp_err_t ESP_ERR_WIFI_CONN = 0x3007;
constexpr esp_err_t ESP_ERR_WIFI_NVS = 0x3008;
constexpr esp_err_t ESP_ERR_WIFI_MAC = 0x3009;
constexpr esp_err_t ESP_ERR_WIFI_SSID = 0x300A;
constexpr esp_err_t ESP_ERR_WIFI_PASSWORD = 0x300B;
constexpr esp_err_t ESP_ERR_WIFI_TIMEOUT = 0x300C;
constexpr esp_err_t ESP_ERR_WIFI_WAKE_FAIL = 0x300D;

const char* esp_err_to_name(esp_err_t code);

// The real macro aborts; the fake reports the failed call to the test (fake_idf::esp_error_check_failed throws).
[[noreturn]] void fake_idf_error_check_failed(esp_err_t rc, const char* expr);
#define ESP_ERROR_CHECK(x)                                   \
    do {                                                     \
        esp_err_t fake_idf_rc_ = (x);                        \
        if (fake_idf_rc_ != ESP_OK) {                        \
            fake_idf_error_check_failed(fake_idf_rc_, #x);   \
        }                                                    \
    } while (0)

#endif
