// Host stand-in for FreeRTOS.h as ESP-IDF configures it (CONFIG_FREERTOS_HZ=100).
#ifndef FAKE_IDF_FREERTOS_H
#define FAKE_IDF_FREERTOS_H

#include <stdint.h>

#include "sdkconfig.h"  // as the real FreeRTOS.h does

typedef uint32_t TickType_t;
typedef int BaseType_t;

#define configTICK_RATE_HZ 100
#define portTICK_PERIOD_MS ((TickType_t)1000 / configTICK_RATE_HZ)
#define portMAX_DELAY ((TickType_t)0xffffffffUL)

#ifndef BIT0
#define BIT0 0x00000001
#endif

#endif
