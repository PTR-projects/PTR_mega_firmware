#include <stdio.h>
//#include "sdkconfig.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/timers.h"

#include "esp_log.h"
#include "esp_system.h"
#include "esp_event.h"
#include "nvs_flash.h"
#include "driver/gpio.h"

//----------- Our includes --------------
#include "CONFIG.h"
#include "SPI_driver.h"
#include "LED_driver.h"
#include "LORA_driver.h"
#include "TMTC.h"
#include "SX126x_driver.h"
#include "sx126x_hal.h"
#include "GNSS_driver.h"
#include "Analog_driver.h"
#include "Storage_driver.h"
#include "Sensors.h"
#include "AHRS_driver.h"
#include "FlightStateDetector.h"
#include "Wifi_driver.h"
#include "Web_driver.h"
#include "Preferences.h"
#include "DataManager.h"
#include "LogSchema.h"
#include "PTR_DataPacket.h"
#include "SysMgr.h"
#include "Servo_driver.h"
#include "SBUS_driver.h"
#include "Cansat_driver.h"
#include "Effector_driver.h"
#include "BOARD_cfg.h"
#include "SD_driver.h"

//----------- Our defines --------------
#define ESP_CORE_0 0
#define BATTERY_LED_GREEN_THRESHOLD_MV 3800
#define BATTERY_LED_ORANGE_THRESHOLD_MV 3500
#if CONFIG_FREERTOS_UNICORE
#define ESP_CORE_1 0
#else
#define ESP_CORE_1 1
#endif

static const char *TAG = "KP-PTR";

//----------- Queues etc ---------------
QueueHandle_t queue_AnalogToMain;
QueueHandle_t queue_MainToWeb;

/**
 * @brief Main Task with sensors handling, data managment, AHRS calculations
 * and Flight State Detection
 *
 * @param pvParameter
 */
