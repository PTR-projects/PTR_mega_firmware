/*
 * Host tests for Effector_driver: physical effector IDs and flight events.
 * Board: PTR-mega-like (4 igniters, 4 PWM servos, S.BUS) - see test/stubs/BOARD_cfg.h.
 *
 * Run: pio test -e native
 */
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

static void arm_all(void){
    Effector_armIgniters();
    Effector_armServos();
}

/* Replaces the bindings of an event with the given actions, in order. */
static void configure_event(effector_event_t ev, const effector_action_t *actions, uint8_t count){
    TEST_ASSERT_EQUAL(ESP_OK, Effector_eventClear(ev));
    for(uint8_t i = 0; i < count; i++){
        TEST_ASSERT_EQUAL(ESP_OK, Effector_bindEvent(ev, actions[i].id, actions[i].delay_ms,
                                                     actions[i].act, actions[i].value));
    }
}

/* The bindings main.c makes. */
static void bind_like_main(void){
    TEST_ASSERT_EQUAL(ESP_OK, Effector_bindEvent(EFFECTOR_EVENT_IGNITION_2,    EFFECTOR_IGN_3, 0, EFFECTOR_ACT_ACTIVATE, 0));
    TEST_ASSERT_EQUAL(ESP_OK, Effector_bindEvent(EFFECTOR_EVENT_DROGUE_DEPLOY, EFFECTOR_IGN_1, 0, EFFECTOR_ACT_ACTIVATE, 0));
    TEST_ASSERT_EQUAL(ESP_OK, Effector_bindEvent(EFFECTOR_EVENT_MAIN_DEPLOY,   EFFECTOR_IGN_2, 0, EFFECTOR_ACT_ACTIVATE, 0));
}


//----- Effector IDs ----------

static void test_ids_map_to_driver_channels(void){
    arm_all();
    for(int n = 0; n < 4; n++){
        TEST_ASSERT_EQUAL(ESP_OK, Effector_set((effector_id_t)(EFFECTOR_IGN_1 + n), 1));
        TEST_ASSERT_EQUAL(1, test_count_calls(CALL_IGN, n, 1));            // IGN_set is 0-based
    }
    for(int n = 0; n < 4; n++){
        TEST_ASSERT_EQUAL(ESP_OK, Effector_set((effector_id_t)(EFFECTOR_SERVO_1 + n), 42));
        TEST_ASSERT_EQUAL(1, test_count_calls(CALL_SERVO, n + 1, 42));     // Servo_driver is 1-based
    }
    for(int n = 0; n < 8; n++){
        TEST_ASSERT_EQUAL(ESP_OK, Effector_set((effector_id_t)(EFFECTOR_SBUS_1 + n), -42));
        TEST_ASSERT_EQUAL(1, test_count_calls(CALL_SBUS, n, -42));         // SBUS_setChannel is 0-based
    }
    TEST_ASSERT_EQUAL(16, test_call_count);
}

static void test_types_names_and_availability(void){
    TEST_ASSERT_EQUAL(EFFECTOR_TYPE_IGNITER,    Effector_getType(EFFECTOR_IGN_4));
    TEST_ASSERT_EQUAL(EFFECTOR_TYPE_SERVO_PWM,  Effector_getType(EFFECTOR_SERVO_1));
    TEST_ASSERT_EQUAL(EFFECTOR_TYPE_SERVO_SBUS, Effector_getType(EFFECTOR_SBUS_8));

    TEST_ASSERT_EQUAL_STRING("IGN1",   Effector_name(EFFECTOR_IGN_1));
    TEST_ASSERT_EQUAL_STRING("SERVO4", Effector_name(EFFECTOR_SERVO_4));
    TEST_ASSERT_EQUAL_STRING("SBUS8",  Effector_name(EFFECTOR_SBUS_8));
    TEST_ASSERT_EQUAL_STRING("?",      Effector_name(EFFECTOR_COUNT));

    for(int id = 0; id < EFFECTOR_COUNT; id++){
        TEST_ASSERT_TRUE(Effector_isAvailable((effector_id_t)id));
        TEST_ASSERT_NOT_NULL(Effector_getData((effector_id_t)id));
    }
    TEST_ASSERT_FALSE(Effector_isAvailable(EFFECTOR_COUNT));
    TEST_ASSERT_NULL(Effector_getData(EFFECTOR_COUNT));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, Effector_set(EFFECTOR_COUNT, 0));
}

