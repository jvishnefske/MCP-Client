#ifndef MCP_CONFIG_H
#define MCP_CONFIG_H

#include <stdint.h>

#include "esp_err.h"
#include "mcp_protocol.h"

struct mcp_config_t {
    char wifi_ssid[MCP_WIFI_SSID_MAX_LEN + 1];
    char wifi_password[MCP_WIFI_PASS_MAX_LEN + 1];
    char server_url[MCP_URL_MAX_LEN];
    uint32_t client_id;
};

// Fills cfg from the "mcp" NVS namespace (keys wifi_ssid, wifi_pass,
// server_url, client_id); each missing key falls back to include/mcp_secrets.h
// when present, else to Kconfig. nvs_flash_init() must have run.
// Returns ESP_ERR_INVALID_ARG when the resulting settings do not validate.
esp_err_t mcp_config_load(mcp_config_t* cfg);

#endif
