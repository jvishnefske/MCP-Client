// Host stand-in for ESP-IDF's esp_http_client.h: requests are recorded and answered from the test's script.
// The firmware uses ESP-IDF's enumerations as plain integers, so here each enumeration is an integer
// type with a constant per enumerator.
#ifndef FAKE_IDF_ESP_HTTP_CLIENT_H
#define FAKE_IDF_ESP_HTTP_CLIENT_H

#include "esp_crt_bundle.h"
#include "esp_err.h"

using esp_http_client_handle_t = struct esp_http_client*;

using esp_http_client_event_id_t = int;
constexpr esp_http_client_event_id_t HTTP_EVENT_ERROR = 0;
constexpr esp_http_client_event_id_t HTTP_EVENT_ON_CONNECTED = 1;
constexpr esp_http_client_event_id_t HTTP_EVENT_HEADERS_SENT = 2;
constexpr esp_http_client_event_id_t HTTP_EVENT_ON_HEADER = 3;
constexpr esp_http_client_event_id_t HTTP_EVENT_ON_DATA = 4;
constexpr esp_http_client_event_id_t HTTP_EVENT_ON_FINISH = 5;
constexpr esp_http_client_event_id_t HTTP_EVENT_DISCONNECTED = 6;

struct esp_http_client_event {
    esp_http_client_event_id_t event_id;
    esp_http_client_handle_t client;
    void* data;
    int data_len;
    void* user_data;
    char* header_key;
    char* header_value;
};
using esp_http_client_event_t = esp_http_client_event;

using http_event_handle_cb = esp_err_t (*)(esp_http_client_event_t* evt);

using esp_http_client_method_t = int;
constexpr esp_http_client_method_t HTTP_METHOD_GET = 0;
constexpr esp_http_client_method_t HTTP_METHOD_POST = 1;

struct esp_http_client_config_t {
    const char* url;
    esp_http_client_method_t method;
    int timeout_ms;
    http_event_handle_cb event_handler;
    void* user_data;
    esp_crt_bundle_attach_t crt_bundle_attach;
};

esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t* config);
esp_err_t esp_http_client_set_header(esp_http_client_handle_t client, const char* key, const char* value);
esp_err_t esp_http_client_perform(esp_http_client_handle_t client);
int esp_http_client_get_status_code(const esp_http_client* client);
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t client);

#endif
