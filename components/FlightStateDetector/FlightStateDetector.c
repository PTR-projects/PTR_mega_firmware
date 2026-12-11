#include <stdio.h>
#include <stdbool.h>
#include "esp_log.h"
#include "esp_err.h"
#include "AHRS_driver.h"
#include "Preferences.h"
#include "Effector_driver.h"
#include "FlightStateDetector.h"

#define TIME_ELAPSED(start_ms, now_ms, wait_ms) (start_ms <= (now_ms - wait_ms))
#define ALTITUDE_DROP_TRIGGER 10.0f

//----- Our defines ----------
#define APO 			0
#define MAIN 			1
#define SECOND_STAGE	2
#define AUX 			3
 
//----- Private functions ----------
static void FlightState_STARTUP					(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs);
static void FlightState_PREFLIGHT				(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs);
static void FlightState_BOOST					(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs);
static void FlightState_SECOND_STAGE_DELAY		(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs);
static void FlightState_SECOND_STAGE_IGNITION	(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs);
static void FlightState_SECOND_STAGE_BOOST		(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs);
static void FlightState_FREEFLIGHT				(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs);
static void FlightState_FREEFALL				(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs);
static void FlightState_DRAGCHUTE_FALL			(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs);
static void FlightState_DRAGCHUTE_FAILURE		(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs);
static void FlightState_MAINSHUTE_FALL			(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs);
static void FlightState_RECOVERY_FAILURE		(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs);
static void FlightState_LANDING					(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs);
static void FlightState_SHUTDOWN				(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs);
static void FSD_triggerTransitionEvents		(flightstate_t prev_state, flightstate_t new_state);

//----- Private variables ----------
static FlightState_t flightState_d;
static AHRS_t * 	 AHRS_ptr;
static FSD_settings_t FSD_settings_d;
static const char *TAG = "FSD";

static uint64_t stateChangeTime = 0;
static armingstatus_t armstatus_d = DISARMED;

void FSD_arming(){
	armstatus_d = ARMED;

	Effector_armServos();
	Effector_armIgniters();
}

void FSD_disarming(){
	armstatus_d = DISARMED;
	Effector_disarmServos();
	Effector_disarmIgniters();
}

armingstatus_t IRAM_ATTR FSD_checkArmed(){
	return armstatus_d;
}

flightstate_t IRAM_ATTR FSD_getState(){
	return flightState_d.state;
}

void FSD_forceState(flightstate_t new_state){
	flightState_d.state = new_state;
}

esp_err_t FSD_init(AHRS_t * ahrs){
	if(ahrs == NULL){
		return ESP_FAIL;
	}

	Preferences_data_t pref;
	if(Preferences_get(&pref) == ESP_OK){
		FSD_settings_d.drouge_alt 		= (float)pref.drouge_alt_m;
		FSD_settings_d.main_alt 		= (float)pref.main_alt_m;
		FSD_settings_d.max_tilt 		= (float)pref.max_tilt_deg;
		FSD_settings_d.rail_height 		= (float)pref.rail_height_mm;
		FSD_settings_d.staging_delay_ms	= pref.staging_delay_ms;
		FSD_settings_d.staging_max_tilt = (float)pref.staging_max_tilt;
	}
	else {
		return ESP_FAIL;
	}

	AHRS_ptr = ahrs;

	flightState_d.state = FLIGHTSTATE_STARTUP;
	FSD_disarming();
	

	return ESP_OK;
}

