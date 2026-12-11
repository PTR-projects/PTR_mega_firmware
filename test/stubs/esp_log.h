#pragma once
/* Host test stub of ESP-IDF esp_log.h.
 * Silent by default; build with -DTEST_VERBOSE to print. Arguments are always
 * type-checked against the format string. */
#include <stdio.h>

#ifdef TEST_VERBOSE
#define TEST_LOG_ENABLED 1
#else
#define TEST_LOG_ENABLED 0
#endif

#define TEST_LOG(level, tag, fmt, ...) \
    do { if(TEST_LOG_ENABLED) printf(level " %s: " fmt "\n", tag, ##__VA_ARGS__); } while(0)

#define ESP_LOGE(tag, fmt, ...) TEST_LOG("E", tag, fmt, ##__VA_ARGS__)
#define ESP_LOGW(tag, fmt, ...) TEST_LOG("W", tag, fmt, ##__VA_ARGS__)
#define ESP_LOGI(tag, fmt, ...) TEST_LOG("I", tag, fmt, ##__VA_ARGS__)
#define ESP_LOGD(tag, fmt, ...) TEST_LOG("D", tag, fmt, ##__VA_ARGS__)
#define ESP_LOGV(tag, fmt, ...) TEST_LOG("V", tag, fmt, ##__VA_ARGS__)
