#include <string.h>
#include <stdbool.h>
#include <stdint.h>

#include "esp_log.h"
#include "esp_err.h"
#include "esp_check.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"

#include "BOARD_cfg.h"
#include "Servo_driver.h"
#include "SBUS_driver.h"
#include "IGN_driver.h"
#include "Effector_driver.h"

static const char *TAG = "Effector";

_Static_assert(EFFECTOR_COUNT == (EFFECTOR_IGN_COUNT + EFFECTOR_SERVO_COUNT + EFFECTOR_SBUS_COUNT),
               "effector_ids.h counts do not match the enum");
_Static_assert(EFFECTOR_SERVO_1 == EFFECTOR_IGN_1 + EFFECTOR_IGN_COUNT, "IGN IDs must be contiguous");
_Static_assert(EFFECTOR_SBUS_1 == EFFECTOR_SERVO_1 + EFFECTOR_SERVO_COUNT, "SERVO IDs must be contiguous");
_Static_assert(EFFECTOR_EVENT_COUNT <= 16, "Effector_eventFiredMask() is 16 bits wide");

//----- Board capabilities ----------
#if defined(IGN_NUM)
#define EFFECTOR_BOARD_IGN_NUM      (IGN_NUM)
#else
#define EFFECTOR_BOARD_IGN_NUM      0
#endif

#if defined(BOARD_SERVO_PWM_NUM)
#define EFFECTOR_BOARD_SERVO_NUM    (BOARD_SERVO_PWM_NUM)
#else
#define EFFECTOR_BOARD_SERVO_NUM    0
#endif

// Same condition SBUS_driver.c uses for the real (non-stub) driver
#if defined(UART_EXT_UART) && defined(UART_EXT_OUT) && defined(UART_EXT_IN)
#define EFFECTOR_BOARD_SBUS         1
#else
#define EFFECTOR_BOARD_SBUS         0
#endif

/* As variables, so the comparisons below stay valid when a board has 0 of a kind. */
static const int effector_board_ign_num   = EFFECTOR_BOARD_IGN_NUM;
static const int effector_board_servo_num = EFFECTOR_BOARD_SERVO_NUM;
static const int effector_board_sbus      = EFFECTOR_BOARD_SBUS;

//----- Private types ----------
typedef struct {
    bool     pending;
    uint32_t due_ms;
} effector_pending_t;

//----- Private variables ----------
static Effector_t           effector_registry[EFFECTOR_COUNT];
static volatile effector_arm_t arm_igniters = EFFECTOR_DISARMED;
static volatile effector_arm_t arm_servos   = EFFECTOR_DISARMED;

static effector_event_cfg_t effector_events[EFFECTOR_EVENT_COUNT];
static effector_pending_t   effector_pending[EFFECTOR_EVENT_COUNT][EFFECTOR_EVENT_MAX_ACTIONS];
static uint16_t             effector_fired_mask;

/* Guards effector_registry, effector_events, effector_pending and effector_fired_mask.
 * Effectors are driven from the main task (core 1: FSD, Cansat) and from the effector
 * task (core 0: Effector_srv). Critical sections only copy memory: driver calls and
 * logging always happen outside them. */
static portMUX_TYPE effector_mux = portMUX_INITIALIZER_UNLOCKED;
#define EFFECTOR_LOCK()     portENTER_CRITICAL(&effector_mux)
#define EFFECTOR_UNLOCK()   portEXIT_CRITICAL(&effector_mux)

/* Scratch buffers for Effector_srv() (single caller: effector task). */
static effector_action_t    srv_due_actions[EFFECTOR_EVENT_COUNT * EFFECTOR_EVENT_MAX_ACTIONS];
static effector_event_t     srv_due_events [EFFECTOR_EVENT_COUNT * EFFECTOR_EVENT_MAX_ACTIONS];

static const char * const effector_names[EFFECTOR_COUNT] = {
    "IGN1", "IGN2", "IGN3", "IGN4",
    "SERVO1", "SERVO2", "SERVO3", "SERVO4",
    "SBUS1", "SBUS2", "SBUS3", "SBUS4", "SBUS5", "SBUS6", "SBUS7", "SBUS8",
};