void IRAM_ATTR task_kpptr_main(void *pvParameter){
	TickType_t 		     xLastWakeTime = 0;
	TickType_t 		     prevTickCountWeb = 0;
	TickType_t           prevTelemetry = 0;
	TickType_t           nextTracker = 0;
	DataPackage_t *      DataPackage_ptr = NULL;
	DataPackage_t        DataPackage_d;
	kppacket_t 		     DataPackageRF_d;
	DataPackageWebLive_t DataPackageWebLive_d;
	gps_t 			     gps_d;
	Analog_meas_t 	     Analog_meas;
	int64_t              time_us = esp_timer_get_time();
	esp_err_t            status = ESP_FAIL;

	while(status != ESP_OK){
		status  = ESP_OK;
		status |= Sensors_init();
		status |= GPS_init();
		status |= AHRS_init(time_us);
		status |= FSD_init(AHRS_getData());

#ifdef CFG_CANSAT_ROCKET
		status |= Cansat_init(AHRS_getData());
#endif

		if(status != ESP_OK){
			ESP_LOGW(TAG, "Main task - failed to prepare main task");
			SysMgr_checkout(checkout_main, check_fail);
			vTaskDelay(pdMS_TO_TICKS( 1000 ));
		}
	} 

	SysMgr_checkout(checkout_main, check_ready);
	ESP_LOGI(TAG, "Task Main - ready!");

	xLastWakeTime = xTaskGetTickCount ();
	while(1){
		vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS( 1000 / CONFIG_MAIN_LOOP_FREQUENCY ));	

		int64_t time_us = esp_timer_get_time();

		GPS_getData(&gps_d, 0);
		Sensors_update();
		AHRS_compute(time_us, Sensors_get(), gps_d);
		FSD_detect(time_us/1000);

#ifdef CFG_CANSAT_ROCKET
		// Cansat sequence is armed whenever FSD is armed (manual or auto arming)
		Cansat_updateArm(FSD_checkArmed() == ARMED);
		// Must run after FSD_detect(): on entering FREEFALL the remaining batches are
		// released here, one iteration before FSD fires the drogue
		if(FSD_getState() > FLIGHTSTATE_BOOST)
			Cansat_fsd(time_us/1000, FSD_getState() >= FLIGHTSTATE_FREEFALL);
#endif

		Sensors_t     *sensors   = Sensors_get ();
		AHRS_t        *ahrs      = AHRS_getData();
		flightstate_t  fsd_state = FSD_getState();
		servo_t		  *servos    = Servo_get   ();
		IGN_t		  igniters   = IGN_getState();
		Cansat_t	  *cansat   = Cansat_getData();

		xQueueReceive(queue_AnalogToMain, &Analog_meas, 0);

		DM_collectFlash(&DataPackage_d, time_us, sensors, &gps_d, ahrs, fsd_state, &igniters, &Analog_meas, servos, cansat);

		if(DM_getFreePointerToMainRB(&DataPackage_ptr) == ESP_OK){
			if(DataPackage_ptr != NULL){
				*DataPackage_ptr = DataPackage_d;
				DM_addToMainRB(&DataPackage_ptr);

			} else {
				ESP_LOGE(TAG, "Main RB pointer = NULL!");
			}
		} else {
			ESP_LOGE(TAG, "Main RB error!");
		}

#if defined (RF_BUSY_PIN) && defined (RF_RST_PIN) && defined (SPI_SLAVE_SX1262_PIN)
		if(prevTelemetry == 0 || (xLastWakeTime - prevTelemetry) >= pdMS_TO_TICKS(CONFIG_LORA_TLM_PERIOD_MS)){
			prevTelemetry = xLastWakeTime;
			DM_collectRF(&DataPackageRF_d, time_us, sensors, &gps_d, ahrs, fsd_state, NULL, &Analog_meas);
			TMTC_sendTelemetry(&DataPackageRF_d);
			if(nextTracker == 0)
				nextTracker = xLastWakeTime + pdMS_TO_TICKS(CONFIG_LORA_TRK_OFFSET_MS);
		}

		if(nextTracker != 0 && (int32_t)(xLastWakeTime - nextTracker) >= 0){
			nextTracker = xLastWakeTime + pdMS_TO_TICKS(CONFIG_LORA_TRK_PERIOD_MS);
			kppacket_t tracker_pkt;
			DM_collectTracker(&tracker_pkt, time_us, &gps_d, &Analog_meas);
			TMTC_sendTracker(&tracker_pkt);
		}
#endif

		//Send data to Web every 1000ms
		if(((prevTickCountWeb + pdMS_TO_TICKS( 1000 )) <= xLastWakeTime)){
			prevTickCountWeb = xLastWakeTime;
			DataPackageWebLive_d.ahrs        = *ahrs;
			DataPackageWebLive_d.analog      =  Analog_meas;
			DataPackageWebLive_d.flightstate =  fsd_state;
			DataPackageWebLive_d.gps         =  gps_d;
			DataPackageWebLive_d.ign         =  igniters;
			DataPackageWebLive_d.sensors     = *sensors;
			DataPackageWebLive_d.servo       = *servos;

			xQueueOverwrite(queue_MainToWeb, (void *)&DataPackageWebLive_d); // Add to Web queue
		}

	}
	vTaskDelete(NULL);
}

/**
 * @brief Task dedicatet to telemetry handling
 *
 * @param pvParameter
 */
void task_kpptr_telemetry(void *pvParameter){
#if defined (RF_BUSY_PIN) && defined (RF_RST_PIN) && defined (SPI_SLAVE_SX1262_PIN)
	while(LORA_init() != ESP_OK){
		ESP_LOGW(TAG, "Telemetry task - failed to prepare Lora");
		SysMgr_checkout(checkout_lora, check_fail);
		vTaskDelay(pdMS_TO_TICKS( 1000 ));
	}

	SysMgr_checkout(checkout_lora, check_ready);
	TMTC_init();

	while(1){
		TMTC_process();
		vTaskDelay(1);
	}
#else
	SysMgr_checkout(checkout_lora, check_ready);
	while(1){
		vTaskDelay(pdMS_TO_TICKS( 1000 ));
	}
#endif
}

