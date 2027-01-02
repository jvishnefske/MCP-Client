// Host stand-in for FreeRTOS.h as ESP-IDF configures it (CONFIG_FREERTOS_HZ=100).
#ifndef FAKE_IDF_FREERTOS_H
#define FAKE_IDF_FREERTOS_H

#include <stdint.h>

#include "sdkconfig.h"  // as the real FreeRTOS.h does

using TickType_t = uint32_t;
using BaseType_t = int;

constexpr TickType_t configTICK_RATE_HZ = 100;
constexpr TickType_t portTICK_PERIOD_MS = 1000 / configTICK_RATE_HZ;
constexpr TickType_t portMAX_DELAY = 0xffffffffUL;

#ifndef BIT0
#define BIT0 0x00000001
#endif

#endif
