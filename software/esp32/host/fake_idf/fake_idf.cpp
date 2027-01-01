// Host stand-ins for the ESP-IDF calls the MCP client firmware makes (see fake_idf.h).
#include "fake_idf.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>

#include "driver/adc.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"

namespace fake_idf {

state& st() {
    // Never destroyed: global firmware objects (the card reader's SPI device) still log from their destructors.
    static state* s = new state;
    return *s;
}

void reset() {
    st() = state{};
}

void post_event(esp_event_base_t base, int32_t id) {
    // Copy: a handler may register more handlers.
    std::vector<state::handler> handlers = st().event_handlers;
    for (const state::handler& h : handlers) {
        if (h.base == base && (h.id == ESP_EVENT_ANY_ID || h.id == id)) {
            h.fn(h.arg, base, id, nullptr);
        }
    }
}

bool logged(const std::string& needle) {
    return count_logged(needle) != 0;
}

size_t count_logged(const std::string& needle) {
    size_t n = 0;
    for (const log_line& line : st().logs) {
        if (line.text.find(needle) != std::string::npos) {
            n++;
        }
    }
    return n;
}

}  // namespace fake_idf

using fake_idf::st;

// esp_err.h / esp_log.h
const char* esp_err_to_name(esp_err_t code) {
    switch (code) {
    case ESP_OK:
        return "ESP_OK";
    case ESP_FAIL:
        return "ESP_FAIL";
    case ESP_ERR_INVALID_ARG:
        return "ESP_ERR_INVALID_ARG";
    case ESP_ERR_TIMEOUT:
        return "ESP_ERR_TIMEOUT";
    case ESP_ERR_NVS_NOT_FOUND:
        return "ESP_ERR_NVS_NOT_FOUND";
    default:
        return "UNKNOWN ERROR";
    }
}

void fake_idf_error_check_failed(esp_err_t rc, const char* expr) {
    throw fake_idf::error_check_failed{rc, expr};
}

void fake_idf_log(esp_log_level_t level, const char* tag, const char* format, ...) {
    char text[512];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    st().logs.push_back({level, tag, text});
    if (getenv("FAKE_IDF_ECHO") != nullptr) {  // debugging aid: echo the firmware's log
        printf("[%s] %s\n", tag, text);
    }
}

// esp_system.h, esp_heap_caps.h, esp_timer.h, esp_task_wdt.h, esp_crt_bundle.h
void esp_chip_info(esp_chip_info_t* out_info) {
    out_info->model = CHIP_ESP32;
    out_info->features = 0;
    out_info->cores = 2;
    out_info->revision = 3;
}

const char* esp_get_idf_version(void) {
    return "v4.4.5-host";
}

size_t heap_caps_get_free_size(uint32_t caps) {
    return caps == MALLOC_CAP_8BIT ? 123456 : 0;
}

int64_t esp_timer_get_time(void) {
    return st().now_us;
}

esp_err_t esp_task_wdt_reset(void) {
    st().wdt_resets++;
    return ESP_OK;
}

esp_err_t esp_crt_bundle_attach(void*) {
    return ESP_OK;
}

// FreeRTOS
void vTaskDelay(TickType_t ticks_to_delay) {
    st().delayed_ticks += ticks_to_delay;
    st().delays.push_back(ticks_to_delay);
    if (st().on_delay) {
        st().on_delay(ticks_to_delay);
    }
}

struct fake_event_group {
    EventBits_t bits = 0;
};

EventGroupHandle_t xEventGroupCreate(void) {
    static auto* groups = new std::deque<fake_event_group>;  // never destroyed, like st()
    groups->emplace_back();
    return &groups->back();
}

EventBits_t xEventGroupSetBits(EventGroupHandle_t group, EventBits_t bits) {
    group->bits |= bits;
    return group->bits;
}

EventBits_t xEventGroupClearBits(EventGroupHandle_t group, EventBits_t bits) {
    EventBits_t before = group->bits;
    group->bits &= ~bits;
    return before;
}

EventBits_t xEventGroupWaitBits(EventGroupHandle_t group, EventBits_t bits, BaseType_t clear_on_exit,
                                BaseType_t wait_for_all, TickType_t ticks_to_wait) {
    bool done = wait_for_all ? (group->bits & bits) == bits : (group->bits & bits) != 0;
    if (!done && ticks_to_wait == portMAX_DELAY) {
        throw fake_idf::blocked_forever{};
    }
    EventBits_t seen = group->bits;
    if (done && clear_on_exit) {
        group->bits &= ~bits;
    }
    return seen;
}

// GPIO and ADC
void gpio_pad_select_gpio(uint8_t gpio_num) {
    st().gpio_direction[gpio_num] = GPIO_MODE_DISABLE;
}

