#pragma once
/* Host test stub of AHRS_driver.h: only the fields Cansat_driver reads. */
#include "esp_err.h"

typedef struct {
    float ascent_rate;          /*!< Vertical speed [m/s], positive up. */
    float time_to_apogee_est;   /*!< ascent_rate / g while climbing [s]. */
} AHRS_t;
