#include "mcp_api.h"

#include <string.h>

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"

static const char* TAG = "mcp_api";
static const int HTTP_TIMEOUT_MS = 5000;
static const int MAX_ATTEMPTS = 2;

namespace {

struct response_buffer {
    char data[MCP_RESPONSE_MAX_LEN];
    size_t length;
    bool overflow;
};

esp_err_t on_http_event(esp_http_client_event_t* evt) {
    if (evt->event_id != HTTP_EVENT_ON_DATA || evt->user_data == nullptr || evt->data_len <= 0) {
        return ESP_OK;
    }
    response_buffer* buffer = static_cast<response_buffer*>(evt->user_data);
    size_t room = sizeof(buffer->data) - buffer->length;
    size_t n = static_cast<size_t>(evt->data_len);
    if (n > room) {
        buffer->overflow = true;
        n = room;
    }
    memcpy(buffer->data + buffer->length, evt->data, n);
    buffer->length += n;
    return ESP_OK;
}

// One GET request; fills buffer and status. Returns the transport result.
esp_err_t http_get(const char* url, response_buffer* buffer, int* status) {
    buffer->length = 0;
    buffer->overflow = false;
    *status = 0;

    esp_http_client_config_t config = {};
    config.url = url;
    config.method = HTTP_METHOD_GET;
    config.timeout_ms = HTTP_TIMEOUT_MS;
    config.event_handler = on_http_event;
    config.user_data = buffer;
    if (strncmp(url, "https://", 8) == 0) {
        config.crt_bundle_attach = esp_crt_bundle_attach;
    }

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == nullptr) {
        return ESP_FAIL;
    }
    esp_err_t err = ESP_FAIL;
    for (int attempt = 1; attempt <= MAX_ATTEMPTS; attempt++) {
        buffer->length = 0;
        buffer->overflow = false;
        err = esp_http_client_perform(client);
        if (err == ESP_OK) {
            *status = esp_http_client_get_status_code(client);
            break;
        }
        ESP_LOGW(TAG, "Request attempt %d failed: %s", attempt, esp_err_to_name(err));
    }
    esp_http_client_cleanup(client);
    return err;
}

}  // namespace

mcp_auth_result mcp_api_verify_nfc(const mcp_config_t& cfg, const char* nfc_id) {
    char url[MCP_URL_MAX_LEN + 64];
    if (!mcp_verify_url(url, sizeof(url), cfg.server_url, cfg.client_id, nfc_id)) {
        ESP_LOGE(TAG, "Cannot build verify URL");
        return MCP_AUTH_INVALID;
    }
    static response_buffer buffer;
    int status = 0;
    esp_err_t err = http_get(url, &buffer, &status);
    if (err != ESP_OK || status != 200 || buffer.overflow) {
        ESP_LOGW(TAG, "Verify failed: %s, HTTP %d%s", esp_err_to_name(err), status,
                 buffer.overflow ? ", response too long" : "");
        return MCP_AUTH_INVALID;
    }
    mcp_auth_result result = mcp_parse_verify_response(buffer.data, buffer.length);
    ESP_LOGI(TAG, "Card %s", result == MCP_AUTH_GRANTED ? "accepted"
                             : result == MCP_AUTH_DENIED ? "denied" : "response invalid");
    return result;
}

bool mcp_api_deauthorize(const mcp_config_t& cfg) {
    char url[MCP_URL_MAX_LEN + 64];
    if (!mcp_deauthorize_url(url, sizeof(url), cfg.server_url, cfg.client_id)) {
        ESP_LOGE(TAG, "Cannot build deauthorize URL");
        return false;
    }
    static response_buffer buffer;
    int status = 0;
    esp_err_t err = http_get(url, &buffer, &status);
    if (err != ESP_OK || status != 200) {
        ESP_LOGW(TAG, "Deauthorize failed: %s, HTTP %d", esp_err_to_name(err), status);
        return false;
    }
    return true;
}
