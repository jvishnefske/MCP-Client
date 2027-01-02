// Host stand-in for ESP-IDF's driver/gpio.h: pin levels live in the fake's state.
// The firmware uses ESP-IDF's enumerations as plain integers (compares them with ints, stores them in
// int fields), so here each enumeration is an integer type with a constant per enumerator.
#ifndef FAKE_IDF_DRIVER_GPIO_H
#define FAKE_IDF_DRIVER_GPIO_H

#include <stdint.h>

#include "esp_err.h"

using gpio_num_t = int;
constexpr gpio_num_t GPIO_NUM_NC = -1;
constexpr gpio_num_t GPIO_NUM_0 = 0;
constexpr gpio_num_t GPIO_NUM_1 = 1;
constexpr gpio_num_t GPIO_NUM_2 = 2;
constexpr gpio_num_t GPIO_NUM_3 = 3;
constexpr gpio_num_t GPIO_NUM_4 = 4;
constexpr gpio_num_t GPIO_NUM_5 = 5;
constexpr gpio_num_t GPIO_NUM_6 = 6;
constexpr gpio_num_t GPIO_NUM_7 = 7;
constexpr gpio_num_t GPIO_NUM_8 = 8;
constexpr gpio_num_t GPIO_NUM_9 = 9;
constexpr gpio_num_t GPIO_NUM_10 = 10;
constexpr gpio_num_t GPIO_NUM_11 = 11;
constexpr gpio_num_t GPIO_NUM_12 = 12;
constexpr gpio_num_t GPIO_NUM_13 = 13;
constexpr gpio_num_t GPIO_NUM_14 = 14;
constexpr gpio_num_t GPIO_NUM_15 = 15;
constexpr gpio_num_t GPIO_NUM_16 = 16;
constexpr gpio_num_t GPIO_NUM_17 = 17;
constexpr gpio_num_t GPIO_NUM_18 = 18;
constexpr gpio_num_t GPIO_NUM_19 = 19;
constexpr gpio_num_t GPIO_NUM_20 = 20;
constexpr gpio_num_t GPIO_NUM_21 = 21;
constexpr gpio_num_t GPIO_NUM_22 = 22;
constexpr gpio_num_t GPIO_NUM_23 = 23;
constexpr gpio_num_t GPIO_NUM_25 = 25;
constexpr gpio_num_t GPIO_NUM_26 = 26;
constexpr gpio_num_t GPIO_NUM_27 = 27;
constexpr gpio_num_t GPIO_NUM_28 = 28;
constexpr gpio_num_t GPIO_NUM_29 = 29;
constexpr gpio_num_t GPIO_NUM_30 = 30;
constexpr gpio_num_t GPIO_NUM_31 = 31;
constexpr gpio_num_t GPIO_NUM_32 = 32;
constexpr gpio_num_t GPIO_NUM_33 = 33;
constexpr gpio_num_t GPIO_NUM_34 = 34;
constexpr gpio_num_t GPIO_NUM_35 = 35;
constexpr gpio_num_t GPIO_NUM_36 = 36;
constexpr gpio_num_t GPIO_NUM_37 = 37;
constexpr gpio_num_t GPIO_NUM_38 = 38;
constexpr gpio_num_t GPIO_NUM_39 = 39;
constexpr gpio_num_t GPIO_NUM_MAX = 40;

using gpio_mode_t = int;
constexpr gpio_mode_t GPIO_MODE_DISABLE = 0;
constexpr gpio_mode_t GPIO_MODE_INPUT = 1;
constexpr gpio_mode_t GPIO_MODE_OUTPUT = 2;

using gpio_int_type_t = int;
constexpr gpio_int_type_t GPIO_INTR_DISABLE = 0;
constexpr gpio_int_type_t GPIO_INTR_POSEDGE = 1;
constexpr gpio_int_type_t GPIO_INTR_NEGEDGE = 2;
constexpr gpio_int_type_t GPIO_INTR_ANYEDGE = 3;
constexpr gpio_int_type_t GPIO_INTR_LOW_LEVEL = 4;
constexpr gpio_int_type_t GPIO_INTR_HIGH_LEVEL = 5;

void gpio_pad_select_gpio(uint8_t gpio_num);
esp_err_t gpio_set_direction(gpio_num_t gpio_num, gpio_mode_t mode);
esp_err_t gpio_set_level(gpio_num_t gpio_num, uint32_t level);
int gpio_get_level(gpio_num_t gpio_num);
esp_err_t gpio_intr_enable(gpio_num_t gpio_num);
esp_err_t gpio_intr_disable(gpio_num_t gpio_num);
esp_err_t gpio_set_intr_type(gpio_num_t gpio_num, gpio_int_type_t intr_type);

#endif
