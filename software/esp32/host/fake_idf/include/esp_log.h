// Host stand-in for ESP-IDF's esp_log.h: every line is recorded for the tests to inspect.
// The ESP_LOGx macros keep ESP-IDF's printf-style calls; their arguments are captured with their types
// (no C varargs) and formatted by the fake (fake_idf.cpp), which supports the conversions the firmware
// uses (%d %i %u %x %X %c %s %%, with flags, width and precision) and reports any other as a test failure.
// This header is compiled with the firmware (C++11).
#ifndef FAKE_IDF_ESP_LOG_H
#define FAKE_IDF_ESP_LOG_H

#include <initializer_list>

using esp_log_level_t = int;  // an enumeration in ESP-IDF
constexpr esp_log_level_t ESP_LOG_NONE = 0;
constexpr esp_log_level_t ESP_LOG_ERROR = 1;
constexpr esp_log_level_t ESP_LOG_WARN = 2;
constexpr esp_log_level_t ESP_LOG_INFO = 3;
constexpr esp_log_level_t ESP_LOG_DEBUG = 4;
constexpr esp_log_level_t ESP_LOG_VERBOSE = 5;

namespace fake_idf {

// One argument of a log call, as printf would receive it after the default promotions.
struct log_arg {
    enum class kind { signed_integer, unsigned_integer, string };
    kind type;
    long long signed_value;
    unsigned long long unsigned_value;
    const char* text;
};

log_arg make_log_arg(int value);
log_arg make_log_arg(long value);
log_arg make_log_arg(long long value);
log_arg make_log_arg(unsigned int value);
log_arg make_log_arg(unsigned long value);
log_arg make_log_arg(unsigned long long value);
log_arg make_log_arg(const char* value);

void record_log(esp_log_level_t level, const char* tag, const char* format, std::initializer_list<log_arg> args);

template <typename... Args>
void log(esp_log_level_t level, const char* tag, const char* format, Args... args) {
    record_log(level, tag, format, {make_log_arg(args)...});
}

}  // namespace fake_idf

#define ESP_LOGE(tag, ...) fake_idf::log(ESP_LOG_ERROR, tag, __VA_ARGS__)
#define ESP_LOGW(tag, ...) fake_idf::log(ESP_LOG_WARN, tag, __VA_ARGS__)
#define ESP_LOGI(tag, ...) fake_idf::log(ESP_LOG_INFO, tag, __VA_ARGS__)
#define ESP_LOGD(tag, ...) fake_idf::log(ESP_LOG_DEBUG, tag, __VA_ARGS__)
#define ESP_LOGV(tag, ...) fake_idf::log(ESP_LOG_VERBOSE, tag, __VA_ARGS__)

#endif