/**
 * @brief Task that manages data storage
 * @param pvParameter
 */
void task_kpptr_storage(void *pvParameter){
	TickType_t xLastWakeTime = 0;

	esp_err_t status = ESP_FAIL;
	while(status != ESP_OK){
		status = ESP_OK;
		status |= Storage_init();
		status |= SD_init();
		ESP_LOGW(TAG, "Storage task - failed to prepare storage");
		SysMgr_checkout(checkout_storage, check_void);
		vTaskDelay(pdMS_TO_TICKS( 3000 ));
	}

	DataPackage_t * DataPackage_ptr;
	uint32_t write_error_cnt = 0;

	vTaskDelay(pdMS_TO_TICKS( 2000 ));
	ESP_LOGI(TAG, "Task Storage - ready!");
	SysMgr_checkout(checkout_storage, check_ready);

	xLastWakeTime = xTaskGetTickCount ();
	while(1){
		// Minimum 2 Ticks for 1 loop - avoid blocking Flash memory for too long
		vTaskDelayUntil(&xLastWakeTime, 2);

		if(FSD_getState() == FLIGHTSTATE_SHUTDOWN){
#if defined(SD_ENABLED)
			if(SD_exportFlightLog() != ESP_OK){
				ESP_LOGE(TAG, "SD flight log export failed");
			} else {
				Storage_erase(CONFIG_KPPTR_MASTERKEY);
			}
#endif
			while(1){
				vTaskDelay(pdMS_TO_TICKS(1000));
			}
		}

		// Skip if we are not flying yet
		if((FSD_getState() < FLIGHTSTATE_BOOST) || (FSD_getState() >= FLIGHTSTATE_SHUTDOWN)){
				continue;
		}

		/* One schema frame per loop, before any sample. */
		{
			uint8_t header[LOG_SCHEMA_MAX_PAYLOAD];
			esp_err_t schema = LogSchema_generate(header, sizeof(header));
			if(schema != ESP_ERR_NOT_FOUND){
				if(schema != ESP_OK || Storage_writeHeader(header, LogSchema_size()) != ESP_OK){
					LogSchema_rewind();
				}
				continue;
			}
		}

		// Skip if timeout occured (max 100ms)
		if(DM_getUsedPointerFromMainRB_wait(&DataPackage_ptr) != ESP_OK){
			ESP_LOGI(TAG, "Storage timeout");
			continue;
		}

		// Skip if too many write errors occured but free used pointer
		if(write_error_cnt > 1000){
			static bool storage_fail_reported = false;
			if(storage_fail_reported == false){
				ESP_LOGE(TAG, "Storage: too many write errors, halting writes");
				SysMgr_checkout(checkout_storage, check_fail);
				storage_fail_reported = true;
			}
			DM_returnUsedPointerToMainRB(&DataPackage_ptr);
			continue;
		}

		// Try write data to Flash
		if(Storage_writePacket((void*)DataPackage_ptr, sizeof(DataPackage_t)) != ESP_OK){
			ESP_LOGE(TAG, "Storage task - packet write fail");
			write_error_cnt++;
		} else {
			write_error_cnt = 0;	// Reset error counter if write successful
		}

		DM_returnUsedPointerToMainRB(&DataPackage_ptr);
	}
}

/**
 * @brief Utility task for low priority functions
 * 
 * @param pvParameter
 */