esp_err_t IRAM_ATTR FSD_detect(uint64_t time_ms){
	if(FSD_checkArmed() == DISARMED){
		flightState_d.state = FLIGHTSTATE_STARTUP;
		Sensors_UpdateReferencePressure();
		AHRS_resetMaxAltitude();
		Sensors_calibrateGyro(0.1f);
		return ESP_OK;
	}

	FlightState_t * currentState = &flightState_d;
	AHRS_t * 		ahrs 		 = AHRS_ptr;
	flightstate_t	prev_state	 = flightState_d.state;

	switch(flightState_d.state){
	case FLIGHTSTATE_STARTUP:
		FlightState_STARTUP(time_ms, currentState, ahrs);
		break;

	case FLIGHTSTATE_PREFLIGHT:
		FlightState_PREFLIGHT(time_ms, currentState, ahrs);
		break;

	case FLIGHTSTATE_BOOST:
		FlightState_BOOST(time_ms, currentState, ahrs);
		break;
	
	case FLIGHTSTATE_SECOND_STAGE_DELAY:
		FlightState_SECOND_STAGE_DELAY(time_ms, currentState, ahrs);
		break;

	case FLIGHTSTATE_SECOND_STAGE_IGNITION:
		FlightState_SECOND_STAGE_IGNITION(time_ms, currentState, ahrs);
		break;

	case FLIGHTSTATE_SECOND_STAGE_BOOST:
		FlightState_SECOND_STAGE_BOOST(time_ms, currentState, ahrs);
		break;
	
	case FLIGHTSTATE_FREEFLIGHT:
		FlightState_FREEFLIGHT(time_ms, currentState, ahrs);
		break;
	
	case FLIGHTSTATE_FREEFALL:
		FlightState_FREEFALL(time_ms, currentState, ahrs);
		break;

	case FLIGHTSTATE_DRAGCHUTE_FALL:
		FlightState_DRAGCHUTE_FALL(time_ms, currentState, ahrs);
		break;
	
	case FLIGHTSTATE_DRAGCHUTE_FAILURE:
		FlightState_DRAGCHUTE_FAILURE(time_ms, currentState, ahrs);
		break;

	case FLIGHTSTATE_MAINSHUTE_FALL:
		FlightState_MAINSHUTE_FALL(time_ms, currentState, ahrs);
		break;

	case FLIGHTSTATE_RECOVERY_FAILURE:
		FlightState_RECOVERY_FAILURE(time_ms, currentState, ahrs);
		break;

	case FLIGHTSTATE_LANDING:
		FlightState_LANDING(time_ms, currentState, ahrs);
		break;

	case FLIGHTSTATE_SHUTDOWN:
		FlightState_SHUTDOWN(time_ms, currentState, ahrs);
		break;

	default:
		ESP_LOGE(TAG, "Wrong state! Disarming!");
		FSD_disarming();
	}

	// Flight events (Effector_driver) for the transition made in this step.
	// Same main loop iteration in which the state handler changed the state.
	if(flightState_d.state != prev_state){
		FSD_triggerTransitionEvents(prev_state, flightState_d.state);
	}

	return ESP_OK;
}

/**
 * @brief Maps a flight state transition to flight events.
 *        What each event does is bound with Effector_bindEvent() in main.c.
 */
static void FSD_triggerTransitionEvents(flightstate_t prev_state, flightstate_t new_state){
	switch(new_state){
	case FLIGHTSTATE_BOOST:
		Effector_eventTrigger(EFFECTOR_EVENT_LIFTOFF);
		break;

	case FLIGHTSTATE_SECOND_STAGE_DELAY:
		Effector_eventTrigger(EFFECTOR_EVENT_BURNOUT_1);
		break;

	case FLIGHTSTATE_SECOND_STAGE_IGNITION:
		Effector_eventTrigger(EFFECTOR_EVENT_IGNITION_2);
		break;

	case FLIGHTSTATE_FREEFLIGHT:
		// Not after a failed second stage ignition (SECOND_STAGE_IGNITION -> FREEFLIGHT)
		if(prev_state == FLIGHTSTATE_SECOND_STAGE_BOOST){
			Effector_eventTrigger(EFFECTOR_EVENT_BURNOUT_2);
		}
		break;

	case FLIGHTSTATE_FREEFALL:
		Effector_eventTrigger(EFFECTOR_EVENT_APOGEE);
		break;

	case FLIGHTSTATE_DRAGCHUTE_FALL:
		Effector_eventTrigger(EFFECTOR_EVENT_DROGUE_DEPLOY);
		break;

	case FLIGHTSTATE_MAINSHUTE_FALL:
		if(prev_state == FLIGHTSTATE_DRAGCHUTE_FAILURE){
			// Drogue failure: fire the drogue event again together with the main
			Effector_eventTrigger(EFFECTOR_EVENT_DROGUE_DEPLOY);
		}
		Effector_eventTrigger(EFFECTOR_EVENT_MAIN_DEPLOY);
		break;

	case FLIGHTSTATE_LANDING:
		Effector_eventTrigger(EFFECTOR_EVENT_LANDING);
		break;

	default:
		break;
	}
}


static void IRAM_ATTR FlightState_STARTUP(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs){
	//Executed only once
	if(!(currentState->state_ready)) {
		currentState->state_ready = true;
		stateChangeTime = time_ms;
	}

	//Executed every loop
	Sensors_UpdateReferencePressure();
	Sensors_calibrateGyro(0.1f);
	AHRS_resetMaxAltitude();


	//State change conditions
	if (TIME_ELAPSED(stateChangeTime, time_ms, 500)) {
		currentState->state = FLIGHTSTATE_PREFLIGHT;
		currentState->state_ready = false;
	}
}

