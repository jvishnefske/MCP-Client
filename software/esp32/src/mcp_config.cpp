#include "mcp_config.h"

#include <string.h>

#include "esp_log.h"
#include "nvs.h"
#include "sdkconfig.h"

#if __has_include("mcp_secrets.h")
#include "mcp_secrets.h"
#endif

#ifndef MCP_WIFI_SSID
#define MCP_WIFI_SSID CONFIG_WIFI_SSID
#endif
#ifndef MCP_WIFI_PASSWORD
#define MCP_WIFI_PASSWORD CONFIG_WIFI_PASSWORD
#endif
#ifndef MCP_SERVER_URL
#define MCP_SERVER_URL CONFIG_MCP_SERVER_URL
#endif
#ifndef MCP_API_TOKEN
#define MCP_API_TOKEN CONFIG_MCP_API_TOKEN
#endif
#ifndef MCP_CLIENT_ID
#define MCP_CLIENT_ID CONFIG_MCP_CLIENT_ID
#endif

namespace {

const char* const TAG = "mcp_config";
const char* const NVS_NAMESPACE = "mcp";

template <size_t N>
void copy_default(std::array<char, N>& out, const char* value) {
    size_t n = strnlen(value, N - 1);
    memcpy(out.data(), value, n);
    out[n] = '\0';
}

// Reads one NVS string into out; a value that does not fit is ignored.
template <size_t N>
void read_nvs_string(nvs_handle_t handle, const char* key, std::array<char, N>& out) {
    std::array<char, N> value{};
    size_t length = value.size();
    if (nvs_get_str(handle, key, value.data(), &length) == ESP_OK) {
        out = value;
    }
}

}  // namespace

esp_err_t mcp_config_load(mcp_config_t* cfg) {
    copy_default(cfg->wifi_ssid, MCP_WIFI_SSID);
    copy_default(cfg->wifi_password, MCP_WIFI_PASSWORD);
    copy_default(cfg->server_url, MCP_SERVER_URL);
    copy_default(cfg->api_token, MCP_API_TOKEN);
    cfg->client_id = MCP_CLIENT_ID;

    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err == ESP_OK) {
        read_nvs_string(handle, "wifi_ssid", cfg->wifi_ssid);
        read_nvs_string(handle, "wifi_pass", cfg->wifi_password);
        read_nvs_string(handle, "server_url", cfg->server_url);
        read_nvs_string(handle, "api_token", cfg->api_token);
        uint32_t client_id;
        if (nvs_get_u32(handle, "client_id", &client_id) == ESP_OK) {
            cfg->client_id = client_id;
        }
        nvs_close(handle);
        ESP_LOGI(TAG, "Settings read from NVS namespace '%s'", NVS_NAMESPACE);
    } else {
        ESP_LOGW(TAG, "No NVS namespace '%s' (%s); using build-time settings",
                 NVS_NAMESPACE, esp_err_to_name(err));
    }

    if (!mcp_valid_wifi_ssid(cfg->wifi_ssid.data())) {
        ESP_LOGE(TAG, "Invalid WiFi SSID");
        return ESP_ERR_INVALID_ARG;
    }
    if (!mcp_valid_wifi_password(cfg->wifi_password.data())) {
        ESP_LOGE(TAG, "Invalid WiFi password length or characters");
        return ESP_ERR_INVALID_ARG;
    }
    if (!mcp_valid_server_url(cfg->server_url.data())) {
        ESP_LOGE(TAG, "Invalid server URL (https:// is required)");
        return ESP_ERR_INVALID_ARG;
    }
    if (!mcp_valid_api_token(cfg->api_token.data())) {
        ESP_LOGE(TAG, "Missing or invalid API token (issue one on the MCP server)");
        return ESP_ERR_INVALID_ARG;
    }
    return ESP_OK;
}
