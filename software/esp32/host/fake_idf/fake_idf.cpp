// Host stand-ins for the ESP-IDF calls the MCP client firmware makes (see fake_idf.h).
#include "fake_idf.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <iostream>
#include <list>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string_view>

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

namespace {

// Holds a T that is built on first use and never destroyed: global firmware objects (the card reader's SPI
// device) still log and release devices from their destructors, after other statics are gone.
template <typename T>
union never_destroyed {
    T value;
    never_destroyed() : value() {}
    ~never_destroyed() {}
    never_destroyed(const never_destroyed&) = delete;
    never_destroyed& operator=(const never_destroyed&) = delete;
};

template <typename T>
T& immortal() {
    static never_destroyed<T> holder;
    return holder.value;
}

}  // namespace

namespace fake_idf {

state& st() {
    return immortal<state>();
}

void reset() {
    st() = state{};
}

void post_event(esp_event_base_t base, int32_t id) {
    // Copy: a handler may register more handlers.
    std::vector<wifi_state::handler> handlers = st().wifi.event_handlers;
    for (const wifi_state::handler& h : handlers) {
        if (h.base == base && (h.id == ESP_EVENT_ANY_ID || h.id == id)) {
            h.fn(base, id);
        }
    }
}

esp_err_t register_event_handler(esp_event_base_t event_base, int32_t event_id, bound_event_handler handler) {
    st().wifi.event_handlers.emplace_back(event_base, event_id, std::move(handler));
    return ESP_OK;
}

bool logged(std::string_view needle) {
    return count_logged(needle) != 0;
}

size_t count_logged(std::string_view needle) {
    return static_cast<size_t>(
        std::ranges::count_if(st().logs, [needle](const log_line& line) { return line.text.contains(needle); }));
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

[[noreturn]] void fake_idf_error_check_failed(esp_err_t rc, const char* expr) {
    throw fake_idf::error_check_failed{rc, expr};
}

namespace fake_idf {

log_arg make_log_arg(int value) {
    return make_log_arg(static_cast<long long>(value));
}
log_arg make_log_arg(long value) {
    return make_log_arg(static_cast<long long>(value));
}
log_arg make_log_arg(long long value) {
    return {log_arg::kind::signed_integer, value, static_cast<unsigned long long>(value), nullptr};
}
log_arg make_log_arg(unsigned int value) {
    return make_log_arg(static_cast<unsigned long long>(value));
}
log_arg make_log_arg(unsigned long value) {
    return make_log_arg(static_cast<unsigned long long>(value));
}
log_arg make_log_arg(unsigned long long value) {
    return {log_arg::kind::unsigned_integer, static_cast<long long>(value), value, nullptr};
}
log_arg make_log_arg(const char* value) {
    return {log_arg::kind::text, 0, 0, value};
}

namespace {

// One printf conversion: flags, width, precision and the conversion character.
struct conversion {
    bool left = false;
    bool zero = false;
    size_t width = 0;
    std::optional<size_t> precision;
    char type = 0;
};

[[noreturn]] void bad_format(std::string_view format, std::string_view why) {
    throw std::invalid_argument("fake esp_log: " + std::string(why) + " in \"" + std::string(format) + '"');
}

size_t read_number(std::string_view format, size_t& pos) {
    size_t n = 0;
    while (pos < format.size() && std::isdigit(static_cast<unsigned char>(format[pos])) != 0) {
        n = n * 10 + static_cast<size_t>(format[pos] - '0');
        pos++;
    }
    return n;
}

// Parses the conversion that starts after the '%' at pos; leaves pos after it.
conversion read_conversion(std::string_view format, size_t& pos) {
    conversion c;
    for (; pos < format.size() && (format[pos] == '-' || format[pos] == '0'); pos++) {
        c.left = c.left || format[pos] == '-';
        c.zero = c.zero || format[pos] == '0';
    }
    c.width = read_number(format, pos);
    if (pos < format.size() && format[pos] == '.') {
        pos++;
        c.precision = read_number(format, pos);
    }
    while (pos < format.size() && (format[pos] == 'h' || format[pos] == 'l' || format[pos] == 'z')) {
        pos++;  // the argument's own type is known
    }
    if (pos == format.size()) {
        bad_format(format, "unterminated conversion");
    }
    c.type = format[pos++];
    return c;
}

std::string digits(unsigned long long value, unsigned base, bool upper) {
    std::string out;
    do {
        const auto digit = static_cast<unsigned>(value % base);
        out.insert(out.begin(), static_cast<char>(digit < 10 ? '0' + digit : (upper ? 'A' : 'a') + digit - 10));
        value /= base;
    } while (value != 0);
    return out;
}

std::string integer_text(const conversion& c, const log_arg& arg, std::string_view format) {
    if (arg.type == log_arg::kind::text) {
        bad_format(format, "a string passed for an integer conversion");
    }
    std::string sign;
    std::string body;
    if (c.type == 'd' || c.type == 'i') {
        const bool negative = arg.type == log_arg::kind::signed_integer && arg.signed_value < 0;
        sign = negative ? "-" : "";
        body = digits(negative ? 0 - arg.unsigned_value : arg.unsigned_value, 10, false);
    } else {
        // printf reads the argument as unsigned int unless a length modifier says otherwise.
        const unsigned long long value = arg.unsigned_value & 0xffffffffULL;
        body = c.type == 'u' ? digits(value, 10, false) : digits(value, 16, c.type == 'X');
    }
    if (c.precision && body.size() < *c.precision) {
        body.insert(0, *c.precision - body.size(), '0');
    }
    if (c.zero && !c.left && !c.precision && sign.size() + body.size() < c.width) {
        body.insert(0, c.width - sign.size() - body.size(), '0');
    }
    return sign + body;
}

std::string conversion_text(const conversion& c, const log_arg& arg, std::string_view format) {
    switch (c.type) {
    case 'd':
    case 'i':
    case 'u':
    case 'x':
    case 'X':
        return integer_text(c, arg, format);
    case 'c':
        if (arg.type == log_arg::kind::text) {
            bad_format(format, "a string passed for %c");
        }
        return std::string(1, static_cast<char>(arg.unsigned_value));
    case 's': {
        if (arg.type != log_arg::kind::text) {
            bad_format(format, "an integer passed for %s");
        }
        std::string_view text = arg.text == nullptr ? "(null)" : arg.text;
        return std::string(c.precision ? text.substr(0, *c.precision) : text);
    }
    default:
        bad_format(format, std::string("unsupported conversion %") + c.type);
    }
}

std::string format_log(std::string_view format, std::initializer_list<log_arg> args) {
    std::string out;
    const log_arg* next = args.begin();
    size_t pos = 0;
    while (pos < format.size()) {
        const size_t percent = format.find('%', pos);
        out.append(format.substr(pos, percent - pos));
        if (percent == std::string_view::npos) {
            break;
        }
        pos = percent + 1;
        if (pos < format.size() && format[pos] == '%') {
            out.push_back('%');
            pos++;
            continue;
        }
        const conversion c = read_conversion(format, pos);
        if (next == args.end()) {
            bad_format(format, "too few arguments");
        }
        std::string text = conversion_text(c, *next++, format);
        if (text.size() < c.width) {
            text.insert(c.left ? text.size() : 0, c.width - text.size(), ' ');
        }
        out += text;
    }
    if (next != args.end()) {
        bad_format(format, "too many arguments");
    }
    return out;
}

}  // namespace

void record_log(esp_log_level_t level, const char* tag, const char* format, std::initializer_list<log_arg> args) {
    std::string text = format_log(format, args);
    if (getenv("FAKE_IDF_ECHO") != nullptr) {  // debugging aid: echo the firmware's log
        std::cout << '[' << tag << "] " << text << '\n';
    }
    st().logs.emplace_back(level, tag, std::move(text));
}

}  // namespace fake_idf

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
    return st().clock.now_us;
}

esp_err_t esp_task_wdt_reset(void) {
    st().clock.wdt_resets++;
    return ESP_OK;
}

esp_err_t esp_crt_bundle_attach(mbedtls_ssl_config*) {
    return ESP_OK;
}

// FreeRTOS
void vTaskDelay(TickType_t ticks_to_delay) {
    st().clock.delayed_ticks += ticks_to_delay;
    st().clock.delays.push_back(ticks_to_delay);
    if (st().clock.on_delay) {
        st().clock.on_delay(ticks_to_delay);
    }
}

struct fake_event_group {
    EventBits_t bits = 0;
};

EventGroupHandle_t xEventGroupCreate(void) {
    auto& groups = immortal<std::deque<fake_event_group>>();  // handles stay valid, like st()
    groups.emplace_back();
    return &groups.back();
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
    st().gpio.direction[gpio_num] = GPIO_MODE_DISABLE;
}

esp_err_t gpio_set_direction(gpio_num_t gpio_num, gpio_mode_t mode) {
    st().gpio.direction[gpio_num] = mode;
    return ESP_OK;
}

esp_err_t gpio_set_level(gpio_num_t gpio_num, uint32_t level) {
    if (st().gpio.set_level_result != ESP_OK) {
        return st().gpio.set_level_result;
    }
    st().gpio.level[gpio_num] = level ? 1 : 0;
    return ESP_OK;
}

int gpio_get_level(gpio_num_t gpio_num) {
    auto it = st().gpio.level.find(gpio_num);
    return it == st().gpio.level.end() ? 0 : it->second;
}

esp_err_t gpio_intr_enable(gpio_num_t gpio_num) {
    st().gpio.interrupt_enabled[gpio_num] = true;
    return ESP_OK;
}

esp_err_t gpio_intr_disable(gpio_num_t gpio_num) {
    st().gpio.interrupt_enabled[gpio_num] = false;
    return ESP_OK;
}

esp_err_t gpio_set_intr_type(gpio_num_t gpio_num, gpio_int_type_t intr_type) {
    st().gpio.interrupt_type[gpio_num] = intr_type;
    return ESP_OK;
}

esp_err_t adc1_config_width(adc_bits_width_t) {
    return ESP_OK;
}

esp_err_t adc1_config_channel_atten(adc1_channel_t, adc_atten_t) {
    return ESP_OK;
}

int adc1_get_raw(adc1_channel_t) {
    return st().gpio.adc_raw;
}

// SPI. Like ESP-IDF, a bus can be initialised once (until the test's reset(), which stands for a reboot).
// Device handles stay valid for the life of the process, so a device object that outlives a reset
// can still be removed.
struct spi_device_t {
    int cs_pin;
    bool added;
};

esp_err_t spi_bus_initialize(spi_host_device_t host, const spi_bus_config_t*, int) {
    if (st().spi.buses_in_use.contains(host)) {
        return ESP_ERR_INVALID_STATE;
    }
    st().spi.buses_in_use.insert(host);
    return ESP_OK;
}

esp_err_t spi_bus_free(spi_host_device_t host) {
    st().spi.buses_in_use.erase(host);
    return ESP_OK;
}

esp_err_t spi_bus_add_device(spi_host_device_t, const spi_device_interface_config_t* dev_config,
                             spi_device_handle_t* handle) {
    auto& devices = immortal<std::deque<spi_device_t>>();  // handles stay valid, like st()
    devices.emplace_back(dev_config->spics_io_num, true);
    *handle = &devices.back();
    st().spi.devices++;
    return ESP_OK;
}

esp_err_t spi_bus_remove_device(spi_device_handle_t handle) {
    if (handle != nullptr && handle->added) {
        handle->added = false;
        st().spi.devices--;
    }
    return ESP_OK;
}

esp_err_t spi_device_transmit(spi_device_handle_t, spi_transaction_t* trans_desc) {
    if (st().spi.transmit_result != ESP_OK) {
        return st().spi.transmit_result;
    }
    size_t bytes = trans_desc->length / 8;
    std::vector<uint8_t> buffer(bytes);
    memcpy(buffer.data(), trans_desc->tx_buffer, bytes);
    if (st().spi.device) {
        st().spi.device(buffer.data(), bytes);
    } else {
        std::fill(buffer.begin(), buffer.end(), 0);  // nothing drives MISO
    }
    memcpy(trans_desc->rx_buffer, buffer.data(), bytes);
    return ESP_OK;
}

// NVS
esp_err_t nvs_flash_init(void) {
    if (st().nvs.flash_init_results.empty()) {
        return ESP_OK;
    }
    esp_err_t rc = st().nvs.flash_init_results.front();
    st().nvs.flash_init_results.pop_front();
    return rc;
}

esp_err_t nvs_flash_erase(void) {
    st().nvs.erases++;
    return ESP_OK;
}

esp_err_t nvs_open(const char* name, nvs_open_mode_t, nvs_handle_t* out_handle) {
    if (!st().nvs.namespace_present) {
        return ESP_ERR_NVS_NOT_FOUND;
    }
    st().nvs.opened_namespace = name;
    st().nvs.open_handles++;
    *out_handle = 42;
    return ESP_OK;
}

esp_err_t nvs_get_str(nvs_handle_t, const char* key, char* out_value, size_t* length) {
    auto it = st().nvs.strings.find(key);
    if (it == st().nvs.strings.end()) {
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
    auto it = st().nvs.u32.find(key);
    if (it == st().nvs.u32.end()) {
        return ESP_ERR_NVS_NOT_FOUND;
    }
    *out_value = it->second;
    return ESP_OK;
}

void nvs_close(nvs_handle_t) {
    st().nvs.open_handles--;
}

// Events, netif and WiFi
const esp_event_base_t WIFI_EVENT = "WIFI_EVENT";
const esp_event_base_t IP_EVENT = "IP_EVENT";

esp_err_t esp_event_loop_create_default(void) {
    return ESP_OK;
}

esp_err_t esp_netif_init(void) {
    return ESP_OK;
}

esp_netif_t* esp_netif_create_default_wifi_sta(void) {
    return nullptr;
}

esp_err_t esp_wifi_init(const wifi_init_config_t*) {
    return st().wifi.init_result;
}

esp_err_t esp_wifi_set_storage(wifi_storage_t storage) {
    st().wifi.storage = storage;
    return ESP_OK;
}

esp_err_t esp_wifi_set_mode(wifi_mode_t mode) {
    st().wifi.mode = mode;
    return ESP_OK;
}

namespace {

// A NUL-padded settings field as a string: up to its first NUL, or all of it.
template <size_t N>
std::string field_text(const std::array<uint8_t, N>& field) {
    return {field.begin(), std::ranges::find(field, 0)};
}

}  // namespace

esp_err_t esp_wifi_set_config(wifi_interface_t, const wifi_config_t* conf) {
    st().wifi.ssid = field_text(conf->sta.ssid);
    st().wifi.password = field_text(conf->sta.password);
    return ESP_OK;
}

esp_err_t esp_wifi_start(void) {
    st().wifi.starts++;
    fake_idf::post_event(WIFI_EVENT, WIFI_EVENT_STA_START);
    return ESP_OK;
}

esp_err_t esp_wifi_connect(void) {
    st().wifi.connect_calls++;
    if (st().wifi.access_point_up) {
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

namespace {

// The open clients; a handle is the address of one, valid until esp_http_client_cleanup.
std::list<esp_http_client>& http_clients() {
    return immortal<std::list<esp_http_client>>();
}

}  // namespace

esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t* config) {
    if (st().http.init_fails) {
        return nullptr;
    }
    esp_http_client* client = &http_clients().emplace_back();
    client->config = *config;
    client->request.url = config->url;
    client->request.timeout_ms = config->timeout_ms;
    client->request.has_crt_bundle = config->crt_bundle_attach != nullptr;
    st().http.open_clients++;
    return client;
}

esp_err_t esp_http_client_set_header(esp_http_client_handle_t client, const char* key, const char* value) {
    if (st().http.set_header_result != ESP_OK) {
        return st().http.set_header_result;
    }
    client->request.headers[key] = value;
    return ESP_OK;
}

esp_err_t esp_http_client_perform(esp_http_client_handle_t client) {
    st().http.requests.push_back(client->request);
    if (st().http.replies.empty()) {
        return ESP_ERR_TIMEOUT;
    }
    fake_idf::http_reply reply = st().http.replies.front();
    st().http.replies.pop_front();
    if (reply.transport != ESP_OK) {
        return reply.transport;
    }
    esp_http_client_event_t evt = {};
    evt.client = client;
    evt.user_data = client->config.user_data;
    evt.event_id = HTTP_EVENT_ON_CONNECTED;
    client->config.event_handler(&evt);
    for (size_t offset = 0; offset < reply.body.size(); offset += st().http.chunk) {
        size_t n = std::min(st().http.chunk, reply.body.size() - offset);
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

int esp_http_client_get_status_code(const esp_http_client* client) {
    return client->status;
}

esp_err_t esp_http_client_cleanup(esp_http_client_handle_t client) {
    http_clients().remove_if([client](const esp_http_client& open) { return &open == client; });
    st().http.open_clients--;
    return ESP_OK;
}
