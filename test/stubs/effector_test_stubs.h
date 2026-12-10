#pragma once
/*
 * Driver stubs for Effector_driver host tests.
 * Include once per test executable. Every IGN / Servo / S.BUS call is recorded
 * in test_calls[] with the simulated time, so tests can check which output was
 * driven, with what value, and when.
 */
#include <string.h>
#include <stdint.h>
#include "esp_err.h"

typedef enum { CALL_IGN, CALL_SERVO, CALL_SBUS } test_call_type_t;

typedef struct {
    test_call_type_t type;
    int              channel;   /* as passed to the driver */
    int              value;
    int64_t          time_us;
} test_call_t;

#define TEST_MAX_CALLS 256

int64_t     test_time_us;
test_call_t test_calls[TEST_MAX_CALLS];
int         test_call_count;

static inline void test_record(test_call_type_t type, int channel, int value){
    if(test_call_count < TEST_MAX_CALLS){
        test_calls[test_call_count].type    = type;
        test_calls[test_call_count].channel = channel;
        test_calls[test_call_count].value   = value;
        test_calls[test_call_count].time_us = test_time_us;
        test_call_count++;
    }
}

static inline void test_reset_calls(void){
    memset(test_calls, 0, sizeof(test_calls));
    test_call_count = 0;
}

static inline void test_set_time_ms(int64_t ms){
    test_time_us = ms * 1000;
}

/* Number of recorded calls matching type/channel/value (value < -1000 = any value). */
static inline int test_count_calls(test_call_type_t type, int channel, int value){
    int n = 0;
    for(int i = 0; i < test_call_count; i++){
        if(test_calls[i].type == type && test_calls[i].channel == channel &&
           (value < -1000 || test_calls[i].value == value)){
            n++;
        }
    }
    return n;
}

esp_err_t IGN_set(uint8_t ign_no, uint8_t state){
    test_record(CALL_IGN, ign_no, state);
    return ESP_OK;
}

esp_err_t Servo_driveSinglePWM(uint8_t servo_num, int8_t position){
    test_record(CALL_SERVO, servo_num, position);
    return ESP_OK;
}

esp_err_t SBUS_setChannel(uint8_t channel, int8_t position){
    test_record(CALL_SBUS, channel, position);
    return ESP_OK;
}