static void test_init_sets_every_output_inactive(void){
    test_reset_calls();
    TEST_ASSERT_EQUAL(ESP_OK, Effector_init());
    for(int n = 0; n < 4; n++) TEST_ASSERT_EQUAL(1, test_count_calls(CALL_IGN, n, 0));
    for(int n = 1; n <= 4; n++) TEST_ASSERT_EQUAL(1, test_count_calls(CALL_SERVO, n, 0));
    for(int n = 0; n < 8; n++) TEST_ASSERT_EQUAL(1, test_count_calls(CALL_SBUS, n, 0));
    TEST_ASSERT_EQUAL(16, test_call_count);
}

static void test_type_defaults(void){
    effector_cfg_t cfg;
    TEST_ASSERT_EQUAL(ESP_OK, Effector_getConfig(EFFECTOR_IGN_2, &cfg));
    TEST_ASSERT_EQUAL(1, cfg.active_value);
    TEST_ASSERT_EQUAL(0, cfg.inactive_value);
    TEST_ASSERT_FALSE(cfg.ignore_arm);
    TEST_ASSERT_EQUAL(100, cfg.activation_time_ms);

    TEST_ASSERT_EQUAL(ESP_OK, Effector_getConfig(EFFECTOR_SBUS_3, &cfg));
    TEST_ASSERT_EQUAL(100, cfg.active_value);
    TEST_ASSERT_EQUAL(0, cfg.inactive_value);
    TEST_ASSERT_FALSE(cfg.ignore_arm);
    TEST_ASSERT_EQUAL(EFFECTOR_ACTIVATION_INFINITE, cfg.activation_time_ms);
}

static void test_arming_blocks_and_ignore_arm(void){
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_STATE, Effector_activate(EFFECTOR_IGN_1));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_STATE, Effector_activate(EFFECTOR_SERVO_1));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_STATE, Effector_activate(EFFECTOR_SBUS_1));
    TEST_ASSERT_EQUAL(0, test_call_count);

    Effector_armServos();   // servos only
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_STATE, Effector_activate(EFFECTOR_IGN_1));
    TEST_ASSERT_EQUAL(ESP_OK, Effector_activate(EFFECTOR_SERVO_1));
    TEST_ASSERT_EQUAL(ESP_OK, Effector_activate(EFFECTOR_SBUS_1));

    effector_cfg_t cfg = { .active_value = 100, .inactive_value = 0, .ignore_arm = true,
                           .activation_time_ms = EFFECTOR_ACTIVATION_INFINITE };
    Effector_disarmServos();
    TEST_ASSERT_EQUAL(ESP_OK, Effector_configure(EFFECTOR_SBUS_2, &cfg));
    TEST_ASSERT_EQUAL(ESP_OK, Effector_activate(EFFECTOR_SBUS_2));
    TEST_ASSERT_EQUAL(1, test_count_calls(CALL_SBUS, 1, 100));
}

static void test_igniter_pulse_and_set_has_no_timer(void){
    arm_all();
    test_set_time_ms(5000);
    TEST_ASSERT_EQUAL(ESP_OK, Effector_activate(EFFECTOR_IGN_1));
    TEST_ASSERT_EQUAL(1, test_count_calls(CALL_IGN, 0, 1));

    test_set_time_ms(5090);
    Effector_srv();
    TEST_ASSERT_EQUAL(0, test_count_calls(CALL_IGN, 0, 0));    // not yet
    test_set_time_ms(5100);
    Effector_srv();
    TEST_ASSERT_EQUAL(1, test_count_calls(CALL_IGN, 0, 0));    // 100 ms pulse ended

    // Direct set: no timed window
    TEST_ASSERT_EQUAL(ESP_OK, Effector_set(EFFECTOR_IGN_2, 1));
    test_set_time_ms(20000);
    Effector_srv();
    TEST_ASSERT_EQUAL(0, test_count_calls(CALL_IGN, 1, 0));
}

