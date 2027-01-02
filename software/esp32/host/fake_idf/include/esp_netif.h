// Host stand-in for ESP-IDF's esp_netif.h.
#ifndef FAKE_IDF_ESP_NETIF_H
#define FAKE_IDF_ESP_NETIF_H

#include "esp_err.h"
#include "esp_event.h"

struct esp_netif_obj;
using esp_netif_t = esp_netif_obj;

extern const esp_event_base_t IP_EVENT;
using ip_event_t = int32_t;  // an enumeration in ESP-IDF; event ids are int32_t
constexpr ip_event_t IP_EVENT_STA_GOT_IP = 0;
constexpr ip_event_t IP_EVENT_STA_LOST_IP = 1;

esp_err_t esp_netif_init(void);
esp_netif_t* esp_netif_create_default_wifi_sta(void);

#endif