void task_kpptr_utils(void *pvParameter){
	TickType_t 	         xLastWakeTime = 0;
	uint32_t 	           interval_ms = 10;
	DataPackageWebLive_t DataPackageWebLive_d;
	esp_err_t 	         status = ESP_FAIL;

	while(status != ESP_OK){
		status  = ESP_OK;
		status |= LED_init(interval_ms);
		status |= BUZZER_init();

		if(status != ESP_OK){
			ESP_LOGW(TAG, "Task Utils - failed to init!");
			SysMgr_checkout(checkout_utils, check_fail);
			vTaskDelay(pdMS_TO_TICKS( 1000 ));
		}
	}

	ESP_LOGI(TAG, "Task Utils - ready!");

#if !defined GNSS_UART
	SysMgr_checkout(checkout_gnss, check_ready);
#endif

	SysMgr_checkout(checkout_utils, check_ready);
	xLastWakeTime = xTaskGetTickCount ();
	
	while(1){
		vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS( interval_ms ));
		LED_srv();

		if(xQueueReceive(queue_MainToWeb, &DataPackageWebLive_d, 0)){
			Web_live_from_DataPackage(&DataPackageWebLive_d);

#if defined GNSS_UART
			// Change GNSS component status if fix is OK
			if(GPS_checkStatus() == ESP_OK){
				static sysmgr_checkout_state_t gnss_ready_check = check_void;
				if((gnss_ready_check == check_void)
						/*&& (DataPackage_ptr->sensors.gnss_fix)*/){
					gnss_ready_check = check_ready;
					SysMgr_checkout(checkout_gnss, check_ready);
				}
			} else {
				SysMgr_checkout(checkout_gnss, check_fail);
			}
#endif

		}
	}
	vTaskDelete(NULL);
}

/**
 * @brief Effector task - manages all igniters, servos etc
 * 
 * @param pvParameter
 */
void task_kpptr_effector(void *pvParameter){
	TickType_t 	  xLastWakeTime = 0;
	uint32_t 	  interval_ms = 20;
	esp_err_t 	  status = ESP_FAIL;

	while(status != ESP_OK){
		status  = ESP_OK;
		status |= IGN_init();
#ifdef BOARD_SERVO_PWM_NUM
		status |= Servo_init(1500, 2500, 50);
#endif
		status |= SBUS_init();
		status |= Effector_init();

		if(status != ESP_OK){
			ESP_LOGW(TAG, "Task Effector - failed to init!");
			SysMgr_checkout(checkout_effector, check_fail);
			vTaskDelay(pdMS_TO_TICKS( 1000 ));
		}
	}

	// Effector_init() sets type defaults for every output (igniters: 100 ms pulse,
	// arming required). Flight events start with no actions: bind them here.
	//
	// Effector_bindEvent(event, effector, delay_ms, act, value)
	//   event     EFFECTOR_EVENT_LIFTOFF, _BURNOUT_1, _IGNITION_2, _BURNOUT_2, _APOGEE,
	//             _DROGUE_DEPLOY, _MAIN_DEPLOY, _LANDING, _CANSAT_BATCH_1..4
	//   effector  EFFECTOR_IGN_1..4, EFFECTOR_SERVO_1..4, EFFECTOR_SBUS_1..8
	//   delay_ms  0 = immediately, else this long after the event (10 ms steps, max 60000)
	//   act       EFFECTOR_ACT_ACTIVATE / _DEACTIVATE / _SET (value -100..100)
	// Up to 8 bindings per event, run in the order bound. Bindings to outputs the
	// board does not have are rejected with an error in the log.
	Effector_bindEvent(EFFECTOR_EVENT_IGNITION_2,    EFFECTOR_IGN_3, 0, EFFECTOR_ACT_ACTIVATE, 0);	// second stage
	Effector_bindEvent(EFFECTOR_EVENT_DROGUE_DEPLOY, EFFECTOR_IGN_1, 0, EFFECTOR_ACT_ACTIVATE, 0);	// drogue
	Effector_bindEvent(EFFECTOR_EVENT_MAIN_DEPLOY,   EFFECTOR_IGN_2, 0, EFFECTOR_ACT_ACTIVATE, 0);	// main

#ifdef CFG_CANSAT_ROCKET
	// Cansat release: Cansat_driver triggers EFFECTOR_EVENT_CANSAT_BATCH_1..4.
	// S.BUS 2..5 = driver channel indices 1..4, the same channels as before (temporary,
	// until the S.BUS rework). Release servos stay open once activated and work without
	// arming (as before).
	const effector_cfg_t cansat_cfg = {
		.active_value       = 100,
		.inactive_value     = 0,
		.ignore_arm         = true,
		.activation_time_ms = EFFECTOR_ACTIVATION_INFINITE,
	};
	Effector_configure(EFFECTOR_SBUS_2, &cansat_cfg);
	Effector_configure(EFFECTOR_SBUS_3, &cansat_cfg);
	Effector_configure(EFFECTOR_SBUS_4, &cansat_cfg);
	Effector_configure(EFFECTOR_SBUS_5, &cansat_cfg);
	Effector_bindEvent(EFFECTOR_EVENT_CANSAT_BATCH_1, EFFECTOR_SBUS_2, 0, EFFECTOR_ACT_ACTIVATE, 0);
	Effector_bindEvent(EFFECTOR_EVENT_CANSAT_BATCH_2, EFFECTOR_SBUS_3, 0, EFFECTOR_ACT_ACTIVATE, 0);
	Effector_bindEvent(EFFECTOR_EVENT_CANSAT_BATCH_3, EFFECTOR_SBUS_4, 0, EFFECTOR_ACT_ACTIVATE, 0);
	Effector_bindEvent(EFFECTOR_EVENT_CANSAT_BATCH_4, EFFECTOR_SBUS_5, 0, EFFECTOR_ACT_ACTIVATE, 0);
#endif

	ESP_LOGI(TAG, "Task Effetor - ready!");

	SysMgr_checkout(checkout_effector, check_ready);
	xLastWakeTime = xTaskGetTickCount ();

	while(1){
		vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS( interval_ms ));
		Effector_srv();
	}

	vTaskDelete(NULL);
}

