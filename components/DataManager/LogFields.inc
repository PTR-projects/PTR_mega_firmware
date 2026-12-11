/* GENERATED FILE - do not edit.
 * Source:    components/DataManager/include/DataPackage.h (DataPackage_t and its @log comments)
 * Generator: components/DataManager/helpers/gen_log_schema.py (runs before every PlatformIO build)
 * Included by LogSchema.c only. */

/* Bit-field setters: LogSchema_build() sets each bit-field to all ones in a zeroed
 * DataPackage_t to find its byte and bit (C has no offsetof for bit-fields). */
static void LogFields_set_sensors_gnss_sats(DataPackage_t *pkg){ pkg->sensors.gnss_sats = (uint8_t)((1u << 6) - 1u); }
static void LogFields_set_sensors_gnss_fix(DataPackage_t *pkg){ pkg->sensors.gnss_fix = (uint8_t)((1u << 2) - 1u); }
static void LogFields_set_ign_ign1_cont(DataPackage_t *pkg){ pkg->ign.ign1_cont = (uint8_t)((1u << 1) - 1u); }
static void LogFields_set_ign_ign2_cont(DataPackage_t *pkg){ pkg->ign.ign2_cont = (uint8_t)((1u << 1) - 1u); }
static void LogFields_set_ign_ign3_cont(DataPackage_t *pkg){ pkg->ign.ign3_cont = (uint8_t)((1u << 1) - 1u); }
static void LogFields_set_ign_ign4_cont(DataPackage_t *pkg){ pkg->ign.ign4_cont = (uint8_t)((1u << 1) - 1u); }
static void LogFields_set_ign_ign1_state(DataPackage_t *pkg){ pkg->ign.ign1_state = (uint8_t)((1u << 1) - 1u); }
static void LogFields_set_ign_ign2_state(DataPackage_t *pkg){ pkg->ign.ign2_state = (uint8_t)((1u << 1) - 1u); }
static void LogFields_set_ign_ign3_state(DataPackage_t *pkg){ pkg->ign.ign3_state = (uint8_t)((1u << 1) - 1u); }
static void LogFields_set_ign_ign4_state(DataPackage_t *pkg){ pkg->ign.ign4_state = (uint8_t)((1u << 1) - 1u); }

/* Whole-value members still have the type that was generated from. */
_Static_assert(sizeof(((DataPackage_t *)0)->sys_time) == sizeof(uint32_t), "sys_time changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->sensors.accX) == sizeof(float), "sensors.accX changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->sensors.accY) == sizeof(float), "sensors.accY changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->sensors.accZ) == sizeof(float), "sensors.accZ changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->sensors.gyroX) == sizeof(float), "sensors.gyroX changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->sensors.gyroY) == sizeof(float), "sensors.gyroY changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->sensors.gyroZ) == sizeof(float), "sensors.gyroZ changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->sensors.magX) == sizeof(float), "sensors.magX changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->sensors.magY) == sizeof(float), "sensors.magY changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->sensors.magZ) == sizeof(float), "sensors.magZ changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->sensors.accHX) == sizeof(float), "sensors.accHX changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->sensors.accHY) == sizeof(float), "sensors.accHY changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->sensors.accHZ) == sizeof(float), "sensors.accHZ changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->sensors.pressure) == sizeof(float), "sensors.pressure changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->sensors.temp) == sizeof(int8_t), "sensors.temp changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->sensors.latitude) == sizeof(float), "sensors.latitude changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->sensors.longitude) == sizeof(float), "sensors.longitude changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->sensors.altitude_gnss) == sizeof(float), "sensors.altitude_gnss changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->ahrs.altitude_press) == sizeof(float), "ahrs.altitude_press changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->ahrs.altitude_kalman) == sizeof(float), "ahrs.altitude_kalman changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->ahrs.ascent_rate_kalman) == sizeof(float), "ahrs.ascent_rate_kalman changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->ahrs.tilt) == sizeof(uint8_t), "ahrs.tilt changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->ahrs.q0) == sizeof(float), "ahrs.q0 changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->ahrs.q1) == sizeof(float), "ahrs.q1 changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->ahrs.q2) == sizeof(float), "ahrs.q2 changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->ahrs.q3) == sizeof(float), "ahrs.q3 changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->flightstate) == sizeof(uint8_t), "flightstate changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->vbat_mV) == sizeof(uint16_t), "vbat_mV changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->servo.servo_1) == sizeof(int8_t), "servo.servo_1 changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->servo.servo_2) == sizeof(int8_t), "servo.servo_2 changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->servo.servo_3) == sizeof(int8_t), "servo.servo_3 changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->servo.servo_4) == sizeof(int8_t), "servo.servo_4 changed: re-run gen_log_schema.py");
_Static_assert(sizeof(((DataPackage_t *)0)->servo.servo_en) == sizeof(uint8_t), "servo.servo_en changed: re-run gen_log_schema.py");

