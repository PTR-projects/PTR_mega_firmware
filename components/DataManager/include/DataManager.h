#pragma once

#include "IGN_driver.h"
#include "Sensors.h"
#include "Servo_driver.h"
#include "GNSS_driver.h"
#include "Analog_driver.h"
#include "AHRS_driver.h"
#include "FlightStateDetector.h"
#include "Servo_driver.h"
#include "Cansat_driver.h"
#include "PTR_DataPacket.h"

#include "DataPackage.h"

typedef struct {
	uint32_t timestamp_ms;
	Sensors_t sensors;
	gps_t gps;
	AHRS_t ahrs;
	flightstate_t flightstate;
	IGN_t ign;
	Analog_meas_t analog;
	servo_t servo;
} DataPackageWebLive_t;

/**
 * @brief Initialize the data manager (DM) module.
 * @return ESP_OK if initialization was successful, ESP_FAIL otherwise.
 */
esp_err_t DM_init();

uint16_t DM_checkWaitingElementsNumber();

/**
 * @brief Get a used data pointer from the main ring buffer (RB).
 * @param[out] ptr Pointer to a ::DataPackage_t pointer where the address of the used data will be stored.
 * @return ESP_OK if a used data pointer was obtained, ESP_FAIL otherwise.
 */
esp_err_t DM_getUsedPointerFromMainRB(DataPackage_t ** ptr);

/**
 * @brief Get a used data pointer from the main ring buffer (RB), with wait.
 * This function will wait until a used data pointer is available.
 * @param[out] ptr Pointer to a ::DataPackage_t pointer where the address of the used data will be stored.
 * @return ESP_OK if a used data pointer was obtained, ESP_FAIL otherwise.
 */
esp_err_t DM_getUsedPointerFromMainRB_wait(DataPackage_t ** ptr);

/**
 * @brief Return a used data pointer to the main ring buffer (RB).
 * @param[in] ptr Pointer to a ::DataPackage_t pointer containing the address of the used data.
 * @return ESP_OK if the used data pointer was returned, ESP_FAIL otherwise.
 */
esp_err_t DM_returnUsedPointerToMainRB(DataPackage_t ** ptr);

/**
 * @brief Get a free data pointer from the main ring buffer (RB).
 * @param[out] ptr Pointer to a ::DataPackage_t pointer where the address of the free data will be stored.
 * @return ESP_OK if a free data pointer was obtained, ESP_FAIL otherwise.
 */
esp_err_t DM_getFreePointerToMainRB(DataPackage_t ** ptr);

/**
 * @brief Add a data pointer to the main ring buffer (RB).
 * @param[in] ptr Pointer to a ::DataPackage_t pointer containing the address of the data to be added.
 * @return ESP_OK if the data pointer was added, ESP_FAIL otherwise.
 */
esp_err_t DM_addToMainRB(DataPackage_t ** ptr);

/**
 * @brief Collect data for storage in flash memory.
 * @param[out] package Pointer to a ::DataPackage_t structure where the collected data will be stored.
 * @param[in] time_us Timestamp (in microseconds).
 * @param[in] sensors Pointer to a ::Sensors_t structure containing sensor data.
 * @param[in] gps Pointer to a ::gps_t structure containing GPS data.
 * @param[in] ahrs Pointer to an ::AHRS_t structure containing attitude and heading reference system (AHRS) data.
 * @param[in] flightstate Pointer to a ::FlightState_t structure containing flight state data.
 * @param[in] ign Pointer to an ::IGN_t structure containing ignition data.
 * @param[in] analog Pointer to an ::Analog_meas_t structure containing analog measurement data.
 */
void DM_collectFlash(DataPackage_t * package, int64_t time_us, Sensors_t * sensors, gps_t * gps, 
					AHRS_t * ahrs, flightstate_t flightstate, IGN_t * ign, Analog_meas_t * analog, 
					servo_t * servo, Cansat_t * cansat);

/**
 * @brief Collect data from various sources and store them in a data package for RF transmission.
 * @param[out] package Pointer to a ::DataPackageRF_t structure where the collected data will be stored.
 * @param[in] time_us Timestamp (in microseconds).
 * @param[in] sensors Pointer to a ::Sensors_t structure containing sensor data.
 * @param[in] gps Pointer to a ::gps_t structure containing GPS data.
 * @param[in] ahrs Pointer to an ::AHRS_t structure containing AHRS data.
 * @param[in] flightstate Pointer to a ::FlightState_t structure containing flight state data.
 * @param[in] ign Pointer to an ::IGN_t structure containing IGN data.
 */

void DM_collectRF(kppacket_t * package, int64_t time_us, Sensors_t * sensors, gps_t * gps, AHRS_t * ahrs, flightstate_t flightstate, IGN_t * ign, Analog_meas_t * analog);
void DM_collectTracker(kppacket_t * package, int64_t time_us, gps_t * gps, Analog_meas_t * analog);
