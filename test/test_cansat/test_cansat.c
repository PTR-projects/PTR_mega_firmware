/*
 * Host tests for Cansat_driver releasing batches through flight events
 * (EFFECTOR_EVENT_CANSAT_BATCH_1..4 -> S.BUS outputs, bound as in main.c).
 * Board: PTR-mega-like (see test/stubs/BOARD_cfg.h).
 *
 * Run: pio test -e native
 */
#include <unity.h>

#include "effector_test_stubs.h"
#include "Effector_driver.h"
#include "Cansat_driver.h"
/* The component sources are compiled in effector_src.c and cansat_src.c
 * (each defines its own static TAG, so they need separate files). */

#define G 9.80665f

static AHRS_t ahrs;

/* Cansat bindings and output configuration made in main.c */
static void setup_like_main(void){
    const effector_cfg_t cansat_cfg = {
        .active_value = 100, .inactive_value = 0, .ignore_arm = true,
        .activation_time_ms = EFFECTOR_ACTIVATION_INFINITE,
    };
    TEST_ASSERT_EQUAL(ESP_OK, Effector_configure(EFFECTOR_SBUS_2, &cansat_cfg));
    TEST_ASSERT_EQUAL(ESP_OK, Effector_configure(EFFECTOR_SBUS_3, &cansat_cfg));
    TEST_ASSERT_EQUAL(ESP_OK, Effector_configure(EFFECTOR_SBUS_4, &cansat_cfg));
    TEST_ASSERT_EQUAL(ESP_OK, Effector_configure(EFFECTOR_SBUS_5, &cansat_cfg));
    TEST_ASSERT_EQUAL(ESP_OK, Effector_bindEvent(EFFECTOR_EVENT_CANSAT_BATCH_1, EFFECTOR_SBUS_2, 0, EFFECTOR_ACT_ACTIVATE, 0));
    TEST_ASSERT_EQUAL(ESP_OK, Effector_bindEvent(EFFECTOR_EVENT_CANSAT_BATCH_2, EFFECTOR_SBUS_3, 0, EFFECTOR_ACT_ACTIVATE, 0));
    TEST_ASSERT_EQUAL(ESP_OK, Effector_bindEvent(EFFECTOR_EVENT_CANSAT_BATCH_3, EFFECTOR_SBUS_4, 0, EFFECTOR_ACT_ACTIVATE, 0));
    TEST_ASSERT_EQUAL(ESP_OK, Effector_bindEvent(EFFECTOR_EVENT_CANSAT_BATCH_4, EFFECTOR_SBUS_5, 0, EFFECTOR_ACT_ACTIVATE, 0));
}

void setUp(void){
    memset(&ahrs, 0, sizeof(ahrs));
    test_set_time_ms(0);
    TEST_ASSERT_EQUAL(ESP_OK, Effector_init());
    setup_like_main();
    TEST_ASSERT_EQUAL(ESP_OK, Cansat_init(&ahrs));
    test_reset_calls();
}

void tearDown(void){
}

/* Drag-free coast from v0 [m/s]; runs the main-loop calls every 10 ms until end_ms.
 * freefall_ms >= 0 forces the free-fall flag from that time (premature apogee detection). */
static void coast(float v0, int64_t end_ms, int64_t freefall_ms){
    for(int64_t t = 0; t <= end_ms; t += 10){
        test_set_time_ms(t);
        ahrs.ascent_rate = v0 - G * (float)t / 1000.0f;
        if(ahrs.ascent_rate > 0.0f){
            ahrs.time_to_apogee_est = ahrs.ascent_rate / G;
        }
        Cansat_updateArm(true);
        Cansat_fsd((uint64_t)t, (freefall_ms >= 0) && (t >= freefall_ms));
        Effector_srv();
    }
}

/* Time [ms] at which S.BUS driver channel ch was opened, -1 if never. */
static int64_t opened_ms(int ch){
    for(int i = 0; i < test_call_count; i++){
        if(test_calls[i].type == CALL_SBUS && test_calls[i].channel == ch && test_calls[i].value == 100){
            return test_calls[i].time_us / 1000;
        }
    }
    return -1;
}

