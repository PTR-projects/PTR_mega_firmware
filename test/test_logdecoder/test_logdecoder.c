/*
 * Host tests for LogDecoder: schema frames from LogSchema are decoded back to
 * the same CSV, nothing is decoded before a schema arrives, and bad schema
 * frames never replace the installed schema.
 *
 * EXPECT_HEADER and EXPECT_LINE describe today's DataPackage_t. When its layout
 * changes, update them in the same commit.
 *
 * Run: pio test -e native
 */
#include <stdio.h>
#include <string.h>
#include <unity.h>

#include "DataPackage.h"
#include "LogSchema.h"
#include "LogDecoder.h"

/* Today's CSV header, plus the newline. */
static const char *EXPECT_HEADER =
    "sys_time;"
    "accX;accY;accZ;"
    "gyroX;gyroY;gyroZ;"
    "magX;magY;magZ;"
    "accHX;accHY;accHZ;"
    "pressure;temp;"
    "latitude;longitude;altitude_gnss;gnss_sats;gnss_fix;"
    "altitude_press;altitude_kalman;ascent_rate_kalman;tilt;"
    "q0;q1;q2;q3;"
    "flightstate;"
    "ign1_cont;ign2_cont;ign3_cont;ign4_cont;"
    "ign1_state;ign2_state;ign3_state;ign4_state;"
    "vbat_mV;"
    "servo_1;servo_2;servo_3;servo_4;servo_en\n";

/* The line test_sample() decodes to. */
static const char *EXPECT_LINE =
    "123456;"
    "1.5;-0.25;9.75;"
    "0;0;-90.5;"
    "0;0;0;"
    "2;0;0;"
    "101325;-12;"
    "52.25;21;150.5;9;2;"
    "120.5;121;-3.5;45;"
    "1;0;0;0;"
    "4;"
    "1;0;1;0;"
    "0;0;0;1;"
    "3950;"
    "-100;0;50;100;1\n";

static log_decoder_t dec;
static char line[1024];

static void test_sample(DataPackage_t *pkg){
    memset(pkg, 0, sizeof(*pkg));
    pkg->sys_time = 123456;
    pkg->sensors.accX = 1.5f;
    pkg->sensors.accY = -0.25f;
    pkg->sensors.accZ = 9.75f;
    pkg->sensors.gyroZ = -90.5f;
    pkg->sensors.accHX = 2.0f;
    pkg->sensors.pressure = 101325.0f;
    pkg->sensors.temp = -12;
    pkg->sensors.latitude = 52.25f;
    pkg->sensors.longitude = 21.0f;
    pkg->sensors.altitude_gnss = 150.5f;
    pkg->sensors.gnss_sats = 9;
    pkg->sensors.gnss_fix = 2;
    pkg->ahrs.altitude_press = 120.5f;
    pkg->ahrs.altitude_kalman = 121.0f;
    pkg->ahrs.ascent_rate_kalman = -3.5f;
    pkg->ahrs.tilt = 45;
    pkg->ahrs.q0 = 1.0f;
    pkg->flightstate = 4;
    pkg->ign.ign1_cont = 1;
    pkg->ign.ign3_cont = 1;
    pkg->ign.ign4_state = 1;
    pkg->vbat_mV = 3950;
    pkg->servo.servo_1 = -100;
    pkg->servo.servo_3 = 50;
    pkg->servo.servo_4 = 100;
    pkg->servo.servo_en = 1;
}

/* A sample frame payload is 122 bytes; the sample fills the start of it. */
static void sample_payload(uint8_t payload[LOG_SCHEMA_MAX_PAYLOAD]){
    DataPackage_t pkg;
    test_sample(&pkg);
    memset(payload, 0, LOG_SCHEMA_MAX_PAYLOAD);
    memcpy(payload, &pkg, sizeof(pkg));
}

/* Feed every frame LogSchema produces; returns the last result. */
static esp_err_t feed_schema_frames(log_decoder_t *d){
    uint8_t frame[LOG_SCHEMA_MAX_PAYLOAD];
    esp_err_t last = ESP_FAIL;

    LogSchema_rewind();
    while(LogSchema_generate(frame, sizeof(frame)) == ESP_OK){
        last = LogDecoder_acceptSchemaFrame(d, frame, LogSchema_size());
    }
    return last;
}

