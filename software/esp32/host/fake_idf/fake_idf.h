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
#include <span>
#include <string>
#include <string_view>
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

// Thrown by the tests when app_main returns, which the firmware's endless main loop never should.
struct app_main_returned {};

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
    std::map<std::string, std::string, std::less<>> headers;
    int timeout_ms = 0;
    bool has_crt_bundle = false;
};

// GPIO: levels written by the firmware, or set by the test for inputs.
struct gpio_state {
    std::map<int, int> level;
    std::map<int, int> direction;
    std::map<int, int> interrupt_type;
    std::map<int, bool> interrupt_enabled;
    esp_err_t set_level_result = ESP_OK;
    int adc_raw = 0;
};

// Time and scheduling.
struct clock_state {
    int64_t now_us = 0;
    uint64_t delayed_ticks = 0;
    std::vector<TickType_t> delays;
    std::function<void(TickType_t)> on_delay;
    int wdt_resets = 0;
};

struct nvs_state {
    std::deque<esp_err_t> flash_init_results;  // then ESP_OK
    int erases = 0;
    bool namespace_present = false;
    std::string opened_namespace;
    std::map<std::string, std::string, std::less<>> strings;
    std::map<std::string, uint32_t, std::less<>> u32;
    int open_handles = 0;
};

// WiFi and events.
struct wifi_state {
    bool access_point_up = true;
    int connect_calls = 0;
    int starts = 0;
    std::string ssid;
    std::string password;
    int mode = -1;
    int storage = -1;
    esp_err_t init_result = ESP_OK;
    struct handler {
        esp_event_base_t base;
        int32_t id;
        bound_event_handler fn;
    };
    std::vector<handler> event_handlers;
};

struct http_state {
    std::deque<http_reply> replies;  // empty: the request times out
    std::vector<http_request> requests;
    bool init_fails = false;
    esp_err_t set_header_result = ESP_OK;
    size_t chunk = 16;  // the body reaches the event handler in pieces of this size
    int open_clients = 0;
};

// SPI: the device on the bus sees every transaction's bytes and overwrites them with what it answers.
struct spi_state {
    std::function<void(std::span<uint8_t> bytes)> device;
    esp_err_t transmit_result = ESP_OK;
    std::set<int> buses_in_use;
    int devices = 0;
};

struct state {
    std::vector<log_line> logs;
    gpio_state gpio;
    clock_state clock;
    nvs_state nvs;
    wifi_state wifi;
    http_state http;
    spi_state spi;
};

state& st();
void reset();

// Delivers an event to the handlers registered for it, as the default event loop would.
void post_event(esp_event_base_t base, int32_t id);

bool logged(std::string_view needle);
size_t count_logged(std::string_view needle);

}  // namespace fake_idf

#endif
