#pragma once

#include <stdbool.h>
#include "esp_err.h"
#include "AHRS_driver.h"
#include "Packet_custom_cansat.h"

#define CANSAT_BATCH_COUNT 4   /*!< Number of batches released by the automatic sequence. */
/* Batch n is released by triggering EFFECTOR_EVENT_CANSAT_BATCH_n (Effector_driver).
 * Which outputs that drives is bound in main.c with Effector_bindEvent(). */

/**
 * @brief Enum representing the cansat deployment states.
 */
typedef enum {
    CANSAT_IDLE,            /*!< Inactive, waiting to be armed. */
    CANSAT_ARMED,           /*!< Armed, monitoring time-to-apogee estimate. */
    CANSAT_DEPLOY_BATCH1,   /*!< Batch 1 deployed at the computed time-to-apogee. */
    CANSAT_DEPLOY_BATCH2,   /*!< Batch 2 deployed one inter-batch delay after batch 1. */
    CANSAT_DEPLOY_BATCH3,   /*!< Batch 3 deployed one inter-batch delay after batch 2. */
    CANSAT_DEPLOY_BATCH4,   /*!< Batch 4 deployed one inter-batch delay after batch 3 (last batch). */
    CANSAT_DEPLOYED,        /*!< All batches deployed, apogee passed. */
    CANSAT_MANUAL,          /*!< Manual override — batches controlled individually via forceOpen/forceClose. */
} cansat_state_t;

/**
 * @brief Data structure representing the cansat deployment state.
 */
typedef struct {
    cansat_state_t state;            /*!< Current deployment state. */
    uint8_t        state_ready;      /*!< Flag: entry actions for current state have run. */
    uint8_t        batches_deployed; /*!< Number of batches deployed by the automatic sequence (0–CANSAT_BATCH_COUNT). */
    uint8_t        batch_open[CANSAT_BATCH_COUNT]; /*!< Per-batch open state: 1 = open, 0 = closed. Index 0 = batch 1. */
} Cansat_t;

/**
 * @brief Initializes the Cansat deployment module.
 * @param[in] ahrs Pointer to the AHRS data structure.
 * @return ESP_OK on success, ESP_FAIL if ahrs is NULL.
 */
esp_err_t Cansat_init(AHRS_t * ahrs);

/**
 * @brief Runs one step of the deployment state machine. Call at main loop rate.
 *        If freefall_detected is true while the sequence is armed or still running,
 *        every batch not yet open is released at once and the state goes to DEPLOYED.
 *        This makes sure all cansats are commanded out before the drogue, which FSD
 *        fires on the main loop iteration after it enters FLIGHTSTATE_FREEFALL.
 * @param[in] time_ms Current system time in milliseconds.
 * @param[in] freefall_detected true when FSD_getState() >= FLIGHTSTATE_FREEFALL.
 * @return ESP_OK on success, ESP_FAIL if Cansat_init() has not been called.
 */
esp_err_t Cansat_fsd(uint64_t time_ms, bool freefall_detected);

/**
 * @brief Enters CANSAT_ARMED. Does not change effector positions or batch open state.
 */
void Cansat_arm();

/**
 * @brief Keeps the deployment state machine armed together with the flight computer.
 *        Call every main loop iteration, from the same task as Cansat_fsd().
 *        IDLE -> ARMED when the flight computer is armed (manually or automatically),
 *        ARMED -> IDLE when it is disarmed. A running sequence, DEPLOYED and MANUAL are not changed.
 * @param[in] fsd_armed true when FSD_checkArmed() == ARMED.
 */
void Cansat_updateArm(bool fsd_armed);

/**
 * @brief Disarms the deployment state machine (returns to IDLE, resets all batch states).
 */
void Cansat_disarm();

/**
 * @brief Transitions to CANSAT_MANUAL state, allowing individual batch control.
 */
void Cansat_enterManual();

/**
 * @brief Exits CANSAT_MANUAL state and returns to CANSAT_IDLE.
 */
void Cansat_exitManual();

/**
 * @brief Opens (deploys) the specified batch by triggering its event.
 *        Only executes when in CANSAT_MANUAL state.
 *        Ignored when batch is outside 1–CANSAT_BATCH_COUNT.
 * @param[in] batch Batch number to open (1–CANSAT_BATCH_COUNT).
 */
void Cansat_forceOpen(uint8_t batch);

/**
 * @brief Closes the specified batch: Effector_eventReset() of its event (deactivates the
 *        outputs bound to it). Only executes when in CANSAT_MANUAL state.
 *        Ignored when batch is outside 1–CANSAT_BATCH_COUNT.
 * @param[in] batch Batch number to close (1–CANSAT_BATCH_COUNT).
 */
void Cansat_forceClose(uint8_t batch);

/**
 * @brief Returns a pointer to the current cansat deployment data.
 * @return Pointer to the internal Cansat_t structure.
 */
Cansat_t * Cansat_getData();

/**
 * @brief Validates and dispatches an incoming cansat command packet.
 *        Checks CRC16, cmd/cmd_inv integrity, and illegal effector bit patterns
 *        before dispatching the command.
 * @param[in] pkt Pointer to the received cansat payload.
 * @return ESP_OK on success, ESP_ERR_INVALID_CRC on checksum mismatch,
 *         ESP_ERR_INVALID_ARG on integrity or effector validation failure,
 *         ESP_ERR_NOT_SUPPORTED for unrecognised command codes.
 */
esp_err_t Cansat_parsePacket(const kppacket_payload_cansat_t *pkt);