static void IRAM_ATTR FlightState_PREFLIGHT(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs){
	//Executed only once
	if(!(currentState->state_ready)) {
		currentState->state_ready = true;
		stateChangeTime = time_ms;
	}

	//Executed every loop
	Sensors_UpdateReferencePressure();
	Sensors_calibrateGyro(0.001f);
	AHRS_resetMaxAltitude();

	//State change conditions
	if ((TIME_ELAPSED(stateChangeTime, time_ms, 100)) && (ahrs->acc_axis_lowpass >= (2.6f * 9.81f)) ) {

		flightState_d.ignition_time_ms = time_ms;

		currentState->state = FLIGHTSTATE_BOOST;
		currentState->state_ready = false;
	}
}

static void IRAM_ATTR FlightState_BOOST(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs){
	//Executed only once
	if(!(currentState->state_ready)) {
		currentState->state_ready = true;
		stateChangeTime = time_ms;

		AHRS_setInFlight();
	}

	//Executed every loop


	//State change conditions
	if((TIME_ELAPSED(stateChangeTime, time_ms, 500))  && (ahrs->acc_axis_lowpass < 0.0f) ) {
		currentState->state = FLIGHTSTATE_SECOND_STAGE_DELAY;
		currentState->state_ready = false;
	}
}

static void IRAM_ATTR FlightState_SECOND_STAGE_DELAY(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs){
	//Executed only once
	if(!(currentState->state_ready)) {
		currentState->state_ready = true;
		stateChangeTime = time_ms;
	}

	//Executed every loop

	//State change conditions (altitude)
	if ((TIME_ELAPSED(stateChangeTime, time_ms, 200))
			&& (ahrs->max_altitude >= ahrs->altitudeP)
			&& ((ahrs->max_altitude - ahrs->altitudeP) > ALTITUDE_DROP_TRIGGER) ) {
		currentState->state = FLIGHTSTATE_FREEFALL;
		currentState->state_ready = false;
	}

	//State change conditions (second stage ignition)
	else if(TIME_ELAPSED(stateChangeTime, time_ms, FSD_settings_d.staging_delay_ms) 
			&& (ahrs->ascent_rate > 10.0f)) { 
		// EFFECTOR_EVENT_IGNITION_2 fired by FSD_triggerTransitionEvents()
		currentState->state = FLIGHTSTATE_SECOND_STAGE_IGNITION;
		currentState->state_ready = false;
	}
}

static void IRAM_ATTR FlightState_SECOND_STAGE_IGNITION(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs){
	//Executed only once
	if(!(currentState->state_ready)) {
		currentState->state_ready = true;
		stateChangeTime = time_ms;
	}

	//Executed every loop


	//State change conditions (second stage burn)
	if((TIME_ELAPSED(stateChangeTime, time_ms, 100)) && (ahrs->acc_axis_lowpass >= (2.6f * 9.81f)) ) { 
		currentState->state = FLIGHTSTATE_SECOND_STAGE_BOOST;
		currentState->state_ready = false;
	}

	//State change conditions (second stage ignition failed)
	if(TIME_ELAPSED(stateChangeTime, time_ms, 3000))
	{
		currentState->state = FLIGHTSTATE_FREEFLIGHT;
		currentState->state_ready = false;
	}

	//State change conditions (altitude)
	if ((TIME_ELAPSED(stateChangeTime, time_ms, 1000))
			&& (ahrs->max_altitude >= ahrs->altitudeP)
			&& ((ahrs->max_altitude - ahrs->altitudeP) > ALTITUDE_DROP_TRIGGER) ) {
		currentState->state = FLIGHTSTATE_FREEFALL;
		currentState->state_ready = false;
	}
}

static void IRAM_ATTR FlightState_SECOND_STAGE_BOOST(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs){
	//Executed only once
	if(!(currentState->state_ready)) {
		currentState->state_ready = true;
		stateChangeTime = time_ms;
	}

	//Executed every loop


	//State change conditions // do poprawy
	if ((TIME_ELAPSED(stateChangeTime, time_ms, 200))  && (ahrs->acc_axis_lowpass < 0.0f) ) {
		currentState->state = FLIGHTSTATE_FREEFLIGHT;
		currentState->state_ready = false;
	}
}

static void IRAM_ATTR FlightState_FREEFLIGHT(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs){
	//Executed only once
	if(!(currentState->state_ready)) {
		currentState->state_ready = true;
		stateChangeTime = time_ms;
	}

	//Executed every loop


	//State change conditions
	if ((TIME_ELAPSED(stateChangeTime, time_ms, 200))
			&& (ahrs->max_altitude >= ahrs->altitudeP)
			&& ((ahrs->max_altitude - ahrs->altitudeP) > ALTITUDE_DROP_TRIGGER) ) {
			currentState->state = FLIGHTSTATE_FREEFALL;
			currentState->state_ready = false;
	}
}

