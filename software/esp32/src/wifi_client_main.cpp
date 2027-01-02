/* MCP client: RFID-gated machine power for the Master Control Program.
 *
 * Originally adapted from the ESP-IDF HTTPS request example.
 *
 * Original Copyright (C) 2006-2016, ARM Limited, All Rights Reserved, Apache 2.0 License.
 * Additions Copyright (C) Copyright 2015-2016 Espressif Systems (Shanghai) PTE LTD, Apache 2.0 License.
 *
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
#include <array>
#include <stdint.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#include <driver/adc.h>

#include "mcp_api.h"
#include "mcp_config.h"
#include "mcp_protocol.h"
#include <reader.h>
#include <light.h>
#include <switch.h>

namespace {

constexpr int64_t CURRENT_TIMEOUT_US = static_cast<int64_t>(CONFIG_CURRENT_TIMEOUT) * 1000000;

// The server expects the first 7 UID bytes as 14 hex digits (shorter UIDs are
// zero padded), which is what enrolled badges were stored as.
constexpr size_t UID_SENT_BYTES = 7;

}  // namespace

/* FreeRTOS event group to signal when we are connected & ready to make a request */
static EventGroupHandle_t wifi_event_group;

/* The event group allows multiple bits for each event,
   but we only care about one event - are we connected
   to the AP with an IP? */
static const int CONNECTED_BIT = BIT0;

static const char* const TAG = "wifi_client_main";

extern "C" {
  void app_main();
}

namespace {

// What the main loop knows about the machine it guards.
struct door_state {
  bool powered = false;
  int64_t current_detected_time = 0;
};

}  // namespace

Reader card_reader;
Light red_light((gpio_num_t)17);
Light yellow_light((gpio_num_t)18);
Light green_light((gpio_num_t)19);
Light machine_power((gpio_num_t)33);
Light disarm_alarm((gpio_num_t)25);
Switch power_switch((gpio_num_t)32);

void init(void)
{
  card_reader.init();
}

// Reacts to WiFi and IP events: (re)connect, and track whether we have an IP.
static void on_network_event(esp_event_base_t base, int32_t id)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(wifi_event_group, CONNECTED_BIT);
        esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(wifi_event_group, CONNECTED_BIT);
    }
}

// esp_event_handler_t adapter: ESP-IDF's C event loop hands every handler an
// untyped argument and untyped event data; this client registers no argument
// and needs no event data, so the adapter drops both.
template <typename Arg, typename Data>
static void network_event_adapter(Arg* /*arg*/, esp_event_base_t base, int32_t id, Data* /*data*/)
{
    on_network_event(base, id);
}

int check_current() {
    adc1_config_width(ADC_WIDTH_BIT_12);
    adc1_config_channel_atten(ADC1_CHANNEL_7,ADC_ATTEN_DB_0);
    return adc1_get_raw(ADC1_CHANNEL_7);
}

static void initialise_wifi(const mcp_config_t &cfg)
{
    ESP_ERROR_CHECK( esp_netif_init() );
    wifi_event_group = xEventGroupCreate();
    ESP_ERROR_CHECK( esp_event_loop_create_default() );
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK( esp_wifi_init(&init_config) );
    ESP_ERROR_CHECK( esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &network_event_adapter<void, void>, nullptr) );
    ESP_ERROR_CHECK( esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &network_event_adapter<void, void>, nullptr) );
    ESP_ERROR_CHECK( esp_wifi_set_storage(WIFI_STORAGE_RAM) );

    // Fill the station settings on their own, then store them as the
    // union's active member, so nothing is written through the access
    // point member that the zero initialiser made active.
    wifi_sta_config_t sta = {};
    memcpy(&sta.ssid[0], cfg.wifi_ssid.data(),
           strnlen(cfg.wifi_ssid.data(), sizeof(sta.ssid)));
    memcpy(&sta.password[0], cfg.wifi_password.data(),
           strnlen(cfg.wifi_password.data(), sizeof(sta.password)));
    wifi_config_t wifi_config = {};
    wifi_config.sta = sta;

    ESP_LOGI(TAG, "Setting WiFi configuration SSID %s...", cfg.wifi_ssid.data());
    ESP_ERROR_CHECK( esp_wifi_set_mode(WIFI_MODE_STA) );
    ESP_ERROR_CHECK( esp_wifi_set_config(WIFI_IF_STA, &wifi_config) );
    ESP_ERROR_CHECK( esp_wifi_start() );
}

