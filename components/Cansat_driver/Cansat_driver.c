#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include "esp_log.h"
#include "esp_err.h"
#include "esp_system.h"

#include "AHRS_driver.h"
#include "Effector_driver.h"
#include "Storage_driver.h"
#include "BOARD_cfg.h"
#include "Cansat_driver.h"

#define TIME_ELAPSED(start_ms, now_ms, wait_ms)  (start_ms <= (now_ms - wait_ms))

#define CANSAT_BATCH_INTERVAL_S         0.5f   /*!< Wall-clock delay between consecutive batch deployments. [s] */
#define CANSAT_LAST_BATCH_TO_APOGEE_S   1.0f   /*!< Deploy the last batch this long before apogee. [s] */
#define CANSAT_FIRST_BATCH_TIME_S       (CANSAT_LAST_BATCH_TO_APOGEE_S + ((CANSAT_BATCH_COUNT - 1) * CANSAT_BATCH_INTERVAL_S))
#define CANSAT_COUNTDOWN_HYSTERESIS_S   0.5f   /*!< Estimate must exceed the first gate by this much before the countdown can arm. [s] */
#define CANSAT_COUNTDOWN_LATCH_S        (CANSAT_FIRST_BATCH_TIME_S + CANSAT_COUNTDOWN_HYSTERESIS_S)
#define CANSAT_BATCH_INTERVAL_MS        ((uint64_t)(CANSAT_BATCH_INTERVAL_S * 1000.0f))
#define CANSAT_POST_LAST_BATCH_TIMEOUT_MS 3000 /*!< Fallback: transition to DEPLOYED this many ms after the last batch. */

//----- Private function declarations ----------
static void CansatState_IDLE         (uint64_t time_ms, Cansat_t * cs, AHRS_t * ahrs);
static void CansatState_ARMED        (uint64_t time_ms, Cansat_t * cs, AHRS_t * ahrs);
static void CansatState_DEPLOY_BATCH (uint64_t time_ms, Cansat_t * cs, AHRS_t * ahrs, uint8_t batch);
static void CansatState_DEPLOYED     (uint64_t time_ms, Cansat_t * cs, AHRS_t * ahrs);
static void CansatState_MANUAL       (uint64_t time_ms, Cansat_t * cs, AHRS_t * ahrs);

static void Cansat_deployBatch(uint8_t batch);
static void Cansat_releaseRemaining(void);
static void Cansat_closeBatch (uint8_t batch);
static effector_event_t Cansat_batchEvent(uint8_t batch);

// Deploy states must be contiguous, one per batch, so state <-> batch number maps by offset.
_Static_assert(CANSAT_DEPLOY_BATCH1 + CANSAT_BATCH_COUNT - 1 == CANSAT_DEPLOY_BATCH4,
               "One CANSAT_DEPLOY_BATCHn state per batch is required");
_Static_assert(CANSAT_DEPLOY_BATCH4 + 1 == CANSAT_DEPLOYED,
               "CANSAT_DEPLOYED must follow the last deploy state");

//----- Private variables ----------
static const char *TAG = "Cansat";

// One contiguous event per batch: batch n -> EFFECTOR_EVENT_CANSAT_BATCH_1 + n - 1
_Static_assert(EFFECTOR_EVENT_CANSAT_BATCH_1 + CANSAT_BATCH_COUNT - 1 == EFFECTOR_EVENT_CANSAT_BATCH_4,
               "One EFFECTOR_EVENT_CANSAT_BATCH_n event per batch is required");

static Cansat_t  cansat_d;
static AHRS_t  * AHRS_ptr;
static uint64_t  stateChangeTime = 0;
static bool      countdown_latched = false;


//----- Public API ----------

esp_err_t Cansat_init(AHRS_t * ahrs){
    if(ahrs == NULL){
        return ESP_FAIL;
    }

    AHRS_ptr = ahrs;

    cansat_d.state            = CANSAT_IDLE;
    cansat_d.state_ready      = false;
    cansat_d.batches_deployed = 0;
    memset(cansat_d.batch_open, 0, sizeof(cansat_d.batch_open));

    return ESP_OK;
}

Cansat_t * Cansat_getData(){
    return &cansat_d;
}

void Cansat_arm(){
    cansat_d.state       = CANSAT_ARMED;
    cansat_d.state_ready = false;
    ESP_LOGI(TAG, "Armed");
}

