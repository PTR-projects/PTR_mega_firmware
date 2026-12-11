#pragma once
/* Host test stub of BOARD_cfg.h.
 * Default: a PTR-mega-like board (4 igniters, 4 PWM servos, S.BUS).
 * A test suite can define, before including any project source:
 *   IGN_NUM n               number of igniters
 *   TEST_BOARD_NO_SERVO     no PWM servos
 *   TEST_BOARD_NO_SBUS      no extension UART / S.BUS */
#define CONFIG_KPPTR_MASTERKEY 2137

#ifndef IGN_NUM
#define IGN_NUM 4
#endif

#if !defined(TEST_BOARD_NO_SERVO) && !defined(BOARD_SERVO_PWM_NUM)
#define BOARD_SERVO_PWM_NUM 4
#endif

#if !defined(TEST_BOARD_NO_SBUS)
#define UART_EXT_UART 1
#define UART_EXT_OUT  13
#define UART_EXT_IN   14
#endif