static void init_nvs(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS partition unreadable (%s); erasing it", esp_err_to_name(err));
        ESP_ERROR_CHECK( nvs_flash_erase() );
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK( err );
}

static bool check_card(const mcp_config_t& cfg, const char* nfc_id) {
  return mcp_api_verify_nfc(cfg, nfc_id) == mcp_auth_result::granted;
}

static void show_deny(void) {
  yellow_light.off();
  for (int i = 0; i < 3; i++) {
    red_light.on();
    vTaskDelay(300 / portTICK_PERIOD_MS);
    red_light.off();
    vTaskDelay(200 / portTICK_PERIOD_MS);
  }
}

static void all_lights_off() {
  yellow_light.off();
  green_light.off();
  red_light.off();
}

static void power_off(const mcp_config_t& cfg, door_state& door) {
  machine_power.off();
  disarm_alarm.off();
  door.powered = false;
  all_lights_off();
  mcp_api_deauthorize(cfg);
}

// Reads a badge and, when the server accepts it, powers the machine on.
static void try_badge(const mcp_config_t& cfg, door_state& door) {
  red_light.on();
  std::array<uint8_t, MCP_UID_MAX_BYTES> uid{};
  uint8_t uid_size = card_reader.poll(uid.data(), uid.size());
  std::array<char, 2 * UID_SENT_BYTES + 1> uid_string{};
  if (uid_size == 0 || !mcp_format_uid(uid.data(), UID_SENT_BYTES, uid_string.data(), uid_string.size())) {
    return;
  }
  ESP_LOGI(TAG, "Read card UID: %s", uid_string.data());
  red_light.off();
  green_light.off();
  yellow_light.on();
  if (check_card(cfg, uid_string.data())) {
    door.powered = true;
    disarm_alarm.on();
    yellow_light.off();
    green_light.on();
    vTaskDelay(500 / portTICK_PERIOD_MS);
    machine_power.on();
    door.current_detected_time = esp_timer_get_time();
  } else {
    show_deny();
  }
  esp_task_wdt_reset(); //reset task watchdog
}

void app_main()
{
    static mcp_config_t config;
    door_state door;
    init();
    red_light.on();
    yellow_light.on();
    green_light.on();
    init_nvs();
    if (mcp_config_load(&config) != ESP_OK) {
        ESP_LOGE(TAG, "Invalid settings; provision the 'mcp' NVS namespace (see provisioning/README.md)");
        yellow_light.off();
        green_light.off();
        while (true) {
            vTaskDelay(1000 / portTICK_PERIOD_MS);
        }
    }
    initialise_wifi(config);

    xEventGroupWaitBits(wifi_event_group, CONNECTED_BIT,
                    false, true, portMAX_DELAY);
    ESP_LOGI(TAG, "Connected to AP");

    yellow_light.off();
    green_light.off();
    while (true) {
      bool switched_on = power_switch.state();
      bool current_timed_out = esp_timer_get_time() - door.current_detected_time > CURRENT_TIMEOUT_US;
      if (!switched_on && !door.powered) {
        all_lights_off();
      }
      if (door.powered && (!switched_on || current_timed_out)) {
        power_off(config, door);
      } else if (switched_on && !door.powered) {
        try_badge(config, door);
      }
      // Yield so the idle task runs and its watchdog is fed.
      vTaskDelay(10 / portTICK_PERIOD_MS);
    }
}