void Cansat_updateArm(bool fsd_armed){
    if(fsd_armed && (cansat_d.state == CANSAT_IDLE)){
        Cansat_arm();
    } else if(!fsd_armed && (cansat_d.state == CANSAT_ARMED)){
        Cansat_disarm();
    }
}

void Cansat_disarm(){
    cansat_d.state            = CANSAT_IDLE;
    cansat_d.state_ready      = false;
    cansat_d.batches_deployed = 0;
    memset(cansat_d.batch_open, 0, sizeof(cansat_d.batch_open));
    ESP_LOGI(TAG, "Disarmed");
}

void Cansat_enterManual(){
    cansat_d.state       = CANSAT_MANUAL;
    cansat_d.state_ready = false;
    ESP_LOGW(TAG, "Entering manual mode");
}

void Cansat_exitManual(){
    cansat_d.state            = CANSAT_IDLE;
    cansat_d.state_ready      = false;
    cansat_d.batches_deployed = 0;
    memset(cansat_d.batch_open, 0, sizeof(cansat_d.batch_open));
    ESP_LOGW(TAG, "Exiting manual mode, returning to IDLE");
}

void Cansat_forceOpen(uint8_t batch){
    if(batch < 1 || batch > CANSAT_BATCH_COUNT){
        ESP_LOGE(TAG, "forceOpen ignored - batch %u out of range", batch);
        return;
    }
    if(cansat_d.state != CANSAT_MANUAL){
        ESP_LOGE(TAG, "forceOpen ignored - not in manual mode");
        return;
    }
    cansat_d.batch_open[batch - 1] = true;
    Cansat_deployBatch(batch);
}

void Cansat_forceClose(uint8_t batch){
    if(batch < 1 || batch > CANSAT_BATCH_COUNT){
        ESP_LOGE(TAG, "forceClose ignored - batch %u out of range", batch);
        return;
    }
    if(cansat_d.state != CANSAT_MANUAL){
        ESP_LOGE(TAG, "forceClose ignored - not in manual mode");
        return;
    }
    cansat_d.batch_open[batch - 1] = false;
    Cansat_closeBatch(batch);
}

esp_err_t Cansat_fsd(uint64_t time_ms, bool freefall_detected){
    if(AHRS_ptr == NULL){
        ESP_LOGE(TAG, "Cansat_fsd called before init");
        return ESP_FAIL;
    }

    Cansat_t * cs   = &cansat_d;
    AHRS_t   * ahrs = AHRS_ptr;

    // Free fall detected: FSD fires the drogue on the next iteration.
    // Release whatever is left now so no cansat stays inside behind the parachute.
    // Covers a sequence still running and one armed but never started
    // (e.g. early free-fall detection or a late time-to-apogee estimate).
    // MANUAL, IDLE and DEPLOYED are left alone.
    if(freefall_detected
            && ((cansat_d.state == CANSAT_ARMED)
                || ((cansat_d.state >= CANSAT_DEPLOY_BATCH1) && (cansat_d.state <= CANSAT_DEPLOY_BATCH4)))){
        Cansat_releaseRemaining();
    }

    switch(cansat_d.state){
    case CANSAT_IDLE:
        CansatState_IDLE(time_ms, cs, ahrs);
        break;

    case CANSAT_ARMED:
        CansatState_ARMED(time_ms, cs, ahrs);
        break;

    case CANSAT_DEPLOY_BATCH1:
    case CANSAT_DEPLOY_BATCH2:
    case CANSAT_DEPLOY_BATCH3:
    case CANSAT_DEPLOY_BATCH4:
        CansatState_DEPLOY_BATCH(time_ms, cs, ahrs, (uint8_t)(cansat_d.state - CANSAT_DEPLOY_BATCH1 + 1));
        break;

    case CANSAT_DEPLOYED:
        CansatState_DEPLOYED(time_ms, cs, ahrs);
        break;

    case CANSAT_MANUAL:
        CansatState_MANUAL(time_ms, cs, ahrs);
        break;

    default:
        ESP_LOGE(TAG, "Unknown state! Disarming.");
        Cansat_disarm();
        break;
    }

    return ESP_OK;
}


//----- State handlers ----------

