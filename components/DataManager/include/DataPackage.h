#pragma once

#include <stdint.h>

/**
 * @brief One measurement log sample (flash log, 100 Hz), packed, little-endian.
 *
 * This struct is the only description of the log layout. The log schema written
 * at the start of every log (LogSchema.c) is generated from it by
 * helpers/gen_log_schema.py, which runs before every PlatformIO build and writes
 * LogFields.inc. Do not edit LogFields.inc.
 *
 * Every member ends with one standard comment, one member per line:
 *
 *     type member;   (Doxygen member comment)  @log name=<column> unit=<unit> mul=<number> offset=<number>  Description.
 *     type member;   (Doxygen member comment)  @nolog  Description.
 *
 * - name:   CSV column name; identifier, at most 19 characters, unique.
 * - unit:   none raw bool count 0.1ms g dps deg m m/s Pa degC mV %
 * - mul, offset: decoded value = raw * mul - offset.
 * - All four keys are mandatory, in this order, followed by a description.
 * - @nolog: member is not logged (padding, reserved bytes).
 *
 * Allowed member types: int8_t, uint8_t, int16_t, uint16_t, int32_t, uint32_t,
 * float, double, bit-fields of the integer types, nested packed structs, and
 * arrays (only with @nolog). No #if inside the struct.
 *
 * Changing the layout changes the log format: the web and SD decoders read the
 * schema from the log, so they need no change, but update the expected blob
 * length and CRC in test/test_logschema.
 */