esp_err_t gpio_set_direction(gpio_num_t gpio_num, gpio_mode_t mode) {
    st().gpio_direction[gpio_num] = mode;
    return ESP_OK;
}

esp_err_t gpio_set_level(gpio_num_t gpio_num, uint32_t level) {
    if (st().gpio_set_level_result != ESP_OK) {
        return st().gpio_set_level_result;
    }
    st().gpio_level[gpio_num] = level ? 1 : 0;
    return ESP_OK;
}

int gpio_get_level(gpio_num_t gpio_num) {
    auto it = st().gpio_level.find(gpio_num);
    return it == st().gpio_level.end() ? 0 : it->second;
}

esp_err_t gpio_intr_enable(gpio_num_t gpio_num) {
    st().gpio_interrupt_enabled[gpio_num] = true;
    return ESP_OK;
}

esp_err_t gpio_intr_disable(gpio_num_t gpio_num) {
    st().gpio_interrupt_enabled[gpio_num] = false;
    return ESP_OK;
}

esp_err_t gpio_set_intr_type(gpio_num_t gpio_num, gpio_int_type_t intr_type) {
    st().gpio_interrupt_type[gpio_num] = intr_type;
    return ESP_OK;
}

esp_err_t adc1_config_width(adc_bits_width_t) {
    return ESP_OK;
}

esp_err_t adc1_config_channel_atten(adc1_channel_t, adc_atten_t) {
    return ESP_OK;
}

int adc1_get_raw(adc1_channel_t) {
    return st().adc_raw;
}

// SPI. Like ESP-IDF, a bus can be initialised once (until the test's reset(), which stands for a reboot).
// Device handles stay valid for the life of the process, so a device object that outlives a reset
// can still be removed.
struct spi_device_t {
    int cs_pin;
    bool added;
};

esp_err_t spi_bus_initialize(spi_host_device_t host, const spi_bus_config_t*, int) {
    if (st().spi_buses_in_use.count(host) != 0) {
        return ESP_ERR_INVALID_STATE;
    }
    st().spi_buses_in_use.insert(host);
    return ESP_OK;
}

esp_err_t spi_bus_free(spi_host_device_t host) {
    st().spi_buses_in_use.erase(host);
    return ESP_OK;
}

esp_err_t spi_bus_add_device(spi_host_device_t, const spi_device_interface_config_t* dev_config,
                             spi_device_handle_t* handle) {
    static auto* devices = new std::deque<spi_device_t>;  // never destroyed, like st()
    devices->push_back({dev_config->spics_io_num, true});
    *handle = &devices->back();
    st().spi_devices++;
    return ESP_OK;
}

esp_err_t spi_bus_remove_device(spi_device_handle_t handle) {
    if (handle != nullptr && handle->added) {
        handle->added = false;
        st().spi_devices--;
    }
    return ESP_OK;
}

esp_err_t spi_device_transmit(spi_device_handle_t, spi_transaction_t* trans_desc) {
    if (st().spi_transmit_result != ESP_OK) {
        return st().spi_transmit_result;
    }
    size_t bytes = trans_desc->length / 8;
    std::vector<uint8_t> buffer(bytes);
    memcpy(buffer.data(), trans_desc->tx_buffer, bytes);
    if (st().spi_device) {
        st().spi_device(buffer.data(), bytes);
    } else {
        std::fill(buffer.begin(), buffer.end(), 0);  // nothing drives MISO
    }
    memcpy(trans_desc->rx_buffer, buffer.data(), bytes);
    return ESP_OK;
}

// NVS
esp_err_t nvs_flash_init(void) {
    if (st().nvs_flash_init_results.empty()) {
        return ESP_OK;
    }
    esp_err_t rc = st().nvs_flash_init_results.front();
    st().nvs_flash_init_results.pop_front();
    return rc;
}

esp_err_t nvs_flash_erase(void) {
    st().nvs_erases++;
    return ESP_OK;
}

esp_err_t nvs_open(const char* name, nvs_open_mode_t, nvs_handle_t* out_handle) {
    if (!st().nvs_namespace_present) {
        return ESP_ERR_NVS_NOT_FOUND;
    }
    st().nvs_opened_namespace = name;
    st().nvs_open_handles++;
    *out_handle = 42;
    return ESP_OK;
}

esp_err_t nvs_get_str(nvs_handle_t, const char* key, char* out_value, size_t* length) {
    auto it = st().nvs_strings.find(key);
    if (it == st().nvs_strings.end()) {
        return ESP_ERR_NVS_NOT_FOUND;
    }
    size_t needed = it->second.size() + 1;
    if (out_value == nullptr) {
        *length = needed;
        return ESP_OK;
    }
    if (*length < needed) {
        return ESP_ERR_NVS_INVALID_LENGTH;
    }
    memcpy(out_value, it->second.c_str(), needed);
    *length = needed;
    return ESP_OK;
}