static void IRAM_ATTR FlightState_FREEFALL(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs){
	//Executed only once
	if(!(currentState->state_ready)) {
		currentState->state_ready = true;
		stateChangeTime = time_ms;
	}

	//Executed every loop


	//State change conditions
	if (/*(TIME_ELAPSED(stateChangeTime, time_ms, 100))*/ 1) {
		// EFFECTOR_EVENT_DROGUE_DEPLOY fired by FSD_triggerTransitionEvents()
		currentState->state = FLIGHTSTATE_DRAGCHUTE_FALL;
		currentState->state_ready = false;
	}
}

static void IRAM_ATTR FlightState_DRAGCHUTE_FALL(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs){
	//Executed only once
	if(!(currentState->state_ready)) {
		currentState->state_ready = true;
		stateChangeTime = time_ms;
	}

	//Executed every loop


	//State change conditions
	if ((TIME_ELAPSED(stateChangeTime, time_ms, 100) && (ahrs->altitudeP <= FSD_settings_d.main_alt))) {
		// EFFECTOR_EVENT_MAIN_DEPLOY fired by FSD_triggerTransitionEvents()
		currentState->state = FLIGHTSTATE_MAINSHUTE_FALL;
		currentState->state_ready = false;
	}
	else if((TIME_ELAPSED(stateChangeTime, time_ms, 2000) && (ahrs->ascent_rate < -60.0f))){
		currentState->state = FLIGHTSTATE_DRAGCHUTE_FAILURE;
		currentState->state_ready = false;
	}
}

static void IRAM_ATTR FlightState_DRAGCHUTE_FAILURE(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs){
	//Executed only once
	if(!(currentState->state_ready)) {
		currentState->state_ready = true;
		stateChangeTime = time_ms;
	}

	//Executed every loop


	//State change conditions
	if(TIME_ELAPSED(stateChangeTime, time_ms, 100)){
		// EFFECTOR_EVENT_DROGUE_DEPLOY + EFFECTOR_EVENT_MAIN_DEPLOY fired by FSD_triggerTransitionEvents()
		currentState->state = FLIGHTSTATE_MAINSHUTE_FALL;
		currentState->state_ready = false;
	}
}

static void IRAM_ATTR FlightState_MAINSHUTE_FALL(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs){
	//Executed only once
	if(!(currentState->state_ready)) {
		currentState->state_ready = true;
		stateChangeTime = time_ms;
	}

	//Executed every loop


	//State change conditions
	if(TIME_ELAPSED(stateChangeTime, time_ms, 5000) && (ahrs->ascent_rate < -60.0f) ){
		currentState->state = FLIGHTSTATE_RECOVERY_FAILURE;
		currentState->state_ready = false;
	}
	else if(TIME_ELAPSED(stateChangeTime, time_ms, 10000)  && (ahrs->altitudeP < 200.0f) && (ahrs->velocityP > -2.0f)){
		currentState->state = FLIGHTSTATE_LANDING;
		currentState->state_ready = false;
	}
}

static void IRAM_ATTR FlightState_RECOVERY_FAILURE(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs){
	//Executed only once
	if(!(currentState->state_ready)) {
		currentState->state_ready = true;
		stateChangeTime = time_ms;
	}

	//Executed every loop

	//State change conditions
	if(TIME_ELAPSED(stateChangeTime, time_ms, 30000)  && (ahrs->altitudeP < 200.0f) && (ahrs->velocityP > -2.0f)){
		currentState->state = FLIGHTSTATE_LANDING;
		currentState->state_ready = false;
	}
}

static void IRAM_ATTR FlightState_LANDING(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs){
	//Executed only once
	if(!(currentState->state_ready)) {
		currentState->state_ready = true;
		stateChangeTime = time_ms;
	}


	//Executed every loop

	//State change conditions
	if (TIME_ELAPSED(stateChangeTime, time_ms, 10000)){
		currentState->state = FLIGHTSTATE_SHUTDOWN;
		currentState->state_ready = false;
	}
}

static void IRAM_ATTR FlightState_SHUTDOWN(uint64_t time_ms, FlightState_t * currentState, AHRS_t * ahrs){
	// Executed only once: disarm effectors, keep FSD armed so state latches
	if(!(currentState->state_ready)) {
		currentState->state_ready = true;
		Effector_disarmServos();
		Effector_disarmIgniters();
		ESP_LOGI(TAG, "SHUTDOWN: effectors disarmed");
	}
}


