#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "effector_ids.h"

/*!< Timed-activation resolution, in ms. Non-zero activation_time_ms values
 *   passed to Effector_configure() must be a multiple of this. */
#define EFFECTOR_ACTIVATION_RESOLUTION_MS  10U
/*!< Minimum non-zero activation time, in ms. */
#define EFFECTOR_ACTIVATION_MIN_MS         10U
/*!< Maximum activation time, in ms. */
#define EFFECTOR_ACTIVATION_MAX_MS         10000U
/*!< activation_time_ms value meaning "stay active until explicitly deactivated". */
#define EFFECTOR_ACTIVATION_INFINITE       0U

/*!< Default igniter pulse length, in ms. */
#define EFFECTOR_IGN_DEFAULT_PULSE_MS      100U

/**
 * @brief Physical backend type for an effector. Follows from the effector ID.
 */
typedef enum {
    EFFECTOR_TYPE_IGNITER,      /*!< Igniter via IGN_driver. */
    EFFECTOR_TYPE_SERVO_PWM,    /*!< PWM servo via Servo_driver. */
    EFFECTOR_TYPE_SERVO_SBUS,   /*!< S.BUS channel via SBUS_driver. */
} effector_type_t;

/**
 * @brief Arming status for a group of effectors.
 */
typedef enum {
    EFFECTOR_DISARMED,
    EFFECTOR_ARMED,
} effector_arm_t;

/**
 * @brief Timed-activation state of a single effector.
 */
typedef enum {
    EFFECTOR_STATE_IDLE,    /*!< Not running a timed activation window. */
    EFFECTOR_STATE_ACTIVE,  /*!< Activated; if activation_time_ms != 0, will
                              *  auto-deactivate once Effector_srv() observes
                              *  the deadline has passed. */
} effector_state_t;

/**
 * @brief User-settable behaviour of one effector.
 *
 * Defaults set by Effector_init():
 *   igniter: active 1,   inactive 0, arming required, 100 ms pulse
 *   servo:   active 100, inactive 0, arming required, stays active
 */
typedef struct {
    int8_t   active_value;        /*!< Value commanded by Effector_activate() (-100…+100). */
    int8_t   inactive_value;      /*!< Value commanded by Effector_deactivate() (-100…+100). */
    bool     ignore_arm;          /*!< If true, arming checks are skipped for this effector. */
    uint32_t activation_time_ms;  /*!< EFFECTOR_ACTIVATION_INFINITE (0) = stay active.
                                    *  Otherwise 10…10000, 10 ms steps: minimum time
                                    *  Effector_activate() keeps this effector active before
                                    *  Effector_srv() auto-deactivates it. This is a floor:
                                    *  actual on-time is extended by however late the next
                                    *  Effector_srv() call lands after the deadline. */
} effector_cfg_t;

/**
 * @brief Single effector entry (read-only view, see Effector_getData()).
 */
typedef struct {
    effector_type_t    type;
    bool               available;          /*!< Hardware exists on this board. */
    effector_cfg_t     cfg;
    int8_t             current_value;      /*!< Last successfully commanded value. */
    effector_state_t   state;              /*!< Current timed-activation state. */
    uint32_t           deadline_ms;        /*!< ms since boot (esp_timer_get_time()/1000) at which
                                              *  this effector should auto-deactivate. Only meaningful
                                              *  while state == EFFECTOR_STATE_ACTIVE and
                                              *  cfg.activation_time_ms != 0. */
} Effector_t;


//===================================================================================
//----- Flight events ---------------------------------------------------------------
//===================================================================================

/**
 * @brief Flight events. Triggered with Effector_eventTrigger() by FlightStateDetector
 *        (flight phases) and Cansat_driver (cansat batches). Each event runs up to
 *        EFFECTOR_EVENT_MAX_ACTIONS actions bound with Effector_bindEvent().
 */
typedef enum {
    EFFECTOR_EVENT_LIFTOFF,         /*!< PREFLIGHT -> BOOST. */
    EFFECTOR_EVENT_BURNOUT_1,       /*!< BOOST -> SECOND_STAGE_DELAY (first stage burnout). */
    EFFECTOR_EVENT_IGNITION_2,      /*!< -> SECOND_STAGE_IGNITION (time to light the second stage). */
    EFFECTOR_EVENT_BURNOUT_2,       /*!< SECOND_STAGE_BOOST -> FREEFLIGHT (second stage burnout). */
    EFFECTOR_EVENT_APOGEE,          /*!< -> FREEFALL (apogee detected). */
    EFFECTOR_EVENT_DROGUE_DEPLOY,   /*!< First parachute deployment. */
    EFFECTOR_EVENT_MAIN_DEPLOY,     /*!< Second (main) parachute deployment. */
    EFFECTOR_EVENT_LANDING,         /*!< -> LANDING. */
    EFFECTOR_EVENT_CANSAT_BATCH_1,  /*!< Cansat batch 1 release (Cansat_driver). */
    EFFECTOR_EVENT_CANSAT_BATCH_2,  /*!< Cansat batch 2 release. */
    EFFECTOR_EVENT_CANSAT_BATCH_3,  /*!< Cansat batch 3 release. */
    EFFECTOR_EVENT_CANSAT_BATCH_4,  /*!< Cansat batch 4 release. */
    EFFECTOR_EVENT_COUNT            /*!< Number of events (not an event). */
} effector_event_t;