esp_err_t nvs_get_u32(nvs_handle_t, const char* key, uint32_t* out_value) {
    auto it = st().nvs_u32.find(key);
    if (it == st().nvs_u32.end()) {
        return ESP_ERR_NVS_NOT_FOUND;
    }
    *out_value = it->second;
    return ESP_OK;
}

void nvs_close(nvs_handle_t) {
    st().nvs_open_handles--;
}

// Events, netif and WiFi
const esp_event_base_t WIFI_EVENT = "WIFI_EVENT";
const esp_event_base_t IP_EVENT = "IP_EVENT";

esp_err_t esp_event_loop_create_default(void) {
    return ESP_OK;
}

esp_err_t esp_event_handler_register(esp_event_base_t event_base, int32_t event_id,
                                     esp_event_handler_t event_handler, void* event_handler_arg) {
    st().event_handlers.push_back({event_base, event_id, event_handler, event_handler_arg});
    return ESP_OK;
}

esp_err_t esp_netif_init(void) {
    return ESP_OK;
}

esp_netif_t* esp_netif_create_default_wifi_sta(void) {
    return nullptr;
}

esp_err_t esp_wifi_init(const wifi_init_config_t*) {
    return st().wifi_init_result;
}

esp_err_t esp_wifi_set_storage(wifi_storage_t storage) {
    st().wifi_storage = storage;
    return ESP_OK;
}

esp_err_t esp_wifi_set_mode(wifi_mode_t mode) {
    st().wifi_mode = mode;
    return ESP_OK;
}

esp_err_t esp_wifi_set_config(wifi_interface_t, wifi_config_t* conf) {
    st().wifi_ssid.assign(reinterpret_cast<const char*>(conf->sta.ssid),
                          strnlen(reinterpret_cast<const char*>(conf->sta.ssid), sizeof(conf->sta.ssid)));
    st().wifi_password.assign(reinterpret_cast<const char*>(conf->sta.password),
                              strnlen(reinterpret_cast<const char*>(conf->sta.password), sizeof(conf->sta.password)));
    return ESP_OK;
}

esp_err_t esp_wifi_start(void) {
    st().wifi_starts++;
    fake_idf::post_event(WIFI_EVENT, WIFI_EVENT_STA_START);
    return ESP_OK;
}

esp_err_t esp_wifi_connect(void) {
    st().wifi_connect_calls++;
    if (st().access_point_up) {
        fake_idf::post_event(IP_EVENT, IP_EVENT_STA_GOT_IP);
    }
    return ESP_OK;
}

// HTTP client
struct esp_http_client {
    esp_http_client_config_t config;
    fake_idf::http_request request;
    int status = 0;
};

esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t* config) {
    if (st().http_init_fails) {
        return nullptr;
    }
    auto* client = new esp_http_client{};
    client->config = *config;
    client->request.url = config->url;
    client->request.timeout_ms = config->timeout_ms;
    client->request.has_crt_bundle = config->crt_bundle_attach != nullptr;
    st().http_open_clients++;
    return client;
}

esp_err_t esp_http_client_set_header(esp_http_client_handle_t client, const char* key, const char* value) {
    if (st().http_set_header_result != ESP_OK) {
        return st().http_set_header_result;
    }
    client->request.headers[key] = value;
    return ESP_OK;
}

esp_err_t esp_http_client_perform(esp_http_client_handle_t client) {
    st().http_requests.push_back(client->request);
    if (st().http_replies.empty()) {
        return ESP_ERR_TIMEOUT;
    }
    fake_idf::http_reply reply = st().http_replies.front();
    st().http_replies.pop_front();
    if (reply.transport != ESP_OK) {
        return reply.transport;
    }
    esp_http_client_event_t evt = {};
    evt.client = client;
    evt.user_data = client->config.user_data;
    evt.event_id = HTTP_EVENT_ON_CONNECTED;
    client->config.event_handler(&evt);
    for (size_t offset = 0; offset < reply.body.size(); offset += st().http_chunk) {
        size_t n = std::min(st().http_chunk, reply.body.size() - offset);
        evt.event_id = HTTP_EVENT_ON_DATA;
        evt.data = &reply.body[offset];
        evt.data_len = static_cast<int>(n);
        client->config.event_handler(&evt);
    }
    evt.event_id = HTTP_EVENT_ON_FINISH;
    evt.data = nullptr;
    evt.data_len = 0;
    client->config.event_handler(&evt);
    client->status = reply.status;
    return ESP_OK;
}

int esp_http_client_get_status_code(esp_http_client_handle_t client) {
    return client->status;
}

esp_err_t esp_http_client_cleanup(esp_http_client_handle_t client) {
    delete client;
    st().http_open_clients--;
    return ESP_OK;
}