typedef struct __attribute__((__packed__)){
	uint32_t sys_time;                 /*!< @log name=sys_time           unit=0.1ms mul=1 offset=0  System time. */

	struct __attribute__((__packed__)){
		float accX;                    /*!< @log name=accX               unit=g     mul=1 offset=0  Acceleration along the X-axis. */
		float accY;                    /*!< @log name=accY               unit=g     mul=1 offset=0  Acceleration along the Y-axis. */
		float accZ;                    /*!< @log name=accZ               unit=g     mul=1 offset=0  Acceleration along the Z-axis. */

		float gyroX;                   /*!< @log name=gyroX              unit=dps   mul=1 offset=0  Angular velocity around the X-axis. */
		float gyroY;                   /*!< @log name=gyroY              unit=dps   mul=1 offset=0  Angular velocity around the Y-axis. */
		float gyroZ;                   /*!< @log name=gyroZ              unit=dps   mul=1 offset=0  Angular velocity around the Z-axis. */

		float magX;                    /*!< @log name=magX               unit=raw   mul=1 offset=0  Magnetic field strength along the X-axis. */
		float magY;                    /*!< @log name=magY               unit=raw   mul=1 offset=0  Magnetic field strength along the Y-axis. */
		float magZ;                    /*!< @log name=magZ               unit=raw   mul=1 offset=0  Magnetic field strength along the Z-axis. */

		float accHX;                   /*!< @log name=accHX              unit=g     mul=1 offset=0  Acceleration along the X-axis (high range). */
		float accHY;                   /*!< @log name=accHY              unit=g     mul=1 offset=0  Acceleration along the Y-axis (high range). */
		float accHZ;                   /*!< @log name=accHZ              unit=g     mul=1 offset=0  Acceleration along the Z-axis (high range). */

		float pressure;                /*!< @log name=pressure           unit=Pa    mul=1 offset=0  Barometric pressure. */
		int8_t temp;                   /*!< @log name=temp               unit=degC  mul=1 offset=0  Temperature. */

		float latitude;                /*!< @log name=latitude           unit=deg   mul=1 offset=0  Latitude. */
		float longitude;               /*!< @log name=longitude          unit=deg   mul=1 offset=0  Longitude. */
		float altitude_gnss;           /*!< @log name=altitude_gnss      unit=m     mul=1 offset=0  Altitude from GNSS. */
		uint8_t gnss_sats : 6;         /*!< @log name=gnss_sats          unit=count mul=1 offset=0  GNSS satellites in use (0-63). */
		uint8_t gnss_fix : 2;          /*!< @log name=gnss_fix           unit=raw   mul=1 offset=0  GNSS fix type (0 = no fix). */
	} sensors;                         /*!< Sensor readings. */

	struct __attribute__((__packed__)){
		float altitude_press;          /*!< @log name=altitude_press     unit=m     mul=1 offset=0  Altitude derived from pressure. */
		float altitude_kalman;         /*!< @log name=altitude_kalman    unit=m     mul=1 offset=0  Altitude, Kalman filter. */
		float ascent_rate_kalman;      /*!< @log name=ascent_rate_kalman unit=m/s   mul=1 offset=0  Ascent rate, Kalman filter. */
		uint8_t tilt;                  /*!< @log name=tilt               unit=deg   mul=1 offset=0  Tilt from vertical. */

		float q0;                      /*!< @log name=q0                 unit=none  mul=1 offset=0  Orientation quaternion, component 0. */
		float q1;                      /*!< @log name=q1                 unit=none  mul=1 offset=0  Orientation quaternion, component 1. */
		float q2;                      /*!< @log name=q2                 unit=none  mul=1 offset=0  Orientation quaternion, component 2. */
		float q3;                      /*!< @log name=q3                 unit=none  mul=1 offset=0  Orientation quaternion, component 3. */
	} ahrs;                            /*!< Attitude and heading reference system (AHRS) data. */

	uint8_t flightstate;               /*!< @log name=flightstate        unit=raw   mul=1 offset=0  Flight state (flightstate_t). */

	struct __attribute__((__packed__)){
		uint8_t ign1_cont : 1;         /*!< @log name=ign1_cont          unit=bool  mul=1 offset=0  IGN1 continuity flag. */
		uint8_t ign2_cont : 1;         /*!< @log name=ign2_cont          unit=bool  mul=1 offset=0  IGN2 continuity flag. */
		uint8_t ign3_cont : 1;         /*!< @log name=ign3_cont          unit=bool  mul=1 offset=0  IGN3 continuity flag. */
		uint8_t ign4_cont : 1;         /*!< @log name=ign4_cont          unit=bool  mul=1 offset=0  IGN4 continuity flag. */

		uint8_t ign1_state : 1;        /*!< @log name=ign1_state         unit=bool  mul=1 offset=0  IGN1 state flag. */
		uint8_t ign2_state : 1;        /*!< @log name=ign2_state         unit=bool  mul=1 offset=0  IGN2 state flag. */
		uint8_t ign3_state : 1;        /*!< @log name=ign3_state         unit=bool  mul=1 offset=0  IGN3 state flag. */
		uint8_t ign4_state : 1;        /*!< @log name=ign4_state         unit=bool  mul=1 offset=0  IGN4 state flag. */
	} ign;                             /*!< Ignition system information. */

	uint16_t vbat_mV;                  /*!< @log name=vbat_mV            unit=mV    mul=1 offset=0  Battery voltage. */

	struct __attribute__((__packed__)){
		int8_t servo_1;                /*!< @log name=servo_1            unit=%     mul=1 offset=0  Position of servo 1. */
		int8_t servo_2;                /*!< @log name=servo_2            unit=%     mul=1 offset=0  Position of servo 2. */
		int8_t servo_3;                /*!< @log name=servo_3            unit=%     mul=1 offset=0  Position of servo 3. */
		int8_t servo_4;                /*!< @log name=servo_4            unit=%     mul=1 offset=0  Position of servo 4. */
		uint8_t servo_en;              /*!< @log name=servo_en           unit=bool  mul=1 offset=0  Servo enable flag. */
	} servo;                           /*!< Servo status information. */

	uint8_t blank[4];                  /*!< @nolog  Reserved, keeps the sample at 112 bytes. */
} DataPackage_t;

_Static_assert(sizeof(DataPackage_t) == 112, "DataPackage_t size changed: this changes the log format");