#define EFFECTOR_EVENT_MAX_ACTIONS      8U
/*!< Per-action delay resolution and limit, in ms. */
#define EFFECTOR_DELAY_RESOLUTION_MS    10U
#define EFFECTOR_DELAY_MAX_MS           60000U

/**
 * @brief What an event action does to its effector.
 */
typedef enum {
    EFFECTOR_ACT_ACTIVATE,      /*!< Effector_activate(): active value, timed if configured. */
    EFFECTOR_ACT_DEACTIVATE,    /*!< Effector_deactivate(): inactive value. */
    EFFECTOR_ACT_SET,           /*!< Effector_set(value). */
} effector_act_t;

/**
 * @brief One action of an event.
 */
typedef struct {
    effector_id_t  id;          /*!< Effector to drive. */
    effector_act_t act;         /*!< What to do. */
    int8_t         value;       /*!< Used by EFFECTOR_ACT_SET only (-100…+100). */
    uint16_t       delay_ms;    /*!< 0 = run immediately in the caller of Effector_eventTrigger().
                                  *  Otherwise run by Effector_srv() this long after the trigger
                                  *  (never earlier, up to one Effector_srv() period later).
                                  *  Multiple of 10 ms, max EFFECTOR_DELAY_MAX_MS. */
} effector_action_t;

/**
 * @brief Actions of one event.
 */
typedef struct {
    uint8_t           count;                                  /*!< 0…EFFECTOR_EVENT_MAX_ACTIONS. */
    effector_action_t actions[EFFECTOR_EVENT_MAX_ACTIONS];
} effector_event_cfg_t;


//===================================================================================
//----- Effector API ----------------------------------------------------------------
//===================================================================================

/**
 * @brief Initialises all effectors with their type defaults, sets every available
 *        effector to its inactive value and disarms igniters and servos.
 *        Every flight event starts with no actions: bind them afterwards with
 *        Effector_bindEvent() (done in main.c).
 *        Call after IGN_init(), Servo_init() and SBUS_init().
 */
esp_err_t Effector_init();

/**
 * @brief Returns true if the hardware behind this effector exists on the current board.
 */
bool Effector_isAvailable(effector_id_t id);

/**
 * @brief Backend type of an effector ID (valid for any id < EFFECTOR_COUNT).
 */
effector_type_t Effector_getType(effector_id_t id);

/**
 * @brief Short name of an effector, e.g. "IGN1", "SERVO3", "SBUS8". "?" if out of range.
 */
const char * Effector_name(effector_id_t id);

/**
 * @brief Changes the behaviour of one effector.
 * @return ESP_OK, ESP_ERR_INVALID_ARG (id/cfg out of range: activation_time_ms must be 0
 *         or in [EFFECTOR_ACTIVATION_MIN_MS, EFFECTOR_ACTIVATION_MAX_MS] and a multiple of
 *         EFFECTOR_ACTIVATION_RESOLUTION_MS; values in -100…+100),
 *         ESP_ERR_NOT_SUPPORTED if the board does not have this effector.
 */
esp_err_t Effector_configure(effector_id_t id, const effector_cfg_t * cfg);

/**
 * @brief Reads the current configuration of one effector.
 * @return ESP_OK, ESP_ERR_INVALID_ARG if id is out of range or cfg is NULL.
 */
esp_err_t Effector_getConfig(effector_id_t id, effector_cfg_t * cfg);

/**
 * @brief Arms all igniter-type effectors.
 */
void Effector_armIgniters();

/**
 * @brief Disarms all igniter-type effectors and cancels pending delayed event actions.
 */
void Effector_disarmIgniters();

/**
 * @brief Arms all servo-type effectors (PWM and SBUS).
 */
void Effector_armServos();

/**
 * @brief Disarms all servo-type effectors (PWM and SBUS) and cancels pending delayed
 *        event actions.
 */
void Effector_disarmServos();

/**
 * @brief Commands an effector to an arbitrary value (-100…+100).
 *        Respects the arming flags unless ignore_arm is set for this effector.
 *        This is a direct/manual override: it does not start or extend a timed
 *        activation window, and always leaves the effector in EFFECTOR_STATE_IDLE.
 * @return ESP_OK, ESP_ERR_INVALID_ARG, ESP_ERR_NOT_SUPPORTED (not on this board),
 *         or ESP_ERR_INVALID_STATE if blocked by arming.
 */
