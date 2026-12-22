#ifndef MCP_CONFIG_H
#define MCP_CONFIG_H

#include <array>
#include <stdint.h>

#include "esp_err.h"
#include "mcp_protocol.h"

struct mcp_config_t {
    std::array<char, MCP_WIFI_SSID_MAX_LEN + 1> wifi_ssid;
    std::array<char, MCP_WIFI_PASS_MAX_LEN + 1> wifi_password;
    std::array<char, MCP_URL_MAX_LEN> server_url;
    std::array<char, MCP_API_TOKEN_MAX_LEN + 1> api_token;
    uint32_t client_id;
};

// Fills cfg from the "mcp" NVS namespace (keys wifi_ssid, wifi_pass,
// server_url, api_token, client_id); each missing key falls back to
// include/mcp_secrets.h when present, else to Kconfig. nvs_flash_init() must
// have run. Returns ESP_ERR_INVALID_ARG when the resulting settings do not
// validate.
esp_err_t mcp_config_load(mcp_config_t* cfg);

#endif