/* The writer's blob, reassembled from its frames. */
static uint16_t writer_blob(uint8_t *blob, uint16_t *field_count){
    uint8_t frame[LOG_SCHEMA_MAX_PAYLOAD];
    log_schema_chunk_hdr_t hdr;
    uint16_t filled = 0;

    memset(&hdr, 0, sizeof(hdr));
    LogSchema_rewind();
    while(LogSchema_generate(frame, sizeof(frame)) == ESP_OK){
        uint16_t slice = (uint16_t)(LogSchema_size() - sizeof(hdr));
        memcpy(&hdr, frame, sizeof(hdr));
        memcpy(&blob[filled], &frame[sizeof(hdr)], slice);
        filled = (uint16_t)(filled + slice);
    }
    *field_count = hdr.field_count;
    return filled;
}

/* Split any blob into schema frames (correct CRC) and feed them; returns the last result. */
static esp_err_t feed_blob(log_decoder_t *d, const uint8_t *blob, uint16_t len, uint16_t field_count){
    uint8_t frame[LOG_SCHEMA_MAX_PAYLOAD];
    log_schema_chunk_hdr_t hdr;
    uint8_t chunks = (uint8_t)((len + LOG_SCHEMA_SLICE - 1u) / LOG_SCHEMA_SLICE);
    esp_err_t last = ESP_FAIL;

    for(uint8_t c = 0; c < chunks; c++){
        uint16_t off = (uint16_t)(c * LOG_SCHEMA_SLICE);
        uint16_t remain = (uint16_t)(len - off);
        uint16_t slice = (remain > LOG_SCHEMA_SLICE) ? (uint16_t)LOG_SCHEMA_SLICE : remain;

        memset(&hdr, 0, sizeof(hdr));
        hdr.magic = LOG_SCHEMA_MAGIC;
        hdr.version = LOG_SCHEMA_VERSION;
        hdr.chunk_index = c;
        hdr.chunk_count = chunks;
        hdr.flags = LOG_SCHEMA_FLAG_LE;
        hdr.field_count = field_count;
        hdr.sample_bytes = sizeof(DataPackage_t);
        hdr.rate_hz = 100;
        hdr.blob_bytes = len;
        hdr.blob_crc = LogSchema_crc16(blob, len);
        memcpy(frame, &hdr, sizeof(hdr));
        memcpy(&frame[sizeof(hdr)], &blob[off], slice);
        last = LogDecoder_acceptSchemaFrame(d, frame, (uint16_t)(sizeof(hdr) + slice));
    }
    return last;
}

void setUp(void){
    TEST_ASSERT_EQUAL(ESP_OK, LogSchema_init());
    LogDecoder_init(&dec);
}

void tearDown(void){
}

static void test_round_trip_through_schema_frames(void){
    uint8_t payload[LOG_SCHEMA_MAX_PAYLOAD];

    TEST_ASSERT_EQUAL(ESP_OK, feed_schema_frames(&dec));
    TEST_ASSERT_TRUE(LogDecoder_hasSchema(&dec));
    TEST_ASSERT_EQUAL(43, LogDecoder_fieldCount(&dec));

    TEST_ASSERT_EQUAL((int)strlen(EXPECT_HEADER), LogDecoder_csvHeader(&dec, line, sizeof(line)));
    TEST_ASSERT_EQUAL_STRING(EXPECT_HEADER, line);

    sample_payload(payload);
    TEST_ASSERT_EQUAL((int)strlen(EXPECT_LINE), LogDecoder_csvLine(&dec, payload, sizeof(payload), line, sizeof(line)));
    TEST_ASSERT_EQUAL_STRING(EXPECT_LINE, line);
}

static void test_nothing_is_decoded_without_a_schema(void){
    uint8_t payload[LOG_SCHEMA_MAX_PAYLOAD];

    TEST_ASSERT_FALSE(LogDecoder_hasSchema(&dec));
    TEST_ASSERT_EQUAL(0, LogDecoder_fieldCount(&dec));
    TEST_ASSERT_EQUAL(-1, LogDecoder_csvHeader(&dec, line, sizeof(line)));

    sample_payload(payload);
    TEST_ASSERT_EQUAL(-1, LogDecoder_csvLine(&dec, payload, sizeof(payload), line, sizeof(line)));
    TEST_ASSERT_EQUAL('\0', line[0]);
}

