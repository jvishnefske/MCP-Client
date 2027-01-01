// Test-side control of the host ESP-IDF stand-ins in include/. Only the host tests link this;
// the firmware build uses the real ESP-IDF.
#ifndef FAKE_IDF_FAKE_IDF_H
#define FAKE_IDF_FAKE_IDF_H

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "esp_err.h"
#include "esp_event.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"

namespace fake_idf {

// Thrown by a scenario's delay hook to leave the firmware's endless main loop.
struct stop_app {};

// Thrown where the real ESP_ERROR_CHECK would abort.
struct error_check_failed {
    esp_err_t rc;
    std::string expression;
};

// Thrown where the real task would block forever (nothing left that could wake it).
struct blocked_forever {};

struct log_line {
    esp_log_level_t level;
    std::string tag;
    std::string text;
};

struct http_reply {
    esp_err_t transport = ESP_OK;  // what esp_http_client_perform returns
    int status = 200;
    std::string body;
};

struct http_request {
    std::string url;
    std::map<std::string, std::string> headers;
    int timeout_ms = 0;
    bool has_crt_bundle = false;
};

struct state {
    std::vector<log_line> logs;

    // GPIO: levels written by the firmware, or set by the test for inputs.
    std::map<int, int> gpio_level;
    std::map<int, int> gpio_direction;
    std::map<int, int> gpio_interrupt_type;
    std::map<int, bool> gpio_interrupt_enabled;
    esp_err_t gpio_set_level_result = ESP_OK;
    int adc_raw = 0;

    // Time and scheduling.
    int64_t now_us = 0;
    uint64_t delayed_ticks = 0;
    std::vector<TickType_t> delays;
    std::function<void(TickType_t)> on_delay;
    int wdt_resets = 0;

    // NVS.
    std::deque<esp_err_t> nvs_flash_init_results;  // then ESP_OK
    int nvs_erases = 0;
    bool nvs_namespace_present = false;
    std::string nvs_opened_namespace;
    std::map<std::string, std::string> nvs_strings;
    std::map<std::string, uint32_t> nvs_u32;
    int nvs_open_handles = 0;

    // WiFi and events.
    bool access_point_up = true;
    int wifi_connect_calls = 0;
    int wifi_starts = 0;
    std::string wifi_ssid;
    std::string wifi_password;
    int wifi_mode = -1;
    int wifi_storage = -1;
    esp_err_t wifi_init_result = ESP_OK;
    struct handler {
        esp_event_base_t base;
        int32_t id;
        esp_event_handler_t fn;
        void* arg;
    };
    std::vector<handler> event_handlers;

    // HTTP.
    std::deque<http_reply> http_replies;  // empty: the request times out
    std::vector<http_request> http_requests;
    bool http_init_fails = false;
    esp_err_t http_set_header_result = ESP_OK;
    size_t http_chunk = 16;  // the body reaches the event handler in pieces of this size
    int http_open_clients = 0;

    // SPI: the device on the bus sees every transaction's bytes and overwrites them with what it answers.
    std::function<void(uint8_t* bytes, size_t length)> spi_device;
    esp_err_t spi_transmit_result = ESP_OK;
    std::set<int> spi_buses_in_use;
    int spi_devices = 0;
};

state& st();
void reset();

// Delivers an event to the handlers registered for it, as the default event loop would.
void post_event(esp_event_base_t base, int32_t id);

bool logged(const std::string& needle);
size_t count_logged(const std::string& needle);

}  // namespace fake_idf

#endif