static void test_configure_validation(void){
    effector_cfg_t cfg = { .active_value = 100, .inactive_value = 0, .ignore_arm = false,
                           .activation_time_ms = 5 };
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, Effector_configure(EFFECTOR_SERVO_1, &cfg));   // below minimum
    cfg.activation_time_ms = 15;
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, Effector_configure(EFFECTOR_SERVO_1, &cfg));   // not 10 ms step
    cfg.activation_time_ms = 10010;
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, Effector_configure(EFFECTOR_SERVO_1, &cfg));   // above maximum
    cfg.activation_time_ms = 500;
    cfg.active_value = 101;
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, Effector_configure(EFFECTOR_SERVO_1, &cfg));   // value range
    cfg.active_value = -100;
    TEST_ASSERT_EQUAL(ESP_OK, Effector_configure(EFFECTOR_SERVO_1, &cfg));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, Effector_configure(EFFECTOR_COUNT, &cfg));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, Effector_configure(EFFECTOR_SERVO_1, NULL));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, Effector_set(EFFECTOR_SERVO_1, 101));
}


//----- Flight events ----------

static void test_events_have_no_actions_after_init(void){
    effector_event_cfg_t cfg;
    arm_all();
    for(int ev = 0; ev < EFFECTOR_EVENT_COUNT; ev++){
        TEST_ASSERT_EQUAL(ESP_OK, Effector_eventGetConfig((effector_event_t)ev, &cfg));
        TEST_ASSERT_EQUAL(0, cfg.count);
        TEST_ASSERT_EQUAL(ESP_OK, Effector_eventTrigger((effector_event_t)ev));
    }
    Effector_srv();
    TEST_ASSERT_EQUAL(0, test_call_count);          // nothing fires without bindings

    // Effector_init() also drops bindings made before it
    bind_like_main();
    TEST_ASSERT_EQUAL(ESP_OK, Effector_init());
    Effector_eventGetConfig(EFFECTOR_EVENT_DROGUE_DEPLOY, &cfg);
    TEST_ASSERT_EQUAL(0, cfg.count);
}

static void test_main_bindings_reproduce_old_firing_order(void){
    bind_like_main();
    arm_all();
    for(int ev = 0; ev < EFFECTOR_EVENT_COUNT; ev++){
        test_set_time_ms(10000 + ev * 1000);
        Effector_eventTrigger((effector_event_t)ev);
        Effector_srv();
    }
    // Only igniter ON commands, in the order IGN3 (stage 2), IGN1 (drogue), IGN2 (main)
    int on_order[3]; int n = 0;
    for(int i = 0; i < test_call_count; i++){
        TEST_ASSERT_EQUAL(CALL_IGN, test_calls[i].type);
        if(test_calls[i].value == 1){
            TEST_ASSERT_TRUE(n < 3);
            on_order[n++] = test_calls[i].channel;
        }
    }
    TEST_ASSERT_EQUAL(3, n);
    TEST_ASSERT_EQUAL(2, on_order[0]);
    TEST_ASSERT_EQUAL(0, on_order[1]);
    TEST_ASSERT_EQUAL(1, on_order[2]);
}

