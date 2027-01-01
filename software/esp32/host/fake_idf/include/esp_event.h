// Host stand-in for ESP-IDF's esp_event.h: handlers are kept so the fake WiFi driver can post to them.
// Registration takes any handler and argument the firmware passes (ESP-IDF: a function pointer and void*)
// and keeps the handler bound to its argument; the fake posts no event data.
#ifndef FAKE_IDF_ESP_EVENT_H
#define FAKE_IDF_ESP_EVENT_H

#include <stdint.h>

#include <functional>

#include "esp_err.h"

using esp_event_base_t = const char*;

constexpr int32_t ESP_EVENT_ANY_ID = -1;

namespace fake_idf {
using bound_event_handler = std::function<void(esp_event_base_t event_base, int32_t event_id)>;
esp_err_t register_event_handler(esp_event_base_t event_base, int32_t event_id, bound_event_handler handler);
}  // namespace fake_idf

esp_err_t esp_event_loop_create_default();

template <typename Handler, typename Arg>
esp_err_t esp_event_handler_register(esp_event_base_t event_base, int32_t event_id, Handler event_handler,
                                     Arg event_handler_arg) {
    return fake_idf::register_event_handler(
        event_base, event_id, [event_handler, event_handler_arg](esp_event_base_t base, int32_t id) {
            event_handler(event_handler_arg, base, id, nullptr);
        });
}

#endif