static const log_field_gen_t log_fields_gen[] = {
	{ "sys_time", LOG_TYPE_U32, LOG_UNIT_TICK_0_1MS, offsetof(DataPackage_t, sys_time), 0, NULL, 1.0f, 0.0f },
	{ "accX", LOG_TYPE_F32, LOG_UNIT_G, offsetof(DataPackage_t, sensors.accX), 0, NULL, 1.0f, 0.0f },
	{ "accY", LOG_TYPE_F32, LOG_UNIT_G, offsetof(DataPackage_t, sensors.accY), 0, NULL, 1.0f, 0.0f },
	{ "accZ", LOG_TYPE_F32, LOG_UNIT_G, offsetof(DataPackage_t, sensors.accZ), 0, NULL, 1.0f, 0.0f },
	{ "gyroX", LOG_TYPE_F32, LOG_UNIT_DPS, offsetof(DataPackage_t, sensors.gyroX), 0, NULL, 1.0f, 0.0f },
	{ "gyroY", LOG_TYPE_F32, LOG_UNIT_DPS, offsetof(DataPackage_t, sensors.gyroY), 0, NULL, 1.0f, 0.0f },
	{ "gyroZ", LOG_TYPE_F32, LOG_UNIT_DPS, offsetof(DataPackage_t, sensors.gyroZ), 0, NULL, 1.0f, 0.0f },
	{ "magX", LOG_TYPE_F32, LOG_UNIT_RAW, offsetof(DataPackage_t, sensors.magX), 0, NULL, 1.0f, 0.0f },
	{ "magY", LOG_TYPE_F32, LOG_UNIT_RAW, offsetof(DataPackage_t, sensors.magY), 0, NULL, 1.0f, 0.0f },
	{ "magZ", LOG_TYPE_F32, LOG_UNIT_RAW, offsetof(DataPackage_t, sensors.magZ), 0, NULL, 1.0f, 0.0f },
	{ "accHX", LOG_TYPE_F32, LOG_UNIT_G, offsetof(DataPackage_t, sensors.accHX), 0, NULL, 1.0f, 0.0f },
	{ "accHY", LOG_TYPE_F32, LOG_UNIT_G, offsetof(DataPackage_t, sensors.accHY), 0, NULL, 1.0f, 0.0f },
	{ "accHZ", LOG_TYPE_F32, LOG_UNIT_G, offsetof(DataPackage_t, sensors.accHZ), 0, NULL, 1.0f, 0.0f },
	{ "pressure", LOG_TYPE_F32, LOG_UNIT_PA, offsetof(DataPackage_t, sensors.pressure), 0, NULL, 1.0f, 0.0f },
	{ "temp", LOG_TYPE_I8, LOG_UNIT_DEGC, offsetof(DataPackage_t, sensors.temp), 0, NULL, 1.0f, 0.0f },
	{ "latitude", LOG_TYPE_F32, LOG_UNIT_DEG, offsetof(DataPackage_t, sensors.latitude), 0, NULL, 1.0f, 0.0f },
	{ "longitude", LOG_TYPE_F32, LOG_UNIT_DEG, offsetof(DataPackage_t, sensors.longitude), 0, NULL, 1.0f, 0.0f },
	{ "altitude_gnss", LOG_TYPE_F32, LOG_UNIT_M, offsetof(DataPackage_t, sensors.altitude_gnss), 0, NULL, 1.0f, 0.0f },
	{ "gnss_sats", LOG_TYPE_U8, LOG_UNIT_COUNT, 0, 6, LogFields_set_sensors_gnss_sats, 1.0f, 0.0f },
	{ "gnss_fix", LOG_TYPE_U8, LOG_UNIT_RAW, 0, 2, LogFields_set_sensors_gnss_fix, 1.0f, 0.0f },
	{ "altitude_press", LOG_TYPE_F32, LOG_UNIT_M, offsetof(DataPackage_t, ahrs.altitude_press), 0, NULL, 1.0f, 0.0f },
	{ "altitude_kalman", LOG_TYPE_F32, LOG_UNIT_M, offsetof(DataPackage_t, ahrs.altitude_kalman), 0, NULL, 1.0f, 0.0f },
	{ "ascent_rate_kalman", LOG_TYPE_F32, LOG_UNIT_MPS, offsetof(DataPackage_t, ahrs.ascent_rate_kalman), 0, NULL, 1.0f, 0.0f },
	{ "tilt", LOG_TYPE_U8, LOG_UNIT_DEG, offsetof(DataPackage_t, ahrs.tilt), 0, NULL, 1.0f, 0.0f },
	{ "q0", LOG_TYPE_F32, LOG_UNIT_NONE, offsetof(DataPackage_t, ahrs.q0), 0, NULL, 1.0f, 0.0f },
	{ "q1", LOG_TYPE_F32, LOG_UNIT_NONE, offsetof(DataPackage_t, ahrs.q1), 0, NULL, 1.0f, 0.0f },
	{ "q2", LOG_TYPE_F32, LOG_UNIT_NONE, offsetof(DataPackage_t, ahrs.q2), 0, NULL, 1.0f, 0.0f },
	{ "q3", LOG_TYPE_F32, LOG_UNIT_NONE, offsetof(DataPackage_t, ahrs.q3), 0, NULL, 1.0f, 0.0f },
	{ "flightstate", LOG_TYPE_U8, LOG_UNIT_RAW, offsetof(DataPackage_t, flightstate), 0, NULL, 1.0f, 0.0f },
	{ "ign1_cont", LOG_TYPE_U8, LOG_UNIT_BOOL, 0, 1, LogFields_set_ign_ign1_cont, 1.0f, 0.0f },
	{ "ign2_cont", LOG_TYPE_U8, LOG_UNIT_BOOL, 0, 1, LogFields_set_ign_ign2_cont, 1.0f, 0.0f },
	{ "ign3_cont", LOG_TYPE_U8, LOG_UNIT_BOOL, 0, 1, LogFields_set_ign_ign3_cont, 1.0f, 0.0f },
	{ "ign4_cont", LOG_TYPE_U8, LOG_UNIT_BOOL, 0, 1, LogFields_set_ign_ign4_cont, 1.0f, 0.0f },
	{ "ign1_state", LOG_TYPE_U8, LOG_UNIT_BOOL, 0, 1, LogFields_set_ign_ign1_state, 1.0f, 0.0f },
	{ "ign2_state", LOG_TYPE_U8, LOG_UNIT_BOOL, 0, 1, LogFields_set_ign_ign2_state, 1.0f, 0.0f },
	{ "ign3_state", LOG_TYPE_U8, LOG_UNIT_BOOL, 0, 1, LogFields_set_ign_ign3_state, 1.0f, 0.0f },
	{ "ign4_state", LOG_TYPE_U8, LOG_UNIT_BOOL, 0, 1, LogFields_set_ign_ign4_state, 1.0f, 0.0f },
	{ "vbat_mV", LOG_TYPE_U16, LOG_UNIT_MV, offsetof(DataPackage_t, vbat_mV), 0, NULL, 1.0f, 0.0f },
	{ "servo_1", LOG_TYPE_I8, LOG_UNIT_PERCENT, offsetof(DataPackage_t, servo.servo_1), 0, NULL, 1.0f, 0.0f },
	{ "servo_2", LOG_TYPE_I8, LOG_UNIT_PERCENT, offsetof(DataPackage_t, servo.servo_2), 0, NULL, 1.0f, 0.0f },
	{ "servo_3", LOG_TYPE_I8, LOG_UNIT_PERCENT, offsetof(DataPackage_t, servo.servo_3), 0, NULL, 1.0f, 0.0f },
	{ "servo_4", LOG_TYPE_I8, LOG_UNIT_PERCENT, offsetof(DataPackage_t, servo.servo_4), 0, NULL, 1.0f, 0.0f },
	{ "servo_en", LOG_TYPE_U8, LOG_UNIT_BOOL, offsetof(DataPackage_t, servo.servo_en), 0, NULL, 1.0f, 0.0f },
};
