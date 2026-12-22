#include "mcp_api.h"

#include <array>
#include <string.h>

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"

namespace {

const char* const TAG = "mcp_api";
constexpr int HTTP_TIMEOUT_MS = 5000;
constexpr int MAX_ATTEMPTS = 2;
constexpr size_t REQUEST_URL_MAX_LEN = MCP_URL_MAX_LEN + 64;

struct response_buffer {
    std::array<char, MCP_RESPONSE_MAX_LEN> data;
    size_t length;
    bool overflow;
};

esp_err_t on_http_event(esp_http_client_event_t* evt) {
    if (evt->event_id != HTTP_EVENT_ON_DATA || evt->user_data == nullptr || evt->data_len <= 0) {
        return ESP_OK;
    }
    auto* buffer = static_cast<response_buffer*>(evt->user_data);
    size_t room = buffer->data.size() - buffer->length;
    auto n = static_cast<size_t>(evt->data_len);
    if (n > room) {
        buffer->overflow = true;
        n = room;
    }
    memcpy(buffer->data.data() + buffer->length, evt->data, n);
    buffer->length += n;
    return ESP_OK;
}

// One authenticated GET request over https; fills buffer and status.
// Returns the transport result.
esp_err_t http_get(const mcp_config_t& cfg, const char* url, response_buffer* buffer, int* status) {
    buffer->length = 0;
    buffer->overflow = false;
    *status = 0;

    std::array<char, MCP_AUTH_HEADER_MAX_LEN> authorization{};
    if (!mcp_bearer_header(authorization.data(), authorization.size(), cfg.api_token.data())) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_http_client_config_t config = {};
    config.url = url;
    config.method = HTTP_METHOD_GET;
    config.timeout_ms = HTTP_TIMEOUT_MS;
    config.event_handler = on_http_event;
    config.user_data = buffer;
    config.crt_bundle_attach = esp_crt_bundle_attach;  // URLs are https-only (mcp_valid_server_url)

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == nullptr) {
        return ESP_FAIL;
    }
    esp_err_t err = esp_http_client_set_header(client, "Authorization", authorization.data());
    for (int attempt = 1; err == ESP_OK && attempt <= MAX_ATTEMPTS; attempt++) {
        buffer->length = 0;
        buffer->overflow = false;
        err = esp_http_client_perform(client);
        if (err == ESP_OK) {
            *status = esp_http_client_get_status_code(client);
            break;
        }
        ESP_LOGW(TAG, "Request attempt %d failed: %s", attempt, esp_err_to_name(err));
        if (attempt < MAX_ATTEMPTS) {
            err = ESP_OK;
        }
    }
    esp_http_client_cleanup(client);
    return err;
}

const char* result_name(mcp_auth_result result) {
    switch (result) {
    case mcp_auth_result::granted:
        return "accepted";
    case mcp_auth_result::denied:
        return "denied";
    default:
        return "response invalid";
    }
}

}  // namespace

mcp_auth_result mcp_api_verify_nfc(const mcp_config_t& cfg, const char* nfc_id) {
    std::array<char, REQUEST_URL_MAX_LEN> url{};
    if (!mcp_verify_url(url.data(), url.size(), cfg.server_url.data(), cfg.client_id, nfc_id)) {
        ESP_LOGE(TAG, "Cannot build verify URL");
        return mcp_auth_result::invalid;
    }
    static response_buffer buffer;
    int status = 0;
    esp_err_t err = http_get(cfg, url.data(), &buffer, &status);
    if (err != ESP_OK || status != 200 || buffer.overflow) {
        ESP_LOGW(TAG, "Verify failed: %s, HTTP %d%s", esp_err_to_name(err), status,
                 buffer.overflow ? ", response too long" : "");
        return mcp_auth_result::invalid;
    }
    mcp_auth_result result = mcp_parse_verify_response(buffer.data.data(), buffer.length);
    ESP_LOGI(TAG, "Card %s", result_name(result));
    return result;
}

bool mcp_api_deauthorize(const mcp_config_t& cfg) {
    std::array<char, REQUEST_URL_MAX_LEN> url{};
    if (!mcp_deauthorize_url(url.data(), url.size(), cfg.server_url.data(), cfg.client_id)) {
        ESP_LOGE(TAG, "Cannot build deauthorize URL");
        return false;
    }
    static response_buffer buffer;
    int status = 0;
    esp_err_t err = http_get(cfg, url.data(), &buffer, &status);
    if (err != ESP_OK || status != 200) {
        ESP_LOGW(TAG, "Deauthorize failed: %s, HTTP %d", esp_err_to_name(err), status);
        return false;
    }
    return true;
}