static void test_immediate_actions_run_inside_trigger_in_order(void){
    arm_all();
    const effector_action_t actions[] = {
        { .id = EFFECTOR_SERVO_2, .act = EFFECTOR_ACT_SET, .value = -30 },
        { .id = EFFECTOR_IGN_4,   .act = EFFECTOR_ACT_ACTIVATE },
        { .id = EFFECTOR_SBUS_7,  .act = EFFECTOR_ACT_ACTIVATE },
    };
    configure_event(EFFECTOR_EVENT_APOGEE, actions, 3);

    TEST_ASSERT_EQUAL(ESP_OK, Effector_eventTrigger(EFFECTOR_EVENT_APOGEE));   // no Effector_srv()
    TEST_ASSERT_EQUAL(3, test_call_count);
    TEST_ASSERT_EQUAL(CALL_SERVO, test_calls[0].type); TEST_ASSERT_EQUAL(2, test_calls[0].channel); TEST_ASSERT_EQUAL(-30, test_calls[0].value);
    TEST_ASSERT_EQUAL(CALL_IGN,   test_calls[1].type); TEST_ASSERT_EQUAL(3, test_calls[1].channel); TEST_ASSERT_EQUAL(1,   test_calls[1].value);
    TEST_ASSERT_EQUAL(CALL_SBUS,  test_calls[2].type); TEST_ASSERT_EQUAL(6, test_calls[2].channel); TEST_ASSERT_EQUAL(100, test_calls[2].value);
    TEST_ASSERT_EQUAL(0, Effector_eventPendingCount());
}

static void test_deactivate_action(void){
    arm_all();
    TEST_ASSERT_EQUAL(ESP_OK, Effector_set(EFFECTOR_SERVO_3, 80));
    const effector_action_t a = { .id = EFFECTOR_SERVO_3, .act = EFFECTOR_ACT_DEACTIVATE };
    configure_event(EFFECTOR_EVENT_LANDING, &a, 1);
    TEST_ASSERT_EQUAL(ESP_OK, Effector_eventTrigger(EFFECTOR_EVENT_LANDING));
    TEST_ASSERT_EQUAL(1, test_count_calls(CALL_SERVO, 3, 0));
}

static void test_delayed_action_runs_on_time_never_early(void){
    arm_all();
    const effector_action_t actions[] = {
        { .id = EFFECTOR_IGN_1, .act = EFFECTOR_ACT_ACTIVATE },
        { .id = EFFECTOR_IGN_2, .act = EFFECTOR_ACT_ACTIVATE, .delay_ms = 2000 },
    };
    configure_event(EFFECTOR_EVENT_DROGUE_DEPLOY, actions, 2);

    test_set_time_ms(1000);
    TEST_ASSERT_EQUAL(ESP_OK, Effector_eventTrigger(EFFECTOR_EVENT_DROGUE_DEPLOY));
    TEST_ASSERT_EQUAL(1, test_count_calls(CALL_IGN, 0, 1));
    TEST_ASSERT_EQUAL(0, test_count_calls(CALL_IGN, 1, 1));
    TEST_ASSERT_EQUAL(1, Effector_eventPendingCount());

    for(int64_t t = 1020; t < 3000; t += 20){
        test_set_time_ms(t);
        Effector_srv();
    }
    TEST_ASSERT_EQUAL(0, test_count_calls(CALL_IGN, 1, 1));   // 2980 ms: not yet

    test_set_time_ms(3000);
    Effector_srv();
    TEST_ASSERT_EQUAL(1, test_count_calls(CALL_IGN, 1, 1));
    TEST_ASSERT_EQUAL(3000000, test_calls[test_call_count - 1].time_us);
    TEST_ASSERT_EQUAL(0, Effector_eventPendingCount());

    test_set_time_ms(3020);
    Effector_srv();
    TEST_ASSERT_EQUAL(1, test_count_calls(CALL_IGN, 1, 1));   // runs once
}

static void test_retrigger_reruns_immediate_but_keeps_due_time(void){
    arm_all();
    const effector_action_t actions[] = {
        { .id = EFFECTOR_IGN_1, .act = EFFECTOR_ACT_ACTIVATE },
        { .id = EFFECTOR_IGN_2, .act = EFFECTOR_ACT_ACTIVATE, .delay_ms = 1000 },
    };
    configure_event(EFFECTOR_EVENT_DROGUE_DEPLOY, actions, 2);

    test_set_time_ms(0);
    Effector_eventTrigger(EFFECTOR_EVENT_DROGUE_DEPLOY);
    test_set_time_ms(500);
    Effector_eventTrigger(EFFECTOR_EVENT_DROGUE_DEPLOY);         // e.g. drogue failure path
    TEST_ASSERT_EQUAL(2, test_count_calls(CALL_IGN, 0, 1));      // immediate action ran twice
    TEST_ASSERT_EQUAL(1, Effector_eventPendingCount());

    test_set_time_ms(1000);
    Effector_srv();
    TEST_ASSERT_EQUAL(1, test_count_calls(CALL_IGN, 1, 1));      // at 1000 ms, not postponed to 1500
    test_set_time_ms(1500);
    Effector_srv();
    TEST_ASSERT_EQUAL(1, test_count_calls(CALL_IGN, 1, 1));
}