static void CansatState_IDLE(uint64_t time_ms, Cansat_t * cs, AHRS_t * ahrs){
    //Executed only once
    if(!(cs->state_ready)){
        cs->state_ready      = true;
        cs->batches_deployed = 0;
        stateChangeTime      = time_ms;
    }

    //Executed every loop
    // (nothing — waiting for Cansat_arm() call)

    //State change conditions: none, arm() transitions externally
}

static void CansatState_ARMED(uint64_t time_ms, Cansat_t * cs, AHRS_t * ahrs){
    //Executed only once
    if(!(cs->state_ready)){
        cs->state_ready   = true;
        stateChangeTime   = time_ms;
        countdown_latched = false;
    }

    //Executed every loop
    // Latch above the deploy gate, so a spike through the gate during boost
    // does not open batch 1. Deploy still happens at the first-batch time.
    if(ahrs->time_to_apogee_est > CANSAT_COUNTDOWN_LATCH_S){
        countdown_latched = true;
    }

    //State change conditions: estimate has fallen back to the first-batch time
    if(countdown_latched && (ahrs->time_to_apogee_est <= CANSAT_FIRST_BATCH_TIME_S)){
        cs->state       = CANSAT_DEPLOY_BATCH1;
        cs->state_ready = false;
    }
}

static void CansatState_DEPLOY_BATCH(uint64_t time_ms, Cansat_t * cs, AHRS_t * ahrs, uint8_t batch){
    //Executed only once
    if(!(cs->state_ready)){
        cs->state_ready           = true;
        stateChangeTime           = time_ms;
        cs->batches_deployed      = batch;
        cs->batch_open[batch - 1] = true;

        Cansat_deployBatch(batch);
    }

    //Executed every loop

    //State change conditions
    if(batch < CANSAT_BATCH_COUNT){
        // Next batch one inter-batch delay later
        if(TIME_ELAPSED(stateChangeTime, time_ms, CANSAT_BATCH_INTERVAL_MS)){
            cs->state       = (cansat_state_t)(CANSAT_DEPLOY_BATCH1 + batch);
            cs->state_ready = false;
        }
    } else {
        // Last batch: apogee passed (ascent_rate went non-positive)
        // or fallback timeout in case ascent_rate estimate is noisy
        if((ahrs->ascent_rate <= 0.0f) || TIME_ELAPSED(stateChangeTime, time_ms, CANSAT_POST_LAST_BATCH_TIMEOUT_MS)){
            cs->state       = CANSAT_DEPLOYED;
            cs->state_ready = false;
        }
    }
}

static void CansatState_DEPLOYED(uint64_t time_ms, Cansat_t * cs, AHRS_t * ahrs){
    //Executed only once
    if(!(cs->state_ready)){
        cs->state_ready = true;
        stateChangeTime = time_ms;
        ESP_LOGI(TAG, "All %d batches deployed. Apogee passed.", cs->batches_deployed);
    }

    //Executed every loop

    //State change conditions: terminal state, no automatic transitions
}

static void CansatState_MANUAL(uint64_t time_ms, Cansat_t * cs, AHRS_t * ahrs){
    //Executed only once
    if(!(cs->state_ready)){
        cs->state_ready = true;
        stateChangeTime = time_ms;
        ESP_LOGW(TAG, "Manual mode active. Batches: 1=%d 2=%d 3=%d 4=%d",
                 cs->batch_open[0], cs->batch_open[1], cs->batch_open[2], cs->batch_open[3]);
    }

    //Executed every loop
    // (control happens via Cansat_forceOpen / Cansat_forceClose)

    //State change conditions: none, disarm() or arm() transitions externally
}


//----- Packet parser ----------

static uint16_t crc16(const uint8_t *data, uint16_t len) {
    uint16_t crc = 0x0000;
    while(len--) {
        crc ^= (uint16_t)(*data++) << 8;
        for(uint8_t i = 0; i < 8; i++)
            crc = (crc & 0x8000) ? (crc << 1) ^ 0x8005 : (crc << 1);
    }
    return crc;
}

