/*
 * Host tests for LogSchema: the schema table generated from DataPackage_t
 * (components/DataManager/LogFields.inc) and the schema frames written at the
 * start of every log.
 *
 * The expected blob length and CRC pin the log format. They change only when
 * DataPackage_t or its @log comments change; update them in the same commit.
 *
 * Run: pio test -e native
 */
#include <string.h>
#include <unity.h>

#include "CONFIG.h"
#include "DataPackage.h"
#include "LogSchema.h"

/* Log format of DataPackage_t: 43 fields, 112-byte sample. */
#define EXPECT_FIELDS      43
#define EXPECT_BLOB_BYTES  912
#define EXPECT_BLOB_CRC    0xC172
#define EXPECT_FRAMES      9

void setUp(void){
    TEST_ASSERT_EQUAL(ESP_OK, LogSchema_init());
}

void tearDown(void){
}

/* Index and byte position of a column, walking the advances like a decoder. */
static int find_field(const char *name, uint16_t *pos){
    uint16_t count = 0;
    const log_field_def_t *fields = LogSchema_fields(&count);
    uint16_t cursor = 0;

    for(uint16_t i = 0; i < count; i++){
        if(strcmp(fields[i].name, name) == 0){
            *pos = cursor;
            return i;
        }
        cursor = (uint16_t)(cursor + fields[i].advance);
    }
    return -1;
}

static void test_init_and_self_check_pass(void){
    TEST_ASSERT_EQUAL(ESP_OK, LogSchema_selfCheck());
}

static void test_frames_carry_the_expected_schema(void){
    uint8_t frame[LOG_SCHEMA_MAX_PAYLOAD];
    log_schema_chunk_hdr_t hdr;
    int frames = 0;

    memset(&hdr, 0, sizeof(hdr));
    LogSchema_rewind();
    while(LogSchema_generate(frame, sizeof(frame)) == ESP_OK){
        memcpy(&hdr, frame, sizeof(hdr));
        TEST_ASSERT_EQUAL_HEX32(LOG_SCHEMA_MAGIC, hdr.magic);
        TEST_ASSERT_EQUAL(LOG_SCHEMA_VERSION, hdr.version);
        TEST_ASSERT_EQUAL(LOG_SCHEMA_FLAG_LE, hdr.flags);
        TEST_ASSERT_EQUAL(frames, hdr.chunk_index);
        TEST_ASSERT_EQUAL(EXPECT_FIELDS, hdr.field_count);
        TEST_ASSERT_EQUAL(sizeof(DataPackage_t), hdr.sample_bytes);
        TEST_ASSERT_EQUAL(CONFIG_MAIN_LOOP_FREQUENCY, hdr.rate_hz);
        TEST_ASSERT_EQUAL(EXPECT_BLOB_BYTES, hdr.blob_bytes);
        TEST_ASSERT_EQUAL_HEX16(EXPECT_BLOB_CRC, hdr.blob_crc);
        frames++;
    }
    TEST_ASSERT_EQUAL(EXPECT_FRAMES, frames);
    TEST_ASSERT_EQUAL(EXPECT_FRAMES, hdr.chunk_count);
}

static void test_positions_come_from_the_struct(void){
    uint16_t count = 0;
    const log_field_def_t *fields = LogSchema_fields(&count);
    uint16_t pos;
    int i;

    TEST_ASSERT_NOT_NULL(fields);
    TEST_ASSERT_EQUAL(EXPECT_FIELDS, count);

    i = find_field("sys_time", &pos);
    TEST_ASSERT_EQUAL(0, i);
    TEST_ASSERT_EQUAL(offsetof(DataPackage_t, sys_time), pos);
    TEST_ASSERT_EQUAL(LOG_TYPE_U32, fields[i].type);
    TEST_ASSERT_EQUAL(LOG_UNIT_TICK_0_1MS, fields[i].unit);

    i = find_field("temp", &pos);
    TEST_ASSERT_TRUE(i >= 0);
    TEST_ASSERT_EQUAL(offsetof(DataPackage_t, sensors.temp), pos);
    TEST_ASSERT_EQUAL(LOG_TYPE_I8, fields[i].type);
    TEST_ASSERT_EQUAL(LOG_UNIT_DEGC, fields[i].unit);

    i = find_field("gnss_sats", &pos);
    TEST_ASSERT_TRUE(i >= 0);
    TEST_ASSERT_EQUAL(offsetof(DataPackage_t, sensors.altitude_gnss) + sizeof(float), pos);
    TEST_ASSERT_EQUAL(0, fields[i].bit_off);
    TEST_ASSERT_EQUAL(6, fields[i].bit_len);
    TEST_ASSERT_EQUAL(0, fields[i].advance);

    i = find_field("gnss_fix", &pos);
    TEST_ASSERT_TRUE(i >= 0);
    TEST_ASSERT_EQUAL(6, fields[i].bit_off);
    TEST_ASSERT_EQUAL(2, fields[i].bit_len);
    TEST_ASSERT_EQUAL(1, fields[i].advance);

    i = find_field("ign4_state", &pos);
    TEST_ASSERT_TRUE(i >= 0);
    TEST_ASSERT_EQUAL(offsetof(DataPackage_t, ign), pos);
    TEST_ASSERT_EQUAL(7, fields[i].bit_off);
    TEST_ASSERT_EQUAL(1, fields[i].bit_len);

    i = find_field("servo_en", &pos);
    TEST_ASSERT_EQUAL(EXPECT_FIELDS - 1, i);
    TEST_ASSERT_EQUAL(offsetof(DataPackage_t, servo.servo_en), pos);
    TEST_ASSERT_EQUAL(offsetof(DataPackage_t, blank), pos + fields[i].advance);
}

static void test_gnss_bit_fields_keep_the_wire_byte(void){
    DataPackage_t pkg;
    uint16_t pos;

    memset(&pkg, 0, sizeof(pkg));
    pkg.sensors.gnss_sats = 9;
    pkg.sensors.gnss_fix = 2;
    TEST_ASSERT_TRUE(find_field("gnss_sats", &pos) >= 0);
    /* Same byte the old manual packing gave: sats | (fix << 6). */
    TEST_ASSERT_EQUAL_HEX8(0x89, ((const uint8_t *)&pkg)[pos]);
}

static void test_ign_bit_order(void){
    DataPackage_t pkg;
    uint16_t pos;

    memset(&pkg, 0, sizeof(pkg));
    pkg.ign.ign1_cont = 1;
    pkg.ign.ign4_state = 1;
    TEST_ASSERT_TRUE(find_field("ign1_cont", &pos) >= 0);
    TEST_ASSERT_EQUAL_HEX8(0x81, ((const uint8_t *)&pkg)[pos]);
}

int main(void){
    UNITY_BEGIN();
    RUN_TEST(test_init_and_self_check_pass);
    RUN_TEST(test_frames_carry_the_expected_schema);
    RUN_TEST(test_positions_come_from_the_struct);
    RUN_TEST(test_gnss_bit_fields_keep_the_wire_byte);
    RUN_TEST(test_ign_bit_order);
    return UNITY_END();
}