static void test_disarm_cancels_pending(void){
    arm_all();
    const effector_action_t a = { .id = EFFECTOR_IGN_2, .act = EFFECTOR_ACT_ACTIVATE, .delay_ms = 500 };
    configure_event(EFFECTOR_EVENT_MAIN_DEPLOY, &a, 1);

    test_set_time_ms(0);
    Effector_eventTrigger(EFFECTOR_EVENT_MAIN_DEPLOY);
    TEST_ASSERT_EQUAL(1, Effector_eventPendingCount());
    Effector_disarmServos();                                     // either disarm cancels everything
    TEST_ASSERT_EQUAL(0, Effector_eventPendingCount());

    Effector_armServos();
    test_set_time_ms(1000);
    Effector_srv();
    TEST_ASSERT_EQUAL(0, test_count_calls(CALL_IGN, 1, 1));

    Effector_eventTrigger(EFFECTOR_EVENT_MAIN_DEPLOY);
    Effector_disarmIgniters();
    TEST_ASSERT_EQUAL(0, Effector_eventPendingCount());
}

static void test_arming_checked_when_action_runs(void){
    const effector_action_t actions[] = {
        { .id = EFFECTOR_IGN_1, .act = EFFECTOR_ACT_ACTIVATE },
        { .id = EFFECTOR_IGN_2, .act = EFFECTOR_ACT_ACTIVATE, .delay_ms = 100 },
    };
    configure_event(EFFECTOR_EVENT_DROGUE_DEPLOY, actions, 2);

    test_set_time_ms(0);
    TEST_ASSERT_EQUAL(ESP_FAIL, Effector_eventTrigger(EFFECTOR_EVENT_DROGUE_DEPLOY));  // disarmed
    TEST_ASSERT_EQUAL(0, test_count_calls(CALL_IGN, 0, 1));
    TEST_ASSERT_EQUAL(1, Effector_eventPendingCount());

    Effector_armIgniters();                                      // armed before the delayed action is due
    test_set_time_ms(100);
    Effector_srv();
    TEST_ASSERT_EQUAL(1, test_count_calls(CALL_IGN, 1, 1));
}

static void test_failing_action_does_not_stop_the_rest(void){
    Effector_armServos();                                        // igniters stay disarmed
    const effector_action_t actions[] = {
        { .id = EFFECTOR_IGN_1,   .act = EFFECTOR_ACT_ACTIVATE },
        { .id = EFFECTOR_SERVO_1, .act = EFFECTOR_ACT_SET, .value = 50 },
    };
    configure_event(EFFECTOR_EVENT_APOGEE, actions, 2);
    TEST_ASSERT_EQUAL(ESP_FAIL, Effector_eventTrigger(EFFECTOR_EVENT_APOGEE));
    TEST_ASSERT_EQUAL(0, test_count_calls(CALL_IGN, 0, 1));
    TEST_ASSERT_EQUAL(1, test_count_calls(CALL_SERVO, 1, 50));
}

