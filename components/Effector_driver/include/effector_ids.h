#pragma once

/**
 * @brief Physical effector identifiers.
 *
 * Every ID is one hardware output; its type and channel follow from the ID:
 *   EFFECTOR_IGN_n   -> IGN_set(n-1)                 (igniter, 1..IGN_NUM available)
 *   EFFECTOR_SERVO_n -> Servo_driveSinglePWM(n)      (PWM servo, 1..BOARD_SERVO_PWM_NUM available)
 *   EFFECTOR_SBUS_n  -> SBUS_setChannel(n-1)         (S.BUS channel, boards with UART_EXT_*)
 *
 * The enum is the same on every board; IDs a board does not have are reported
 * by Effector_isAvailable() and rejected by the effector API.
 * What an output is used for (drogue, main, cansat...) is configured with
 * flight events (Effector_bindEvent() in main.c), not by the ID.
 */
typedef enum {
    EFFECTOR_IGN_1 = 0,
    EFFECTOR_IGN_2,
    EFFECTOR_IGN_3,
    EFFECTOR_IGN_4,

    EFFECTOR_SERVO_1,
    EFFECTOR_SERVO_2,
    EFFECTOR_SERVO_3,
    EFFECTOR_SERVO_4,

    EFFECTOR_SBUS_1,
    EFFECTOR_SBUS_2,
    EFFECTOR_SBUS_3,
    EFFECTOR_SBUS_4,
    EFFECTOR_SBUS_5,
    EFFECTOR_SBUS_6,
    EFFECTOR_SBUS_7,
    EFFECTOR_SBUS_8,

    EFFECTOR_COUNT          /*!< Number of effector IDs (not an effector). */
} effector_id_t;

#define EFFECTOR_IGN_COUNT    4
#define EFFECTOR_SERVO_COUNT  4
#define EFFECTOR_SBUS_COUNT   8
