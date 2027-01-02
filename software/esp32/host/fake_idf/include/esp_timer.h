// Host stand-in for ESP-IDF's esp_timer.h: time is set by the test.
#ifndef FAKE_IDF_ESP_TIMER_H
#define FAKE_IDF_ESP_TIMER_H

#include <stdint.h>

int64_t esp_timer_get_time(void);

#endif