static void test_bind_limits(void){
    for(int i = 0; i < 8; i++){
        TEST_ASSERT_EQUAL(ESP_OK, Effector_bindEvent(EFFECTOR_EVENT_LIFTOFF, EFFECTOR_SBUS_1, 0, EFFECTOR_ACT_ACTIVATE, 0));
    }
    TEST_ASSERT_EQUAL(ESP_ERR_NO_MEM, Effector_bindEvent(EFFECTOR_EVENT_LIFTOFF, EFFECTOR_SBUS_1, 0, EFFECTOR_ACT_ACTIVATE, 0));

    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, Effector_bindEvent(EFFECTOR_EVENT_APOGEE, EFFECTOR_IGN_1, 15,    EFFECTOR_ACT_ACTIVATE, 0)); // not 10 ms step
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, Effector_bindEvent(EFFECTOR_EVENT_APOGEE, EFFECTOR_IGN_1, 60010, EFFECTOR_ACT_ACTIVATE, 0)); // > 60 s
    TEST_ASSERT_EQUAL(ESP_OK,              Effector_bindEvent(EFFECTOR_EVENT_APOGEE, EFFECTOR_IGN_1, 60000, EFFECTOR_ACT_ACTIVATE, 0));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, Effector_bindEvent(EFFECTOR_EVENT_APOGEE, EFFECTOR_SERVO_1, 0, EFFECTOR_ACT_SET, 120));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, Effector_bindEvent(EFFECTOR_EVENT_APOGEE, EFFECTOR_COUNT, 0, EFFECTOR_ACT_ACTIVATE, 0));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, Effector_bindEvent(EFFECTOR_EVENT_APOGEE, EFFECTOR_IGN_1, 0, (effector_act_t)7, 0));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, Effector_bindEvent(EFFECTOR_EVENT_COUNT, EFFECTOR_IGN_1, 0, EFFECTOR_ACT_ACTIVATE, 0));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, Effector_eventClear(EFFECTOR_EVENT_COUNT));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, Effector_eventTrigger(EFFECTOR_EVENT_COUNT));
    // value is only used by EFFECTOR_ACT_SET: out-of-range value with ACTIVATE is fine and not stored
    TEST_ASSERT_EQUAL(ESP_OK,              Effector_bindEvent(EFFECTOR_EVENT_APOGEE, EFFECTOR_IGN_2, 0, EFFECTOR_ACT_ACTIVATE, 120));

    // Rejected bindings changed nothing: the two accepted ones, in order
    effector_event_cfg_t cfg;
    Effector_eventGetConfig(EFFECTOR_EVENT_APOGEE, &cfg);
    TEST_ASSERT_EQUAL(2, cfg.count);
    TEST_ASSERT_EQUAL(EFFECTOR_IGN_1, cfg.actions[0].id);
    TEST_ASSERT_EQUAL(60000, cfg.actions[0].delay_ms);
    TEST_ASSERT_EQUAL(EFFECTOR_IGN_2, cfg.actions[1].id);
    TEST_ASSERT_EQUAL(0, cfg.actions[1].value);

    TEST_ASSERT_EQUAL(ESP_OK, Effector_eventClear(EFFECTOR_EVENT_APOGEE));
    Effector_eventGetConfig(EFFECTOR_EVENT_APOGEE, &cfg);
    TEST_ASSERT_EQUAL(0, cfg.count);
}

static void test_bind_appends_in_order(void){
    arm_all();
    TEST_ASSERT_EQUAL(ESP_OK, Effector_bindEvent(EFFECTOR_EVENT_LANDING, EFFECTOR_SERVO_1, 0, EFFECTOR_ACT_SET, 10));
    TEST_ASSERT_EQUAL(ESP_OK, Effector_bindEvent(EFFECTOR_EVENT_LANDING, EFFECTOR_SERVO_2, 0, EFFECTOR_ACT_SET, 20));
    TEST_ASSERT_EQUAL(ESP_OK, Effector_bindEvent(EFFECTOR_EVENT_LANDING, EFFECTOR_SERVO_1, 0, EFFECTOR_ACT_SET, 30));
    Effector_eventTrigger(EFFECTOR_EVENT_LANDING);
    TEST_ASSERT_EQUAL(3, test_call_count);
    TEST_ASSERT_EQUAL(10, test_calls[0].value);
    TEST_ASSERT_EQUAL(20, test_calls[1].value);
    TEST_ASSERT_EQUAL(30, test_calls[2].value);
}

