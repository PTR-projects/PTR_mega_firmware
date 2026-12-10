#pragma once
/* Host test stub of ESP-IDF esp_timer.h: time is set by the test. */
#include <stdint.h>

extern int64_t test_time_us;

static inline int64_t esp_timer_get_time(void){
    return test_time_us;
}