static void test_sequence_releases_batches_through_events(void){
    const float v0 = 60.0f;
    const int64_t apogee_ms = (int64_t)(v0 / G * 1000.0f);   // 6118 ms
    coast(v0, 8000, -1);

    // Batch n -> event CANSAT_BATCH_n -> SBUS_(n+1) -> S.BUS driver channel index n
    int64_t t1 = opened_ms(1), t2 = opened_ms(2), t3 = opened_ms(3), t4 = opened_ms(4);
    TEST_ASSERT_TRUE(t1 > 0);
    // First batch 2.5 s before (predicted) apogee, then every 0.5 s (+ one 10 ms loop each)
    TEST_ASSERT_TRUE(apogee_ms - t1 <= 2500 && apogee_ms - t1 > 2480);
    TEST_ASSERT_TRUE(t2 - t1 >= 500 && t2 - t1 <= 510);
    TEST_ASSERT_TRUE(t3 - t2 >= 500 && t3 - t2 <= 510);
    TEST_ASSERT_TRUE(t4 - t3 >= 500 && t4 - t3 <= 510);
    TEST_ASSERT_TRUE(apogee_ms - t4 >= 900);                  // last batch ~1 s before apogee

    TEST_ASSERT_EQUAL(-1, opened_ms(0));                      // SBUS_1 not bound
    TEST_ASSERT_EQUAL(-1, opened_ms(5));
    TEST_ASSERT_EQUAL(CANSAT_DEPLOYED, Cansat_getData()->state);
    TEST_ASSERT_EQUAL(4, Cansat_getData()->batches_deployed);

    uint16_t fired = Effector_eventFiredMask();
    for(int ev = EFFECTOR_EVENT_CANSAT_BATCH_1; ev <= EFFECTOR_EVENT_CANSAT_BATCH_4; ev++){
        TEST_ASSERT_TRUE(fired & (1u << ev));
    }
}

static void test_free_fall_releases_remaining_batches_at_once(void){
    const float v0 = 60.0f;
    coast(v0, 3700, -1);                                       // batch 1 only (opens ~3.62 s)
    TEST_ASSERT_TRUE(opened_ms(1) > 0);
    TEST_ASSERT_EQUAL(-1, opened_ms(2));

    test_reset_calls();
    test_set_time_ms(3800);
    Cansat_fsd(3800, true);                                    // early free-fall detection
    TEST_ASSERT_EQUAL(3800, opened_ms(2));
    TEST_ASSERT_EQUAL(3800, opened_ms(3));
    TEST_ASSERT_EQUAL(3800, opened_ms(4));
    TEST_ASSERT_EQUAL(-1, opened_ms(1));                       // not opened twice
    TEST_ASSERT_EQUAL(CANSAT_DEPLOYED, Cansat_getData()->state);
}

static void test_manual_open_and_close(void){
    Cansat_forceOpen(2);                                       // ignored outside manual mode
    TEST_ASSERT_EQUAL(0, test_call_count);

    Cansat_enterManual();
    Cansat_forceOpen(2);
    TEST_ASSERT_EQUAL(1, test_count_calls(CALL_SBUS, 2, 100));
    Cansat_forceClose(2);                                      // Effector_eventReset of CANSAT_BATCH_2
    TEST_ASSERT_EQUAL(1, test_count_calls(CALL_SBUS, 2, 0));
    Cansat_forceOpen(5);                                       // out of range: ignored
    TEST_ASSERT_EQUAL(2, test_call_count);
}

static void test_disarmed_sequence_releases_nothing(void){
    for(int64_t t = 0; t <= 8000; t += 10){
        test_set_time_ms(t);
        ahrs.ascent_rate = 60.0f - G * (float)t / 1000.0f;
        if(ahrs.ascent_rate > 0.0f) ahrs.time_to_apogee_est = ahrs.ascent_rate / G;
        Cansat_updateArm(false);
        Cansat_fsd((uint64_t)t, false);
        Effector_srv();
    }
    TEST_ASSERT_EQUAL(0, test_call_count);
    TEST_ASSERT_EQUAL(CANSAT_IDLE, Cansat_getData()->state);
}

int main(void){
    UNITY_BEGIN();
    RUN_TEST(test_sequence_releases_batches_through_events);
    RUN_TEST(test_free_fall_releases_remaining_batches_at_once);
    RUN_TEST(test_manual_open_and_close);
    RUN_TEST(test_disarmed_sequence_releases_nothing);
    return UNITY_END();
}