static void test_clear_cancels_pending_of_that_event(void){
    arm_all();
    Effector_bindEvent(EFFECTOR_EVENT_LANDING, EFFECTOR_IGN_4, 100, EFFECTOR_ACT_ACTIVATE, 0);
    Effector_bindEvent(EFFECTOR_EVENT_LIFTOFF, EFFECTOR_IGN_4, 100, EFFECTOR_ACT_ACTIVATE, 0);
    test_set_time_ms(0);
    Effector_eventTrigger(EFFECTOR_EVENT_LANDING);
    Effector_eventTrigger(EFFECTOR_EVENT_LIFTOFF);
    TEST_ASSERT_EQUAL(2, Effector_eventPendingCount());
    Effector_eventClear(EFFECTOR_EVENT_LANDING);
    TEST_ASSERT_EQUAL(1, Effector_eventPendingCount());
}

static void test_eight_actions_all_run(void){
    arm_all();
    effector_action_t eight[8];
    for(int i = 0; i < 8; i++){
        eight[i] = (effector_action_t){ .id = (effector_id_t)(EFFECTOR_SBUS_1 + i), .act = EFFECTOR_ACT_SET,
                                        .value = (int8_t)(10 * i), .delay_ms = (uint16_t)(i * 100) };
    }
    configure_event(EFFECTOR_EVENT_BURNOUT_1, eight, 8);
    test_set_time_ms(0);
    Effector_eventTrigger(EFFECTOR_EVENT_BURNOUT_1);
    TEST_ASSERT_EQUAL(7, Effector_eventPendingCount());
    for(int64_t t = 0; t <= 700; t += 10){
        test_set_time_ms(t);
        Effector_srv();
    }
    for(int i = 0; i < 8; i++){
        TEST_ASSERT_EQUAL(1, test_count_calls(CALL_SBUS, i, 10 * i));
    }
    TEST_ASSERT_EQUAL(0, Effector_eventPendingCount());
}

static void test_fired_mask(void){
    TEST_ASSERT_EQUAL(0, Effector_eventFiredMask());
    Effector_eventTrigger(EFFECTOR_EVENT_LIFTOFF);
    Effector_eventTrigger(EFFECTOR_EVENT_APOGEE);
    Effector_eventTrigger(EFFECTOR_EVENT_CANSAT_BATCH_4);       // highest event: needs the 16-bit mask
    TEST_ASSERT_EQUAL((1u << EFFECTOR_EVENT_LIFTOFF) | (1u << EFFECTOR_EVENT_APOGEE) |
                      (1u << EFFECTOR_EVENT_CANSAT_BATCH_4), Effector_eventFiredMask());
    TEST_ASSERT_EQUAL_STRING("DROGUE_DEPLOY",  Effector_eventName(EFFECTOR_EVENT_DROGUE_DEPLOY));
    TEST_ASSERT_EQUAL_STRING("CANSAT_BATCH_1", Effector_eventName(EFFECTOR_EVENT_CANSAT_BATCH_1));
    TEST_ASSERT_EQUAL_STRING("CANSAT_BATCH_4", Effector_eventName(EFFECTOR_EVENT_CANSAT_BATCH_4));
    TEST_ASSERT_EQUAL_STRING("?", Effector_eventName(EFFECTOR_EVENT_COUNT));
    for(int ev = 0; ev < EFFECTOR_EVENT_COUNT; ev++){
        TEST_ASSERT_NOT_NULL(effector_event_names[ev]);           // every event has a name
    }
}

