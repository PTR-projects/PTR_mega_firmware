/*
 * Host tests for main/effector_config.h on a PTR-micro-like board
 * (2 igniters, no PWM servos, no S.BUS): with board guards the configuration
 * must still apply cleanly and keep both parachute events.
 *
 * Run: pio test -e native
 */
#define IGN_NUM 2
#define TEST_BOARD_NO_SERVO
#define TEST_BOARD_NO_SBUS

#include <unity.h>

#include "effector_test_stubs.h"
#include "Effector_driver.c"
#include "effector_config.h"

void setUp(void){
    test_set_time_ms(1000);
    TEST_ASSERT_EQUAL(ESP_OK, Effector_init());
    test_reset_calls();
}

void tearDown(void){
}

static int igniter_actions(effector_event_t ev){
    effector_event_cfg_t cfg;
    Effector_eventGetConfig(ev, &cfg);
    int n = 0;
    for(int i = 0; i < cfg.count; i++){
        if(Effector_getType(cfg.actions[i].id) == EFFECTOR_TYPE_IGNITER) n++;
    }
    return n;
}

static void test_config_applies_on_small_board(void){
    // Fails if a binding to a missing output is not guarded (or board guards are off)
    TEST_ASSERT_EQUAL(ESP_OK, EffectorConfig_apply());
}

static void test_parachutes_still_bound_on_small_board(void){
    TEST_ASSERT_EQUAL(ESP_OK, EffectorConfig_apply());
    TEST_ASSERT_TRUE(igniter_actions(EFFECTOR_EVENT_DROGUE_DEPLOY) > 0);
    TEST_ASSERT_TRUE(igniter_actions(EFFECTOR_EVENT_MAIN_DEPLOY) > 0);
}

int main(void){
    UNITY_BEGIN();
    RUN_TEST(test_config_applies_on_small_board);
    RUN_TEST(test_parachutes_still_bound_on_small_board);
    return UNITY_END();
}