static const char * const effector_event_names[EFFECTOR_EVENT_COUNT] = {
    [EFFECTOR_EVENT_LIFTOFF]       = "LIFTOFF",
    [EFFECTOR_EVENT_BURNOUT_1]     = "BURNOUT_1",
    [EFFECTOR_EVENT_IGNITION_2]    = "IGNITION_2",
    [EFFECTOR_EVENT_BURNOUT_2]     = "BURNOUT_2",
    [EFFECTOR_EVENT_APOGEE]        = "APOGEE",
    [EFFECTOR_EVENT_DROGUE_DEPLOY] = "DROGUE_DEPLOY",
    [EFFECTOR_EVENT_MAIN_DEPLOY]   = "MAIN_DEPLOY",
    [EFFECTOR_EVENT_LANDING]       = "LANDING",
    [EFFECTOR_EVENT_CANSAT_BATCH_1] = "CANSAT_BATCH_1",
    [EFFECTOR_EVENT_CANSAT_BATCH_2] = "CANSAT_BATCH_2",
    [EFFECTOR_EVENT_CANSAT_BATCH_3] = "CANSAT_BATCH_3",
    [EFFECTOR_EVENT_CANSAT_BATCH_4] = "CANSAT_BATCH_4",
};


//----- Private helpers ----------