/**
 * @brief Task handling Analog measurements
 *
 * @param pvParameter
 */
void task_kpptr_analog(void *pvParameter){
	TickType_t 				xLastWakeTime = 0;
	uint32_t 				interval_ms = 100;
	uint32_t				ign_led_cnt = 0;
	sysmgr_checkout_state_t vbat_ok = check_void;
	Analog_meas_t 			Analog_meas;
#if (LED_POS_BAT >= 0)
	int32_t					last_bat_led_colour = -1;
#endif

	while(Analog_init(100, 0.2f) != ESP_OK){
		ESP_LOGW(TAG, "Task Analog - failed to init!");
		SysMgr_checkout(checkout_analog, check_fail);
		vTaskDelay(pdMS_TO_TICKS( 1000 ));
	}
	ESP_LOGI(TAG, "Task Analog - ready!");

	xLastWakeTime = xTaskGetTickCount ();
	while(1){
		vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS( interval_ms ));
		Analog_update(&Analog_meas);
		Web_status_updateAnalog(Analog_meas.vbat_mV/1000.0f,
								Analog_getIGNstate(&Analog_meas, 0), Analog_getIGNstate(&Analog_meas, 1),
								Analog_getIGNstate(&Analog_meas, 2), Analog_getIGNstate(&Analog_meas, 3));

#if (LED_POS_BAT >= 0)
		led_colour_t bat_led_colour = (Analog_meas.vbat_mV >= BATTERY_LED_GREEN_THRESHOLD_MV)  ? COLOUR_GREEN :
		                              (Analog_meas.vbat_mV >= BATTERY_LED_ORANGE_THRESHOLD_MV) ? COLOUR_ORANGE : COLOUR_RED;
		if((bat_led_colour != last_bat_led_colour) && (LED_setBAT(bat_led_colour, 20, 100, 0, 0) == ESP_OK)){
			last_bat_led_colour = bat_led_colour;
		}
#endif

		if((vbat_ok != check_ready) && (Analog_meas.vbat_mV > 3700.0f)){
			vbat_ok = check_ready;
			SysMgr_checkout(checkout_analog, check_ready);
		}

		if((ign_led_cnt % 40) == 0){
			ign_led_cnt = 0;

			for(uint8_t i=0; i<IGN_NUM; i++){
				LED_setIGN(i, 20, Analog_meas.IGN_det[i]);
			}
		}
		ign_led_cnt++;

		xQueueOverwrite(queue_AnalogToMain, (void *)&Analog_meas);
	}
	vTaskDelete(NULL);
}