static void test_event_reset_deactivates_bound_outputs(void){
    arm_all();
    Effector_bindEvent(EFFECTOR_EVENT_CANSAT_BATCH_2, EFFECTOR_SBUS_3,  0,   EFFECTOR_ACT_ACTIVATE, 0);
    Effector_bindEvent(EFFECTOR_EVENT_CANSAT_BATCH_2, EFFECTOR_SERVO_1, 0,   EFFECTOR_ACT_SET, 60);
    Effector_bindEvent(EFFECTOR_EVENT_CANSAT_BATCH_2, EFFECTOR_SBUS_4,  500, EFFECTOR_ACT_ACTIVATE, 0);

    test_set_time_ms(0);
    TEST_ASSERT_EQUAL(ESP_OK, Effector_eventTrigger(EFFECTOR_EVENT_CANSAT_BATCH_2));
    TEST_ASSERT_EQUAL(1, test_count_calls(CALL_SBUS, 2, 100));
    TEST_ASSERT_EQUAL(1, test_count_calls(CALL_SERVO, 1, 60));
    TEST_ASSERT_EQUAL(1, Effector_eventPendingCount());

    test_reset_calls();
    TEST_ASSERT_EQUAL(ESP_OK, Effector_eventReset(EFFECTOR_EVENT_CANSAT_BATCH_2));
    TEST_ASSERT_EQUAL(3, test_call_count);                        // every bound output, in binding order
    TEST_ASSERT_EQUAL(CALL_SBUS,  test_calls[0].type); TEST_ASSERT_EQUAL(2, test_calls[0].channel); TEST_ASSERT_EQUAL(0, test_calls[0].value);
    TEST_ASSERT_EQUAL(CALL_SERVO, test_calls[1].type); TEST_ASSERT_EQUAL(1, test_calls[1].channel); TEST_ASSERT_EQUAL(0, test_calls[1].value);
    TEST_ASSERT_EQUAL(CALL_SBUS,  test_calls[2].type); TEST_ASSERT_EQUAL(3, test_calls[2].channel); TEST_ASSERT_EQUAL(0, test_calls[2].value);
    TEST_ASSERT_EQUAL(0, Effector_eventPendingCount());           // delayed open cancelled

    test_set_time_ms(1000);
    Effector_srv();
    TEST_ASSERT_EQUAL(0, test_count_calls(CALL_SBUS, 3, 100));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, Effector_eventReset(EFFECTOR_EVENT_COUNT));
}

static void test_delay_across_millisecond_counter_wrap(void){
    arm_all();
    const effector_action_t a = { .id = EFFECTOR_SERVO_4, .act = EFFECTOR_ACT_SET, .value = 77, .delay_ms = 1000 };
    configure_event(EFFECTOR_EVENT_BURNOUT_2, &a, 1);

    const int64_t wrap_ms = (int64_t)UINT32_MAX + 1;   // uint32 ms counter wraps here (~49.7 days)
    test_set_time_ms(wrap_ms - 500);
    Effector_eventTrigger(EFFECTOR_EVENT_BURNOUT_2);
    test_set_time_ms(wrap_ms + 490);
    Effector_srv();
    TEST_ASSERT_EQUAL(0, test_count_calls(CALL_SERVO, 4, 77));
    test_set_time_ms(wrap_ms + 500);
    Effector_srv();
    TEST_ASSERT_EQUAL(1, test_count_calls(CALL_SERVO, 4, 77));
}

int main(void){
    UNITY_BEGIN();
    RUN_TEST(test_ids_map_to_driver_channels);
    RUN_TEST(test_types_names_and_availability);
    RUN_TEST(test_init_sets_every_output_inactive);
    RUN_TEST(test_type_defaults);
    RUN_TEST(test_arming_blocks_and_ignore_arm);
    RUN_TEST(test_igniter_pulse_and_set_has_no_timer);
    RUN_TEST(test_configure_validation);
    RUN_TEST(test_events_have_no_actions_after_init);
    RUN_TEST(test_main_bindings_reproduce_old_firing_order);
    RUN_TEST(test_immediate_actions_run_inside_trigger_in_order);
    RUN_TEST(test_deactivate_action);
    RUN_TEST(test_delayed_action_runs_on_time_never_early);
    RUN_TEST(test_retrigger_reruns_immediate_but_keeps_due_time);
    RUN_TEST(test_disarm_cancels_pending);
    RUN_TEST(test_arming_checked_when_action_runs);
    RUN_TEST(test_failing_action_does_not_stop_the_rest);
    RUN_TEST(test_bind_limits);
    RUN_TEST(test_bind_appends_in_order);
    RUN_TEST(test_clear_cancels_pending_of_that_event);
    RUN_TEST(test_eight_actions_all_run);
    RUN_TEST(test_fired_mask);
    RUN_TEST(test_event_reset_deactivates_bound_outputs);
    RUN_TEST(test_delay_across_millisecond_counter_wrap);
    return UNITY_END();
}