static uint32_t Effector_nowMs(void){
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static bool Effector_idValid(effector_id_t id){
    return ((unsigned)id < (unsigned)EFFECTOR_COUNT);
}

static bool Effector_eventValid(effector_event_t ev){
    return ((unsigned)ev < (unsigned)EFFECTOR_EVENT_COUNT);
}

/* 0-based channel index within the effector's type. */
static uint8_t Effector_channel(effector_id_t id){
    switch(Effector_getType(id)){
    case EFFECTOR_TYPE_IGNITER:    return (uint8_t)(id - EFFECTOR_IGN_1);
    case EFFECTOR_TYPE_SERVO_PWM:  return (uint8_t)(id - EFFECTOR_SERVO_1);
    default:                       return (uint8_t)(id - EFFECTOR_SBUS_1);
    }
}

static bool Effector_isServo(effector_type_t type){
    return (type == EFFECTOR_TYPE_SERVO_PWM) || (type == EFFECTOR_TYPE_SERVO_SBUS);
}

static void Effector_defaultCfg(effector_type_t type, effector_cfg_t * cfg){
    if(type == EFFECTOR_TYPE_IGNITER){
        cfg->active_value       = 1;
        cfg->inactive_value     = 0;
        cfg->ignore_arm         = false;
        cfg->activation_time_ms = EFFECTOR_IGN_DEFAULT_PULSE_MS;
    } else {
        cfg->active_value       = 100;
        cfg->inactive_value     = 0;
        cfg->ignore_arm         = false;
        cfg->activation_time_ms = EFFECTOR_ACTIVATION_INFINITE;
    }
}

static bool Effector_valueValid(int value){
    return (value >= -100) && (value <= 100);
}

static esp_err_t Effector_checkCfg(effector_id_t id, const effector_cfg_t * cfg){
    ESP_RETURN_ON_FALSE(cfg != NULL, ESP_ERR_INVALID_ARG, TAG, "cfg is NULL");
    ESP_RETURN_ON_FALSE(Effector_valueValid(cfg->active_value) && Effector_valueValid(cfg->inactive_value),
                        ESP_ERR_INVALID_ARG, TAG, "%s values out of range", Effector_name(id));

    if(cfg->activation_time_ms != EFFECTOR_ACTIVATION_INFINITE){
        ESP_RETURN_ON_FALSE(cfg->activation_time_ms >= EFFECTOR_ACTIVATION_MIN_MS &&
                            cfg->activation_time_ms <= EFFECTOR_ACTIVATION_MAX_MS,
                            ESP_ERR_INVALID_ARG, TAG,
                            "%s activation_time_ms %u out of range [%u, %u]",
                            Effector_name(id), (unsigned)cfg->activation_time_ms,
                            (unsigned)EFFECTOR_ACTIVATION_MIN_MS, (unsigned)EFFECTOR_ACTIVATION_MAX_MS);

        ESP_RETURN_ON_FALSE((cfg->activation_time_ms % EFFECTOR_ACTIVATION_RESOLUTION_MS) == 0,
                            ESP_ERR_INVALID_ARG, TAG,
                            "%s activation_time_ms %u not a multiple of %u ms",
                            Effector_name(id), (unsigned)cfg->activation_time_ms,
                            (unsigned)EFFECTOR_ACTIVATION_RESOLUTION_MS);
    }
    return ESP_OK;
}

static esp_err_t Effector_checkArm(effector_id_t id, effector_type_t type, bool ignore_arm){
    if(ignore_arm){
        return ESP_OK;
    }

    if(type == EFFECTOR_TYPE_IGNITER && arm_igniters == EFFECTOR_DISARMED){
        ESP_LOGE(TAG, "%s blocked - igniters disarmed", Effector_name(id));
        return ESP_ERR_INVALID_STATE;
    }

    if(Effector_isServo(type) && arm_servos == EFFECTOR_DISARMED){
        ESP_LOGE(TAG, "%s blocked - servos disarmed", Effector_name(id));
        return ESP_ERR_INVALID_STATE;
    }

    return ESP_OK;
}

static esp_err_t Effector_dispatch(effector_id_t id, int8_t value){
    uint8_t ch = Effector_channel(id);

    switch(Effector_getType(id)){
    case EFFECTOR_TYPE_IGNITER:
        return IGN_set(ch, value > 0 ? 1 : 0);

    case EFFECTOR_TYPE_SERVO_PWM:
        return Servo_driveSinglePWM((uint8_t)(ch + 1), value);   // Servo_driver is 1-based

    case EFFECTOR_TYPE_SERVO_SBUS:
        return SBUS_setChannel(ch, value);

    default:
        return ESP_ERR_INVALID_ARG;
    }
}

/* Common path of Effector_set / activate / deactivate.
 * activate == true starts a timed activation window, false leaves the effector IDLE. */
static esp_err_t Effector_command(effector_id_t id, bool activate, bool use_cfg_value, int8_t value){
    ESP_RETURN_ON_FALSE(Effector_idValid(id), ESP_ERR_INVALID_ARG, TAG, "id %d out of range", (int)id);

    Effector_t * entry = &effector_registry[id];

    EFFECTOR_LOCK();
    bool            available  = entry->available;
    bool            ignore_arm = entry->cfg.ignore_arm;
    uint32_t        act_time   = entry->cfg.activation_time_ms;
    effector_type_t type       = entry->type;
    if(use_cfg_value){
        value = activate ? entry->cfg.active_value : entry->cfg.inactive_value;
    }
    EFFECTOR_UNLOCK();

    ESP_RETURN_ON_FALSE(available, ESP_ERR_NOT_SUPPORTED, TAG, "%s not available on this board", Effector_name(id));
    ESP_RETURN_ON_ERROR(Effector_checkArm(id, type, ignore_arm), TAG, "%s arm check failed", Effector_name(id));
    ESP_RETURN_ON_ERROR(Effector_dispatch(id, value), TAG, "%s dispatch failed", Effector_name(id));

    uint32_t time_now = Effector_nowMs();

    EFFECTOR_LOCK();
    entry->current_value = value;
    if(activate){
        entry->state = EFFECTOR_STATE_ACTIVE;
        if(act_time != EFFECTOR_ACTIVATION_INFINITE){
            entry->deadline_ms = time_now + act_time;
        }
    } else {
        /* A direct set or a deactivate is not a timed activation: make sure
         * Effector_srv() does not later act on a stale deadline. */
        entry->state = EFFECTOR_STATE_IDLE;
    }
    EFFECTOR_UNLOCK();

    return ESP_OK;
}

static const char * Effector_actName(effector_act_t act){
    switch(act){
    case EFFECTOR_ACT_ACTIVATE:   return "activate";
    case EFFECTOR_ACT_DEACTIVATE: return "deactivate";
    case EFFECTOR_ACT_SET:        return "set";
    default:                      return "?";
    }
}

static esp_err_t Effector_runAction(effector_event_t ev, const effector_action_t * action){
    esp_err_t err;

    switch(action->act){
    case EFFECTOR_ACT_ACTIVATE:   err = Effector_activate(action->id);                break;
    case EFFECTOR_ACT_DEACTIVATE: err = Effector_deactivate(action->id);              break;
    case EFFECTOR_ACT_SET:        err = Effector_set(action->id, action->value);      break;
    default:                      err = ESP_ERR_INVALID_ARG;                          break;
    }

    if(err != ESP_OK){
        ESP_LOGE(TAG, "Event %s: %s %s failed: %s", Effector_eventName(ev),
                 Effector_actName(action->act), Effector_name(action->id), esp_err_to_name(err));
    }
    return err;
}

static esp_err_t Effector_checkAction(effector_event_t ev, const effector_action_t * a){
    ESP_RETURN_ON_FALSE(Effector_idValid(a->id), ESP_ERR_INVALID_ARG, TAG,
                        "%s: effector id %d out of range", Effector_eventName(ev), (int)a->id);
    ESP_RETURN_ON_FALSE((a->act == EFFECTOR_ACT_ACTIVATE) || (a->act == EFFECTOR_ACT_DEACTIVATE) ||
                        (a->act == EFFECTOR_ACT_SET),
                        ESP_ERR_INVALID_ARG, TAG, "%s: unknown action %d", Effector_eventName(ev), (int)a->act);
    ESP_RETURN_ON_FALSE((a->act != EFFECTOR_ACT_SET) || Effector_valueValid(a->value),
                        ESP_ERR_INVALID_ARG, TAG, "%s: value %d out of range", Effector_eventName(ev), (int)a->value);
    ESP_RETURN_ON_FALSE((a->delay_ms <= EFFECTOR_DELAY_MAX_MS) && ((a->delay_ms % EFFECTOR_DELAY_RESOLUTION_MS) == 0),
                        ESP_ERR_INVALID_ARG, TAG, "%s: delay %u ms invalid (0..%u, %u ms steps)",
                        Effector_eventName(ev), (unsigned)a->delay_ms,
                        (unsigned)EFFECTOR_DELAY_MAX_MS, (unsigned)EFFECTOR_DELAY_RESOLUTION_MS);
    ESP_RETURN_ON_FALSE(Effector_isAvailable(a->id), ESP_ERR_NOT_SUPPORTED, TAG,
                        "%s: %s not available on this board", Effector_eventName(ev), Effector_name(a->id));
    return ESP_OK;
}


//----- Public API: effectors ----------

esp_err_t Effector_init(){
    EFFECTOR_LOCK();
    for(int i = 0; i < EFFECTOR_COUNT; i++){
        effector_id_t id    = (effector_id_t)i;
        Effector_t *  entry = &effector_registry[i];

        memset(entry, 0, sizeof(*entry));
        entry->type      = Effector_getType(id);
        entry->available = Effector_isAvailable(id);
        Effector_defaultCfg(entry->type, &entry->cfg);
        entry->current_value = entry->cfg.inactive_value;
        entry->state         = EFFECTOR_STATE_IDLE;
    }
    arm_igniters = EFFECTOR_DISARMED;
    arm_servos   = EFFECTOR_DISARMED;
    memset(effector_events,  0, sizeof(effector_events));
    memset(effector_pending, 0, sizeof(effector_pending));
    effector_fired_mask = 0;
    EFFECTOR_UNLOCK();

    // Known start state for every output this board has (no arming check: this
    // only ever commands the inactive value). Servo_init() already centres PWM
    // servos, which equals the default inactive value 0.
    for(int i = 0; i < EFFECTOR_COUNT; i++){
        if(!effector_registry[i].available){
            continue;
        }
        esp_err_t err = Effector_dispatch((effector_id_t)i, effector_registry[i].cfg.inactive_value);
        if(err != ESP_OK){
            ESP_LOGW(TAG, "%s: could not set inactive state at init: %s",
                     Effector_name((effector_id_t)i), esp_err_to_name(err));
        }
    }

    // No event actions here: every event-effector binding is made with Effector_bindEvent()

    ESP_LOGI(TAG, "Init: %d igniter(s), %d PWM servo(s), S.BUS %s",
             effector_board_ign_num, effector_board_servo_num, effector_board_sbus ? "yes" : "no");
    return ESP_OK;
}

effector_type_t Effector_getType(effector_id_t id){
    if((unsigned)id < (unsigned)EFFECTOR_SERVO_1){
        return EFFECTOR_TYPE_IGNITER;
    }
    if((unsigned)id < (unsigned)EFFECTOR_SBUS_1){
        return EFFECTOR_TYPE_SERVO_PWM;
    }
    return EFFECTOR_TYPE_SERVO_SBUS;
}

bool Effector_isAvailable(effector_id_t id){
    if(!Effector_idValid(id)){
        return false;
    }

    int ch = Effector_channel(id);

    switch(Effector_getType(id)){
    case EFFECTOR_TYPE_IGNITER:    return ch < effector_board_ign_num;
    case EFFECTOR_TYPE_SERVO_PWM:  return ch < effector_board_servo_num;
    case EFFECTOR_TYPE_SERVO_SBUS: return effector_board_sbus != 0;
    default:                       return false;
    }
}

const char * Effector_name(effector_id_t id){
    return Effector_idValid(id) ? effector_names[id] : "?";
}

esp_err_t Effector_configure(effector_id_t id, const effector_cfg_t * cfg){
    ESP_RETURN_ON_FALSE(Effector_idValid(id), ESP_ERR_INVALID_ARG, TAG, "id %d out of range", (int)id);
    ESP_RETURN_ON_ERROR(Effector_checkCfg(id, cfg), TAG, "%s: invalid configuration", Effector_name(id));
    ESP_RETURN_ON_FALSE(Effector_isAvailable(id), ESP_ERR_NOT_SUPPORTED, TAG,
                        "%s not available on this board", Effector_name(id));

    EFFECTOR_LOCK();
    effector_registry[id].cfg = *cfg;
    EFFECTOR_UNLOCK();
    return ESP_OK;
}

esp_err_t Effector_getConfig(effector_id_t id, effector_cfg_t * cfg){
    ESP_RETURN_ON_FALSE(Effector_idValid(id) && (cfg != NULL), ESP_ERR_INVALID_ARG, TAG, "invalid argument");

    EFFECTOR_LOCK();
    *cfg = effector_registry[id].cfg;
    EFFECTOR_UNLOCK();
    return ESP_OK;
}

void Effector_armIgniters(){
    arm_igniters = EFFECTOR_ARMED;
    ESP_LOGI(TAG, "Igniters armed");
}

void Effector_disarmIgniters(){
    arm_igniters = EFFECTOR_DISARMED;
    Effector_eventCancelPending();
    ESP_LOGI(TAG, "Igniters disarmed");
}

void Effector_armServos(){
    arm_servos = EFFECTOR_ARMED;
    ESP_LOGI(TAG, "Servos armed");
}

void Effector_disarmServos(){
    arm_servos = EFFECTOR_DISARMED;
    Effector_eventCancelPending();
    ESP_LOGI(TAG, "Servos disarmed");
}

esp_err_t Effector_set(effector_id_t id, int8_t value){
    ESP_RETURN_ON_FALSE(Effector_valueValid(value), ESP_ERR_INVALID_ARG, TAG, "value %d out of range", (int)value);
    return Effector_command(id, false, false, value);
}

esp_err_t Effector_activate(effector_id_t id){
    return Effector_command(id, true, true, 0);
}

esp_err_t Effector_deactivate(effector_id_t id){
    return Effector_command(id, false, true, 0);
}

void Effector_srv(void){
    uint32_t time_now = Effector_nowMs();

    // 1. Delayed event actions that are due. Collected under the lock, run outside it.
    uint32_t due_count = 0;
    EFFECTOR_LOCK();
    for(int ev = 0; ev < EFFECTOR_EVENT_COUNT; ev++){
        for(int i = 0; i < effector_events[ev].count; i++){
            effector_pending_t * p = &effector_pending[ev][i];
            /* Wraparound-safe "has the due time passed" check (delays are <= 60 s). */
            if(p->pending && ((int32_t)(time_now - p->due_ms) >= 0)){
                p->pending = false;
                srv_due_actions[due_count] = effector_events[ev].actions[i];
                srv_due_events [due_count] = (effector_event_t)ev;
                due_count++;
            }
        }
    }
    EFFECTOR_UNLOCK();

    for(uint32_t k = 0; k < due_count; k++){
        Effector_runAction(srv_due_events[k], &srv_due_actions[k]);
    }

    // 2. Timed activations that have expired
    for(int i = 0; i < EFFECTOR_COUNT; i++){
        Effector_t * entry = &effector_registry[i];

        EFFECTOR_LOCK();
        bool expired = entry->available
                    && (entry->state == EFFECTOR_STATE_ACTIVE)
                    && (entry->cfg.activation_time_ms != EFFECTOR_ACTIVATION_INFINITE)
                    && ((int32_t)(time_now - entry->deadline_ms) >= 0);
        EFFECTOR_UNLOCK();

        if(expired){
            esp_err_t err = Effector_deactivate((effector_id_t)i);
            if(err != ESP_OK){
                ESP_LOGE(TAG, "%s auto-deactivate failed: %s", Effector_name((effector_id_t)i), esp_err_to_name(err));
                /* Leave state as ACTIVE; Effector_srv() will retry on the next call. */
            }
        }
    }
}

const Effector_t * Effector_getData(effector_id_t id){
    if(!Effector_idValid(id) || !effector_registry[id].available){
        return NULL;
    }
    return &effector_registry[id];
}


//----- Public API: events ----------

esp_err_t Effector_bindEvent(effector_event_t ev, effector_id_t id, uint16_t delay_ms,
                             effector_act_t act, int8_t value){
    ESP_RETURN_ON_FALSE(Effector_eventValid(ev), ESP_ERR_INVALID_ARG, TAG, "event %d out of range", (int)ev);

    const effector_action_t action = {
        .id       = id,
        .act      = act,
        .value    = (act == EFFECTOR_ACT_SET) ? value : 0,
        .delay_ms = delay_ms,
    };
    ESP_RETURN_ON_ERROR(Effector_checkAction(ev, &action), TAG, "%s: binding rejected", Effector_eventName(ev));

    bool full;
    EFFECTOR_LOCK();
    effector_event_cfg_t * cfg = &effector_events[ev];
    full = (cfg->count >= EFFECTOR_EVENT_MAX_ACTIONS);
    if(!full){
        cfg->actions[cfg->count] = action;
        effector_pending[ev][cfg->count].pending = false;
        cfg->count++;
    }
    EFFECTOR_UNLOCK();

    ESP_RETURN_ON_FALSE(!full, ESP_ERR_NO_MEM, TAG, "%s: already %u actions bound",
                        Effector_eventName(ev), (unsigned)EFFECTOR_EVENT_MAX_ACTIONS);

    ESP_LOGI(TAG, "%s -> %s %s, delay %u ms", Effector_eventName(ev), Effector_actName(act),
             Effector_name(id), (unsigned)delay_ms);
    return ESP_OK;
}

esp_err_t Effector_eventClear(effector_event_t ev){
    ESP_RETURN_ON_FALSE(Effector_eventValid(ev), ESP_ERR_INVALID_ARG, TAG, "event %d out of range", (int)ev);

    EFFECTOR_LOCK();
    memset(&effector_events[ev], 0, sizeof(effector_events[ev]));
    memset(effector_pending[ev], 0, sizeof(effector_pending[ev]));
    EFFECTOR_UNLOCK();
    return ESP_OK;
}

esp_err_t Effector_eventGetConfig(effector_event_t ev, effector_event_cfg_t * cfg){
    ESP_RETURN_ON_FALSE(Effector_eventValid(ev) && (cfg != NULL), ESP_ERR_INVALID_ARG, TAG, "invalid argument");

    EFFECTOR_LOCK();
    *cfg = effector_events[ev];
    EFFECTOR_UNLOCK();
    return ESP_OK;
}

esp_err_t Effector_eventTrigger(effector_event_t ev){
    ESP_RETURN_ON_FALSE(Effector_eventValid(ev), ESP_ERR_INVALID_ARG, TAG, "event %d out of range", (int)ev);

    effector_action_t now_actions[EFFECTOR_EVENT_MAX_ACTIONS];
    uint8_t           now_count     = 0;
    uint8_t           delayed_count = 0;
    uint32_t          time_now      = Effector_nowMs();

    EFFECTOR_LOCK();
    effector_fired_mask |= (uint16_t)(1U << ev);
    for(uint8_t i = 0; i < effector_events[ev].count; i++){
        const effector_action_t * a = &effector_events[ev].actions[i];
        if(a->delay_ms == 0){
            now_actions[now_count++] = *a;
        } else if(!effector_pending[ev][i].pending){
            // Not already waiting: schedule. A waiting action keeps its due time.
            effector_pending[ev][i].pending = true;
            effector_pending[ev][i].due_ms  = time_now + a->delay_ms;
            delayed_count++;
        }
    }
    EFFECTOR_UNLOCK();

    // Run immediate actions first, log afterwards: keep the trigger-to-output delay minimal
    esp_err_t ret = ESP_OK;
    for(uint8_t k = 0; k < now_count; k++){
        if(Effector_runAction(ev, &now_actions[k]) != ESP_OK){
            ret = ESP_FAIL;
        }
    }

    ESP_LOGI(TAG, "Event %s: %u action(s) run, %u scheduled",
             Effector_eventName(ev), (unsigned)now_count, (unsigned)delayed_count);
    return ret;
}

esp_err_t Effector_eventReset(effector_event_t ev){
    ESP_RETURN_ON_FALSE(Effector_eventValid(ev), ESP_ERR_INVALID_ARG, TAG, "event %d out of range", (int)ev);

    effector_action_t actions[EFFECTOR_EVENT_MAX_ACTIONS];
    uint8_t           count;

    EFFECTOR_LOCK();
    count = effector_events[ev].count;
    memcpy(actions, effector_events[ev].actions, sizeof(actions));
    memset(effector_pending[ev], 0, sizeof(effector_pending[ev]));
    EFFECTOR_UNLOCK();

    esp_err_t ret = ESP_OK;
    for(uint8_t i = 0; i < count; i++){
        const effector_action_t deactivate = { .id = actions[i].id, .act = EFFECTOR_ACT_DEACTIVATE };
        if(Effector_runAction(ev, &deactivate) != ESP_OK){
            ret = ESP_FAIL;
        }
    }

    ESP_LOGI(TAG, "Event %s reset: %u effector(s) deactivated", Effector_eventName(ev), (unsigned)count);
    return ret;
}

void Effector_eventCancelPending(void){
    EFFECTOR_LOCK();
    memset(effector_pending, 0, sizeof(effector_pending));
    EFFECTOR_UNLOCK();
}

uint8_t Effector_eventPendingCount(void){
    uint8_t n = 0;
    EFFECTOR_LOCK();
    for(int ev = 0; ev < EFFECTOR_EVENT_COUNT; ev++){
        for(unsigned i = 0; i < EFFECTOR_EVENT_MAX_ACTIONS; i++){
            if(effector_pending[ev][i].pending){
                n++;
            }
        }
    }
    EFFECTOR_UNLOCK();
    return n;
}

uint16_t Effector_eventFiredMask(void){
    EFFECTOR_LOCK();
    uint16_t mask = effector_fired_mask;
    EFFECTOR_UNLOCK();
    return mask;
}

const char * Effector_eventName(effector_event_t ev){
    return Effector_eventValid(ev) ? effector_event_names[ev] : "?";
}