/**
 * @brief System Manager Task - checks components health
 *
 * @param pvParameter
 */
void task_kpptr_sysmgr(void *pvParameter){
	int64_t ready_to_arm_time = 0;
	uint8_t ready_to_arm_time_passed = 0;
	ESP_LOGI(TAG, "SysMgr ready");
	SysMgr_checkout(checkout_sysmgr, check_ready);


	int64_t auto_arming_time = 30000000UL;
	bool auto_arming = true;
	Preferences_data_t pref;
	
	//Check if auto arming time is between 30s and 10 minutes
	if(Preferences_get(&pref) == ESP_OK && pref.auto_arming_time_s >= 30 && pref.auto_arming_time_s <= 300){
		auto_arming_time = (int64_t)(pref.auto_arming_time_s * 1000000);
	}
	if(Preferences_get(&pref) == ESP_OK){
		auto_arming = pref.auto_arming;
	}

	while(1){
		SysMgr_update();	// Process new messages

		switch(SysMgr_getCheckoutStatus()){
		case check_ready:
			LED_blinkWS(LED_STAT, COLOUR_GREEN, 20, 100, 0, 0);
			break;

		case check_void:
			LED_blinkWS(LED_STAT, COLOUR_ORANGE, 20, 100, 0, 0);
			break;

		case check_fail:
			LED_blinkWS(LED_STAT, COLOUR_RED, 20, 300, 300, 0);
			break;

		default:
			break;
		}

		switch(SysMgr_getArm()){
		case system_armed:
			LED_blinkWS(LED_ARM, COLOUR_GREEN, 20, 100, 0, 0);
			break;

		case system_dissarmed:
			LED_blinkWS(LED_ARM, COLOUR_ORANGE, 20, 100, 0, 0);
			break;

		case system_arming_error:
			LED_blinkWS(LED_ARM, COLOUR_RED, 20, 300, 300, 0);
			break;

		default:
			break;
		}

		Web_status_updateSysMgr(esp_timer_get_time()/1000, 	SysMgr_getCheckoutStatus(), 	SysMgr_getComponentState(checkout_analog),
												SysMgr_getComponentState(checkout_lora), 	SysMgr_getComponentState(checkout_main),
												SysMgr_getComponentState(checkout_storage), SysMgr_getComponentState(checkout_sysmgr),
												SysMgr_getComponentState(checkout_utils), 	SysMgr_getComponentState(checkout_web),
												SysMgr_getComponentState(checkout_effector),
												SysMgr_getArm());

		//----- Autoarming ----------
		if(FSD_checkArmed() == DISARMED && !ready_to_arm_time_passed){
			if(SysMgr_getCheckoutStatus() == check_ready){
				if(ready_to_arm_time == 0){
					ready_to_arm_time = esp_timer_get_time();
				}
				if((esp_timer_get_time() - ready_to_arm_time) > auto_arming_time && auto_arming == true){
					FSD_arming();
					ready_to_arm_time_passed = 1;
				}
			}
		}
		if(FSD_checkArmed() == ARMED && SysMgr_getArm() != system_armed){
			SysMgr_setArm(system_armed);
			ready_to_arm_time_passed = 1;	// backstop has done its job; hands off after any arm (manual or auto)
			BUZZER_beep(60, 60, 5);
		}

		if(FSD_checkArmed() == DISARMED && SysMgr_getArm() == system_armed){
			SysMgr_setArm(system_dissarmed);
		}

		//----- FSD change beep ----------
		static flightstate_t fsd_prev = FLIGHTSTATE_PREFLIGHT;
		flightstate_t fsd_new = FSD_getState();
		if(fsd_new == FLIGHTSTATE_FREEFALL){
			fsd_prev = fsd_new;
			BUZZER_beep(20, 20, 5);
		}
		else if(fsd_new == FLIGHTSTATE_DRAGCHUTE_FALL){
			fsd_prev = fsd_new;
			BUZZER_beep(4000, 0, 1);
		}
		else if((fsd_new >= FLIGHTSTATE_PREFLIGHT) && (fsd_prev != fsd_new)){
			fsd_prev = fsd_new;
			BUZZER_beep(70, 50, 2);
		}


		vTaskDelay(pdMS_TO_TICKS( 100 )); // Limit loop rate to max 10Hz
	}
}

