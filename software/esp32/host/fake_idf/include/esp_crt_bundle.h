// Host stand-in for ESP-IDF's esp_crt_bundle.h.
#ifndef FAKE_IDF_ESP_CRT_BUNDLE_H
#define FAKE_IDF_ESP_CRT_BUNDLE_H

#include "esp_err.h"

// ESP-IDF passes the TLS configuration as void*; it is mbedTLS's SSL configuration.
struct mbedtls_ssl_config;
using esp_crt_bundle_attach_t = esp_err_t (*)(mbedtls_ssl_config* conf);
esp_err_t esp_crt_bundle_attach(mbedtls_ssl_config* conf);

#endif
