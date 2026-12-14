/*
 * Host tests for LogInfo: the build information frame written after the log
 * schema. The byte offsets are documented in LogInfo.h for people reading
 * meas.bin; keep both in step.
 *
 * Run: pio test -e native
 */
#include <string.h>
#include <unity.h>

#include "LogInfo.h"
#include "LogSchema.h"

#define HASH40 "6406ec0a1b2c3d4e5f60718293a4b5c6d7e8f901"

void setUp(void){
}

void tearDown(void){
}

static void test_wire_layout(void){
    uint8_t buf[LOG_SCHEMA_MAX_PAYLOAD];
    uint16_t len = 0;
    const log_info_src_t src = { HASH40, true, "2026-12-11T17:48:05+01:00", "DESKTOP-1234" };

    memset(buf, 0xEE, sizeof(buf));
    TEST_ASSERT_EQUAL(ESP_OK, LogInfo_build(buf, sizeof(buf), &src, &len));
    TEST_ASSERT_EQUAL_UINT16(103, len);
    TEST_ASSERT_EQUAL_MEMORY("PTI1", &buf[0], 4);
    TEST_ASSERT_EQUAL_HEX8(1, buf[4]);
    TEST_ASSERT_EQUAL_HEX8(LOG_INFO_FLAG_DIRTY, buf[5]);
    TEST_ASSERT_EQUAL_MEMORY(HASH40, &buf[6], 40);
    TEST_ASSERT_EQUAL_MEMORY("2026-12-11T17:48:05+01:00", &buf[46], 25);
    TEST_ASSERT_EQUAL_MEMORY("DESKTOP-1234", &buf[71], 12);
    for(int i = 71 + 12; i < 103; i++){
        TEST_ASSERT_EQUAL_HEX8(0, buf[i]);
    }
    TEST_ASSERT_EQUAL_HEX8(0xEE, buf[103]);
}

static void test_clean_build_and_empty_fields(void){
    uint8_t buf[LOG_SCHEMA_MAX_PAYLOAD];
    uint16_t len = 0;
    const log_info_src_t src = { "", false, NULL, NULL };

    TEST_ASSERT_EQUAL(ESP_OK, LogInfo_build(buf, sizeof(buf), &src, &len));
    TEST_ASSERT_EQUAL_HEX8(0, buf[5]);
    for(int i = 6; i < 103; i++){
        TEST_ASSERT_EQUAL_HEX8(0, buf[i]);
    }
}

static void test_long_values_are_cut(void){
    uint8_t buf[LOG_SCHEMA_MAX_PAYLOAD];
    uint16_t len = 0;
    const log_info_src_t src = { HASH40 "ffff", false, "2026-12-11T17:48:05+01:00XX",
                                 "0123456789abcdef0123456789abcdefTAIL" };

    memset(buf, 0xEE, sizeof(buf));
    TEST_ASSERT_EQUAL(ESP_OK, LogInfo_build(buf, sizeof(buf), &src, &len));
    TEST_ASSERT_EQUAL_MEMORY(HASH40, &buf[6], 40);
    TEST_ASSERT_EQUAL_MEMORY("2026-12-11T17:48:05+01:00", &buf[46], 25);
    TEST_ASSERT_EQUAL_MEMORY("0123456789abcdef0123456789abcdef", &buf[71], 32);
    TEST_ASSERT_EQUAL_HEX8(0xEE, buf[103]);   /* nothing written past the frame */
}

/* The CSV decoders tell the frames apart only by magic. */
static void test_magic_differs_from_schema(void){
    TEST_ASSERT_TRUE(LOG_INFO_MAGIC != LOG_SCHEMA_MAGIC);
}

static void test_bad_args(void){
    uint8_t buf[LOG_SCHEMA_MAX_PAYLOAD];
    uint16_t len = 0;
    const log_info_src_t src = { HASH40, false, "", "" };

    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, LogInfo_build(buf, 102, &src, &len));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, LogInfo_build(NULL, sizeof(buf), &src, &len));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, LogInfo_build(buf, sizeof(buf), NULL, &len));
}

int main(void){
    UNITY_BEGIN();
    RUN_TEST(test_wire_layout);
    RUN_TEST(test_clean_build_and_empty_fields);
    RUN_TEST(test_long_values_are_cut);
    RUN_TEST(test_magic_differs_from_schema);
    RUN_TEST(test_bad_args);
    return UNITY_END();
}
