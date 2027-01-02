// Host stand-in for ESP-IDF's driver/adc.h.
// The firmware uses ESP-IDF's enumerations as plain integers (compares them with ints, stores them in
// int fields), so here each enumeration is an integer type with a constant per enumerator.
#ifndef FAKE_IDF_DRIVER_ADC_H
#define FAKE_IDF_DRIVER_ADC_H

#include "esp_err.h"

using adc_bits_width_t = int;
constexpr adc_bits_width_t ADC_WIDTH_BIT_9 = 0;
constexpr adc_bits_width_t ADC_WIDTH_BIT_10 = 1;
constexpr adc_bits_width_t ADC_WIDTH_BIT_11 = 2;
constexpr adc_bits_width_t ADC_WIDTH_BIT_12 = 3;

using adc1_channel_t = int;
constexpr adc1_channel_t ADC1_CHANNEL_0 = 0;
constexpr adc1_channel_t ADC1_CHANNEL_1 = 1;
constexpr adc1_channel_t ADC1_CHANNEL_2 = 2;
constexpr adc1_channel_t ADC1_CHANNEL_3 = 3;
constexpr adc1_channel_t ADC1_CHANNEL_4 = 4;
constexpr adc1_channel_t ADC1_CHANNEL_5 = 5;
constexpr adc1_channel_t ADC1_CHANNEL_6 = 6;
constexpr adc1_channel_t ADC1_CHANNEL_7 = 7;

using adc_atten_t = int;
constexpr adc_atten_t ADC_ATTEN_DB_0 = 0;
constexpr adc_atten_t ADC_ATTEN_DB_2_5 = 1;
constexpr adc_atten_t ADC_ATTEN_DB_6 = 2;
constexpr adc_atten_t ADC_ATTEN_DB_11 = 3;

esp_err_t adc1_config_width(adc_bits_width_t width_bit);
esp_err_t adc1_config_channel_atten(adc1_channel_t channel, adc_atten_t atten);
int adc1_get_raw(adc1_channel_t channel);

#endif
