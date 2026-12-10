#pragma once
/* Host test stub - implemented in effector_test_stubs.h */
#include <stdint.h>
#include "esp_err.h"
esp_err_t Servo_driveSinglePWM(uint8_t servo_num, int8_t position);
