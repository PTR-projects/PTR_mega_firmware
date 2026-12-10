#pragma once

/**
 * @brief Logical effector identifiers.
 * Edit this file to add or rename effectors for the project.
 * Values are used as direct indices into the registry — keep them
 * zero-based, contiguous, and below EFFECTOR_MAX_COUNT.
 */
typedef enum {
    EFFECTOR_DROGUE     = 0,
    EFFECTOR_MAIN       = 1,
    EFFECTOR_STAGE1_IGN = 2,
    EFFECTOR_STAGE2_IGN = 3,
    EFFECTOR_MOV        = 4,
    EFFECTOR_MFV        = 5,
	EFFECTOR_CANSAT_1   = 6,
    EFFECTOR_CANSAT_2   = 7,
    EFFECTOR_CANSAT_3   = 8,
	EFFECTOR_CANSAT_4   = 9
} effector_id_t;
