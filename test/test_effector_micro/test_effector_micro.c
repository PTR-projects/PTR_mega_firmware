/*
 * Host tests for Effector_driver on a PTR-micro-like board:
 * 2 igniters, no PWM servos, no S.BUS.
 *
 * Run: pio test -e native
 */
#define IGN_NUM 2
#define TEST_BOARD_NO_SERVO
#define TEST_BOARD_NO_SBUS

#include <unity.h>

#include "effector_test_stubs.h"
#include "Effector_driver.c"

void setUp(void){
    test_set_time_ms(1000);
    TEST_ASSERT_EQUAL(ESP_OK, Effector_init());
    test_reset_calls();
}

void tearDown(void){
}

static void test_availability(void){
    TEST_ASSERT_TRUE (Effector_isAvailable(EFFECTOR_IGN_1));
    TEST_ASSERT_TRUE (Effector_isAvailable(EFFECTOR_IGN_2));
    TEST_ASSERT_FALSE(Effector_isAvailable(EFFECTOR_IGN_3));
    TEST_ASSERT_FALSE(Effector_isAvailable(EFFECTOR_IGN_4));
    for(int id = EFFECTOR_SERVO_1; id < EFFECTOR_COUNT; id++){
        TEST_ASSERT_FALSE(Effector_isAvailable((effector_id_t)id));
        TEST_ASSERT_NULL(Effector_getData((effector_id_t)id));
    }
}

static void test_init_only_touches_existing_outputs(void){
    test_reset_calls();
    TEST_ASSERT_EQUAL(ESP_OK, Effector_init());     // must not fail on a smaller board
    TEST_ASSERT_EQUAL(2, test_call_count);
    TEST_ASSERT_EQUAL(1, test_count_calls(CALL_IGN, 0, 0));
    TEST_ASSERT_EQUAL(1, test_count_calls(CALL_IGN, 1, 0));
}

static void test_missing_outputs_are_rejected(void){
    Effector_armIgniters();
    Effector_armServos();
    TEST_ASSERT_EQUAL(ESP_ERR_NOT_SUPPORTED, Effector_set(EFFECTOR_IGN_3, 1));
    TEST_ASSERT_EQUAL(ESP_ERR_NOT_SUPPORTED, Effector_activate(EFFECTOR_SERVO_1));
    TEST_ASSERT_EQUAL(ESP_ERR_NOT_SUPPORTED, Effector_activate(EFFECTOR_SBUS_2));
    TEST_ASSERT_EQUAL(0, test_call_count);

    effector_cfg_t cfg = { .active_value = 100, .inactive_value = 0, .ignore_arm = true,
                           .activation_time_ms = EFFECTOR_ACTIVATION_INFINITE };
    TEST_ASSERT_EQUAL(ESP_ERR_NOT_SUPPORTED, Effector_configure(EFFECTOR_SBUS_2, &cfg));

    TEST_ASSERT_EQUAL(ESP_ERR_NOT_SUPPORTED, Effector_bindEvent(EFFECTOR_EVENT_APOGEE, EFFECTOR_SBUS_1, 0, EFFECTOR_ACT_ACTIVATE, 0));
}

static void test_main_bindings_on_two_igniter_board(void){
    // The bindings main.c makes: IGN3 (second stage) does not exist and is rejected,
    // drogue and main bind normally
    TEST_ASSERT_EQUAL(ESP_ERR_NOT_SUPPORTED, Effector_bindEvent(EFFECTOR_EVENT_IGNITION_2,    EFFECTOR_IGN_3, 0, EFFECTOR_ACT_ACTIVATE, 0));
    TEST_ASSERT_EQUAL(ESP_OK,                Effector_bindEvent(EFFECTOR_EVENT_DROGUE_DEPLOY, EFFECTOR_IGN_1, 0, EFFECTOR_ACT_ACTIVATE, 0));
    TEST_ASSERT_EQUAL(ESP_OK,                Effector_bindEvent(EFFECTOR_EVENT_MAIN_DEPLOY,   EFFECTOR_IGN_2, 0, EFFECTOR_ACT_ACTIVATE, 0));

    effector_event_cfg_t cfg;
    Effector_eventGetConfig(EFFECTOR_EVENT_IGNITION_2, &cfg);
    TEST_ASSERT_EQUAL(0, cfg.count);

    Effector_armIgniters();
    TEST_ASSERT_EQUAL(ESP_OK, Effector_eventTrigger(EFFECTOR_EVENT_IGNITION_2));
    TEST_ASSERT_EQUAL(0, test_call_count);
    TEST_ASSERT_EQUAL(ESP_OK, Effector_eventTrigger(EFFECTOR_EVENT_DROGUE_DEPLOY));
    TEST_ASSERT_EQUAL(1, test_count_calls(CALL_IGN, 0, 1));
}

int main(void){
    UNITY_BEGIN();
    RUN_TEST(test_availability);
    RUN_TEST(test_init_only_touches_existing_outputs);
    RUN_TEST(test_missing_outputs_are_rejected);
    RUN_TEST(test_main_bindings_on_two_igniter_board);
    return UNITY_END();
}
