// Host stand-in for FreeRTOS event_groups.h.
#ifndef FAKE_IDF_FREERTOS_EVENT_GROUPS_H
#define FAKE_IDF_FREERTOS_EVENT_GROUPS_H

#include "freertos/FreeRTOS.h"

using EventBits_t = uint32_t;
using EventGroupHandle_t = struct fake_event_group*;

EventGroupHandle_t xEventGroupCreate(void);
EventBits_t xEventGroupSetBits(EventGroupHandle_t group, EventBits_t bits);
EventBits_t xEventGroupClearBits(EventGroupHandle_t group, EventBits_t bits);
EventBits_t xEventGroupWaitBits(EventGroupHandle_t group, EventBits_t bits, BaseType_t clear_on_exit,
                                BaseType_t wait_for_all, TickType_t ticks_to_wait);

#endif
