// Host stand-in for ESP-IDF's esp_log.h: every line is recorded for the tests to inspect.
#ifndef FAKE_IDF_ESP_LOG_H
#define FAKE_IDF_ESP_LOG_H

typedef enum { ESP_LOG_NONE, ESP_LOG_ERROR, ESP_LOG_WARN, ESP_LOG_INFO, ESP_LOG_DEBUG, ESP_LOG_VERBOSE } esp_log_level_t;

void fake_idf_log(esp_log_level_t level, const char* tag, const char* format, ...);

#define ESP_LOGE(tag, ...) fake_idf_log(ESP_LOG_ERROR, tag, __VA_ARGS__)
#define ESP_LOGW(tag, ...) fake_idf_log(ESP_LOG_WARN, tag, __VA_ARGS__)
#define ESP_LOGI(tag, ...) fake_idf_log(ESP_LOG_INFO, tag, __VA_ARGS__)
#define ESP_LOGD(tag, ...) fake_idf_log(ESP_LOG_DEBUG, tag, __VA_ARGS__)
#define ESP_LOGV(tag, ...) fake_idf_log(ESP_LOG_VERBOSE, tag, __VA_ARGS__)

#endif