esp_err_t Cansat_parsePacket(const kppacket_payload_cansat_t *pkt) {
    // 1. CRC16 over bytes [0..29]
    if(crc16((const uint8_t *)pkt, 30) != pkt->checksum) {
        ESP_LOGE(TAG, "Packet CRC mismatch");
        return ESP_ERR_INVALID_CRC;
    }

    // 2. cmd integrity: cmd XOR cmd_inv must equal 0xFF
    if((pkt->cmd ^ pkt->cmd_inv) != 0xFF) {
        ESP_LOGE(TAG, "cmd_inv check failed (0x%02X ^ 0x%02X)", pkt->cmd, pkt->cmd_inv);
        return ESP_ERR_INVALID_ARG;
    }

    // 3. Effector state validation: bit pattern 11 is illegal
    if(pkt->cmd == CANSAT_CMD_SET_EFFECTORS) {
        for(uint8_t i = 0; i < 32; i++) {
            if(((pkt->effector_states >> (i * 2)) & 0x03) == 0x03) {
                ESP_LOGE(TAG, "Illegal effector bit pattern at effector %d", i);
                return ESP_ERR_INVALID_ARG;
            }
        }
    }

    // 4. Dispatch
    switch((cansat_cmd_t)pkt->cmd) {
        case CANSAT_CMD_NOP:
            break;
        case CANSAT_CMD_ARM_IGN:
        case CANSAT_CMD_DISARM_IGN:
        case CANSAT_CMD_ARM_SERVO:
        case CANSAT_CMD_DISARM_SERVO:
        case CANSAT_CMD_ARM_FSD:
        case CANSAT_CMD_DISARM_FSD:
        case CANSAT_CMD_SET_EFFECTORS:
            // TODO: dispatch to Effector_driver / FlightStateDetector
            ESP_LOGW(TAG, "CMD 0x%02X not yet implemented", pkt->cmd);
            break;
        case CANSAT_CMD_CANSAT_MANUAL:
            Cansat_enterManual();
            break;
        case CANSAT_CMD_CANSAT_IDLE:
            Cansat_exitManual();
            break;
        case CANSAT_CMD_REBOOT:
            ESP_LOGW(TAG, "Reboot command received");
            esp_restart();
            break;
        case CANSAT_CMD_MEM_ERASE:
            ESP_LOGI(TAG, "Memory erase command received");
            if(Storage_erase(CONFIG_KPPTR_MASTERKEY) != ESP_OK){
                ESP_LOGE(TAG, "Memory erase failed");
                return ESP_FAIL;
            }
            break;
        default:
            ESP_LOGE(TAG, "Unknown CMD 0x%02X", pkt->cmd);
            return ESP_ERR_NOT_SUPPORTED;
    }

    return ESP_OK;
}

//----- Deployment functions ----------

static effector_event_t Cansat_batchEvent(uint8_t batch){
    if(batch < 1 || batch > CANSAT_BATCH_COUNT){
        return EFFECTOR_EVENT_COUNT;   // rejected by Effector_eventTrigger()/eventReset()
    }
    return (effector_event_t)(EFFECTOR_EVENT_CANSAT_BATCH_1 + batch - 1);
}

static void Cansat_deployBatch(uint8_t batch){
    esp_err_t err = Effector_eventTrigger(Cansat_batchEvent(batch));
    if(err != ESP_OK){
        ESP_LOGE(TAG, "Deploy batch %u failed: %s", batch, esp_err_to_name(err));
        return;
    }
    ESP_LOGI(TAG, "Deploying batch %u", batch);
}

static void Cansat_releaseRemaining(void){
    uint8_t remaining = 0;
    for(uint8_t i = 0; i < CANSAT_BATCH_COUNT; i++){
        if(!cansat_d.batch_open[i]){
            remaining++;
        }
    }

    if(remaining > 0){
        ESP_LOGW(TAG, "Free fall detected with %u batch(es) not deployed - releasing them now",
                 remaining);
        for(uint8_t batch = 1; batch <= CANSAT_BATCH_COUNT; batch++){
            if(!cansat_d.batch_open[batch - 1]){
                cansat_d.batch_open[batch - 1] = true;
                Cansat_deployBatch(batch);
            }
        }
    }

    cansat_d.batches_deployed = CANSAT_BATCH_COUNT;
    cansat_d.state            = CANSAT_DEPLOYED;
    cansat_d.state_ready      = false;
}

static void Cansat_closeBatch(uint8_t batch){
    esp_err_t err = Effector_eventReset(Cansat_batchEvent(batch));
    if(err != ESP_OK){
        ESP_LOGE(TAG, "Close batch %u failed: %s", batch, esp_err_to_name(err));
        return;
    }
    ESP_LOGI(TAG, "Closing batch %u", batch);
}
