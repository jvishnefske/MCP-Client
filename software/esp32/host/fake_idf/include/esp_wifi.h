// Host stand-in for ESP-IDF's esp_wifi.h (v4.4 reason codes): a station that gets an IP when the test's AP is up.
// The firmware uses ESP-IDF's enumerations as plain integers, so here each enumeration is an integer type with a
// constant per enumerator. The settings' byte arrays are std::arrays of the same size (the firmware indexes them
// and takes their size, which works on both).
#ifndef FAKE_IDF_ESP_WIFI_H
#define FAKE_IDF_ESP_WIFI_H

#include <stdint.h>

#include <array>

#include "esp_err.h"
#include "esp_event.h"

extern const esp_event_base_t WIFI_EVENT;
using wifi_event_t = int32_t;  // event ids are int32_t
constexpr wifi_event_t WIFI_EVENT_STA_START = 2;
constexpr wifi_event_t WIFI_EVENT_STA_STOP = 3;
constexpr wifi_event_t WIFI_EVENT_STA_CONNECTED = 4;
constexpr wifi_event_t WIFI_EVENT_STA_DISCONNECTED = 5;

using wifi_err_reason_t = int;
constexpr wifi_err_reason_t WIFI_REASON_UNSPECIFIED = 1;
constexpr wifi_err_reason_t WIFI_REASON_AUTH_EXPIRE = 2;
constexpr wifi_err_reason_t WIFI_REASON_AUTH_LEAVE = 3;
constexpr wifi_err_reason_t WIFI_REASON_ASSOC_EXPIRE = 4;
constexpr wifi_err_reason_t WIFI_REASON_ASSOC_TOOMANY = 5;
constexpr wifi_err_reason_t WIFI_REASON_NOT_AUTHED = 6;
constexpr wifi_err_reason_t WIFI_REASON_NOT_ASSOCED = 7;
constexpr wifi_err_reason_t WIFI_REASON_ASSOC_LEAVE = 8;
constexpr wifi_err_reason_t WIFI_REASON_ASSOC_NOT_AUTHED = 9;
constexpr wifi_err_reason_t WIFI_REASON_DISASSOC_PWRCAP_BAD = 10;
constexpr wifi_err_reason_t WIFI_REASON_DISASSOC_SUPCHAN_BAD = 11;
constexpr wifi_err_reason_t WIFI_REASON_IE_INVALID = 13;
constexpr wifi_err_reason_t WIFI_REASON_MIC_FAILURE = 14;
constexpr wifi_err_reason_t WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT = 15;
constexpr wifi_err_reason_t WIFI_REASON_GROUP_KEY_UPDATE_TIMEOUT = 16;
constexpr wifi_err_reason_t WIFI_REASON_IE_IN_4WAY_DIFFERS = 17;
constexpr wifi_err_reason_t WIFI_REASON_GROUP_CIPHER_INVALID = 18;
constexpr wifi_err_reason_t WIFI_REASON_PAIRWISE_CIPHER_INVALID = 19;
constexpr wifi_err_reason_t WIFI_REASON_AKMP_INVALID = 20;
constexpr wifi_err_reason_t WIFI_REASON_UNSUPP_RSN_IE_VERSION = 21;
constexpr wifi_err_reason_t WIFI_REASON_INVALID_RSN_IE_CAP = 22;
constexpr wifi_err_reason_t WIFI_REASON_802_1X_AUTH_FAILED = 23;
constexpr wifi_err_reason_t WIFI_REASON_CIPHER_SUITE_REJECTED = 24;
constexpr wifi_err_reason_t WIFI_REASON_INVALID_PMKID = 53;
constexpr wifi_err_reason_t WIFI_REASON_BEACON_TIMEOUT = 200;
constexpr wifi_err_reason_t WIFI_REASON_NO_AP_FOUND = 201;
constexpr wifi_err_reason_t WIFI_REASON_AUTH_FAIL = 202;
constexpr wifi_err_reason_t WIFI_REASON_ASSOC_FAIL = 203;
constexpr wifi_err_reason_t WIFI_REASON_HANDSHAKE_TIMEOUT = 204;
constexpr wifi_err_reason_t WIFI_REASON_CONNECTION_FAIL = 205;

struct wifi_init_config_t {
    int magic;
};
#define WIFI_INIT_CONFIG_DEFAULT() {0x1F2F3F4F}

using wifi_storage_t = int;
constexpr wifi_storage_t WIFI_STORAGE_FLASH = 0;
constexpr wifi_storage_t WIFI_STORAGE_RAM = 1;

using wifi_mode_t = int;
constexpr wifi_mode_t WIFI_MODE_NULL = 0;
constexpr wifi_mode_t WIFI_MODE_STA = 1;
constexpr wifi_mode_t WIFI_MODE_AP = 2;
constexpr wifi_mode_t WIFI_MODE_APSTA = 3;

using wifi_interface_t = int;
constexpr wifi_interface_t WIFI_IF_STA = 0;
constexpr wifi_interface_t WIFI_IF_AP = 1;

struct wifi_sta_config_t {
    std::array<uint8_t, 32> ssid;
    std::array<uint8_t, 64> password;
};

struct wifi_ap_config_t {
    std::array<uint8_t, 32> ssid;
    std::array<uint8_t, 64> password;
    uint8_t ssid_len;
};

union wifi_config_t {
    wifi_ap_config_t ap;
    wifi_sta_config_t sta;
};

esp_err_t esp_wifi_init(const wifi_init_config_t* config);
esp_err_t esp_wifi_set_storage(wifi_storage_t storage);
esp_err_t esp_wifi_set_mode(wifi_mode_t mode);
esp_err_t esp_wifi_set_config(wifi_interface_t interface, const wifi_config_t* conf);
esp_err_t esp_wifi_start(void);
esp_err_t esp_wifi_connect(void);

#endif
