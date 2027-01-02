// Host stand-in for the generated sdkconfig.h: the Kconfig defaults of src/Kconfig.projbuild, as constants
// (the firmware uses them only as values).
#ifndef FAKE_IDF_SDKCONFIG_H
#define FAKE_IDF_SDKCONFIG_H

constexpr const char* CONFIG_WIFI_SSID = "myssid";
constexpr const char* CONFIG_WIFI_PASSWORD = "";
constexpr const char* CONFIG_MCP_SERVER_URL = "https://securitytest.makeict.org:4443";
constexpr const char* CONFIG_MCP_API_TOKEN = "";
constexpr int CONFIG_MCP_CLIENT_ID = 1;
constexpr int CONFIG_CURRENT_TIMEOUT = 5;

#endif