static void test_bad_frames_are_rejected(void){
    uint8_t frame[LOG_SCHEMA_MAX_PAYLOAD];
    log_schema_chunk_hdr_t hdr;

    /* Wrong magic. */
    LogSchema_rewind();
    TEST_ASSERT_EQUAL(ESP_OK, LogSchema_generate(frame, sizeof(frame)));
    frame[0] ^= 0xFF;
    TEST_ASSERT_EQUAL(ESP_FAIL, LogDecoder_acceptSchemaFrame(&dec, frame, LogSchema_size()));

    /* Wrong version. */
    LogSchema_rewind();
    TEST_ASSERT_EQUAL(ESP_OK, LogSchema_generate(frame, sizeof(frame)));
    memcpy(&hdr, frame, sizeof(hdr));
    hdr.version = LOG_SCHEMA_VERSION + 1u;
    memcpy(frame, &hdr, sizeof(hdr));
    TEST_ASSERT_EQUAL(ESP_FAIL, LogDecoder_acceptSchemaFrame(&dec, frame, LogSchema_size()));

    /* Skipped chunk: 0 then 2. */
    LogSchema_rewind();
    TEST_ASSERT_EQUAL(ESP_OK, LogSchema_generate(frame, sizeof(frame)));
    TEST_ASSERT_EQUAL(ESP_OK, LogDecoder_acceptSchemaFrame(&dec, frame, LogSchema_size()));
    TEST_ASSERT_EQUAL(ESP_OK, LogSchema_generate(frame, sizeof(frame)));
    TEST_ASSERT_EQUAL(ESP_OK, LogSchema_generate(frame, sizeof(frame)));
    TEST_ASSERT_EQUAL(ESP_FAIL, LogDecoder_acceptSchemaFrame(&dec, frame, LogSchema_size()));

    /* Blob that does not match its CRC: corrupt one byte inside chunk 3, keep the header CRC. */
    LogSchema_rewind();
    for(int c = 0; LogSchema_generate(frame, sizeof(frame)) == ESP_OK; c++){
        if(c == 3){
            frame[sizeof(hdr) + 10] ^= 0x01;
        }
        (void)LogDecoder_acceptSchemaFrame(&dec, frame, LogSchema_size());
    }

    TEST_ASSERT_FALSE(LogDecoder_hasSchema(&dec));
}

static void test_rejected_schema_keeps_the_installed_one(void){
    uint8_t blob[LOG_SCHEMA_BLOB_MAX];
    uint16_t fields;
    uint16_t len = writer_blob(blob, &fields);

    TEST_ASSERT_EQUAL(ESP_OK, feed_blob(&dec, blob, len, fields));
    TEST_ASSERT_TRUE(LogDecoder_hasSchema(&dec));

    /* Same blob with a valid CRC, but the first name changed and one more
     * field announced than the blob holds: it fails only after the first 43
     * fields were read. */
    blob[1 + 7] = 'X';   /* "sys_time" -> "sys_timX" */
    TEST_ASSERT_EQUAL(ESP_FAIL, feed_blob(&dec, blob, len, (uint16_t)(fields + 1u)));

    TEST_ASSERT_TRUE(LogDecoder_hasSchema(&dec));
    TEST_ASSERT_EQUAL(43, LogDecoder_fieldCount(&dec));
    TEST_ASSERT_TRUE(LogDecoder_csvHeader(&dec, line, sizeof(line)) > 0);
    TEST_ASSERT_EQUAL_STRING(EXPECT_HEADER, line);
}

static void test_small_buffer_and_short_sample(void){
    uint8_t payload[LOG_SCHEMA_MAX_PAYLOAD];
    char small[32];

    TEST_ASSERT_EQUAL(ESP_OK, feed_schema_frames(&dec));
    sample_payload(payload);
    memset(small, '#', sizeof(small));
    TEST_ASSERT_EQUAL(-1, LogDecoder_csvLine(&dec, payload, sizeof(payload), small, 16));
    TEST_ASSERT_EQUAL('\0', small[0]);
    for(size_t i = 16; i < sizeof(small); i++){
        TEST_ASSERT_EQUAL('#', small[i]);
    }

    TEST_ASSERT_EQUAL(-1, LogDecoder_csvHeader(&dec, small, 16));
    TEST_ASSERT_EQUAL(-1, LogDecoder_csvLine(&dec, payload, 50, line, sizeof(line)));
}

int main(void){
    UNITY_BEGIN();
    RUN_TEST(test_round_trip_through_schema_frames);
    RUN_TEST(test_nothing_is_decoded_without_a_schema);
    RUN_TEST(test_bad_frames_are_rejected);
    RUN_TEST(test_rejected_schema_keeps_the_installed_one);
    RUN_TEST(test_small_buffer_and_short_sample);
    return UNITY_END();
}
