// Host stand-in for FreeRTOS task.h: a delay hands control to the test's scenario.
#ifndef FAKE_IDF_FREERTOS_TASK_H
#define FAKE_IDF_FREERTOS_TASK_H

#include "freertos/FreeRTOS.h"

void vTaskDelay(TickType_t ticks_to_delay);

#endif