esp_err_t Effector_set(effector_id_t id, int8_t value);

/**
 * @brief Commands an effector to its active value and, if activation_time_ms != 0,
 *        starts its timed activation window (deadline from esp_timer_get_time()/1000).
 *        Effector_srv() deactivates it once the deadline has passed.
 */
esp_err_t Effector_activate(effector_id_t id);

/**
 * @brief Commands an effector to its inactive value and clears any pending timed
 *        activation window (state becomes EFFECTOR_STATE_IDLE).
 */
esp_err_t Effector_deactivate(effector_id_t id);

/**
 * @brief Periodic service. Call every 10..50 ms (effector task: 20 ms).
 *        1. Runs delayed event actions whose time has come.
 *        2. Auto-deactivates timed effectors whose deadline has passed.
 *        Both are floors, never early: worst-case lateness is one call period.
 */
void Effector_srv(void);

/**
 * @brief Returns a pointer to the entry for inspection (not synchronised; read-only use).
 * @return Pointer to Effector_t, or NULL if id is out of range or not available on this board.
 */
const Effector_t * Effector_getData(effector_id_t id);


//===================================================================================
//----- Event API -------------------------------------------------------------------
//===================================================================================

/**
 * @brief Binds an effector action to a flight event. Appends: an event's actions run in
 *        the order they were bound. Events have no actions until bound (main.c).
 *        A rejected binding changes nothing.
 * @param ev        Flight event.
 * @param id        Effector to drive.
 * @param delay_ms  0 = run immediately when the event fires (in the caller of
 *                  Effector_eventTrigger()). Otherwise run by Effector_srv() this long
 *                  after the event: 10 ms steps, max EFFECTOR_DELAY_MAX_MS.
 * @param act       EFFECTOR_ACT_ACTIVATE (active value, timed if configured),
 *                  EFFECTOR_ACT_DEACTIVATE (inactive value) or EFFECTOR_ACT_SET (value).
 * @param value     Value for EFFECTOR_ACT_SET (-100…+100); ignored for the others.
 * @return ESP_OK,
 *         ESP_ERR_INVALID_ARG (event/effector/act/value/delay out of range),
 *         ESP_ERR_NOT_SUPPORTED (effector not on this board),
 *         ESP_ERR_NO_MEM (event already has EFFECTOR_EVENT_MAX_ACTIONS actions).
 */
esp_err_t Effector_bindEvent(effector_event_t ev, effector_id_t id, uint16_t delay_ms,
                             effector_act_t act, int8_t value);

/**
 * @brief Removes all actions bound to one event and cancels its pending delayed actions.
 * @return ESP_OK, ESP_ERR_INVALID_ARG for an unknown event.
 */
esp_err_t Effector_eventClear(effector_event_t ev);

/**
 * @brief Reads the actions bound to one event.
 */
esp_err_t Effector_eventGetConfig(effector_event_t ev, effector_event_cfg_t * cfg);

/**
 * @brief Triggers a flight event.
 *        Actions with delay_ms == 0 run now, in the caller's task, in table order.
 *        Actions with a delay are scheduled for Effector_srv(). An action that is already
 *        pending keeps its original due time (re-triggering cannot postpone it).
 *        Re-triggering an event runs its immediate actions again.
 *        Arming is checked when each action runs. A failing action is logged; the
 *        remaining actions still run.
 * @return ESP_OK, ESP_ERR_INVALID_ARG for an unknown event, ESP_FAIL if any immediate
 *         action failed.
 */
esp_err_t Effector_eventTrigger(effector_event_t ev);

/**
 * @brief Undoes an event: cancels its pending delayed actions and deactivates (inactive
 *        value) every effector bound to it, immediately, in binding order. Used e.g. to
 *        close a cansat batch in manual mode. A failing deactivation is logged; the
 *        rest still run.
 * @return ESP_OK, ESP_ERR_INVALID_ARG for an unknown event, ESP_FAIL if any
 *         deactivation failed.
 */
esp_err_t Effector_eventReset(effector_event_t ev);

/**
 * @brief Cancels every pending delayed event action.
 */
void Effector_eventCancelPending(void);

/**
 * @brief Number of delayed event actions waiting to run.
 */
uint8_t Effector_eventPendingCount(void);

/**
 * @brief Bit mask of events triggered since Effector_init(): bit n = event n.
 */
uint16_t Effector_eventFiredMask(void);

/**
 * @brief Short name of an event, e.g. "DROGUE_DEPLOY". "?" if out of range.
 */
const char * Effector_eventName(effector_event_t ev);