/**
 * @brief Main entry task
 * 
 */
void app_main(void)
{
	vTaskDelay(pdMS_TO_TICKS(5000)); //Delay used to monitor via serial, debug feature
    nvs_flash_init();
    Web_storageInit();
    Preferences_init();
    wifi_enable();
    SysMgr_init();

    // Init Web component and make checkout
    if(Web_init() == ESP_OK){
    	SysMgr_checkout(checkout_web, check_ready);
    } else {
    	SysMgr_checkout(checkout_web, check_fail);
    }

    SPI_init();
    DM_init();


    Preferences_data_t pref;
	if(Preferences_get(&pref) == ESP_OK){
		Web_status_updateconfig(0, 12345, pref.drouge_alt_m, pref.main_alt_m);
	}

    //----- Create queues ---------
    queue_AnalogToMain    = xQueueCreate( 1, sizeof( Analog_meas_t        ) );
    queue_MainToWeb 	  = xQueueCreate( 1, sizeof( DataPackageWebLive_t ) );

    //----- Check queues ----------
    if(queue_AnalogToMain == 0)   	ESP_LOGE(TAG, "Failed to create queue -> queue_AnalogToMain");
	if(queue_MainToWeb == 0)    	ESP_LOGE(TAG, "Failed to create queue -> queue_MainToWeb");

    xTaskCreatePinnedToCore(&task_kpptr_sysmgr, 	"task_kpptr_sysmgr", 	1024*4, NULL, configMAX_PRIORITIES - 10, NULL, ESP_CORE_0);
    xTaskCreatePinnedToCore(&task_kpptr_utils, 		"task_kpptr_utils", 	1024*4, NULL, configMAX_PRIORITIES - 13, NULL, ESP_CORE_0);
    xTaskCreatePinnedToCore(&task_kpptr_analog, 	"task_kpptr_analog", 	1024*4, NULL, configMAX_PRIORITIES - 20, NULL, ESP_CORE_0);
    xTaskCreatePinnedToCore(&task_kpptr_storage,	"task_kpptr_storage",   1024*8, NULL, configMAX_PRIORITIES - 3,  NULL, ESP_CORE_0);
    xTaskCreatePinnedToCore(&task_kpptr_telemetry,	"task_kpptr_telemetry", 1024*4, NULL, configMAX_PRIORITIES - 4,  NULL, ESP_CORE_0);
	xTaskCreatePinnedToCore(&task_kpptr_effector,	"task_kpptr_effector", 	1024*4, NULL, configMAX_PRIORITIES - 2,  NULL, ESP_CORE_0);

    vTaskDelay(pdMS_TO_TICKS( 40 ));
    xTaskCreatePinnedToCore(&task_kpptr_main,		"task_kpptr_main",      1024*8, NULL, configMAX_PRIORITIES - 1,  NULL, ESP_CORE_1);

    while (true) {
    	vTaskDelay(pdMS_TO_TICKS( 1000 )); // Limit loop rate to max 1Hz
    }
}
