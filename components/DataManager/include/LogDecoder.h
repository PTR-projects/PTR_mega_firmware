#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "LogSchema.h"

/**
 * @brief Decoder for the measurement log (SimpleFS frames).
 *
 * Feed it the payload of every schema frame (preamble SFS_HEADER_SCHEMA) with
 * LogDecoder_acceptSchemaFrame() and turn every sample frame (SFS_HEADER_PRE)
 * into a CSV line with LogDecoder_csvLine(). The field list comes from the
 * schema stored in the log, so logs written by any firmware version decode
 * correctly. Samples that arrive before a complete schema cannot be decoded.
 *
 * Output format: columns separated by ';', line ends with '\n'. Integer columns
 * with scale 1 and offset 0 print as integers, everything else as %.6g of
 * meas * scale - offset.
 *
 * The decoder keeps no global state; all of it lives in log_decoder_t
 * (about 4.4 KB, so keep it static, not on a task stack).
 */

/** @brief One decoded column, as read from a schema blob. */
typedef struct {
	char name[LOG_SCHEMA_NAME_MAX + 1];
	uint8_t type;
	uint8_t unit;
	uint8_t bit_off;
	uint8_t bit_len;
	uint8_t advance;
	float scale;
	float offset;
} log_decoder_field_t;

/** @brief Decoder state. Initialise with LogDecoder_init(). */
typedef struct {
	log_decoder_field_t fields[LOG_SCHEMA_MAX_FIELDS];
	uint16_t field_count;
	uint16_t sample_bytes;

	/* Schema assembly from chunks. */
	uint8_t asm_blob[LOG_SCHEMA_BLOB_MAX];
	uint16_t asm_filled;
	uint16_t asm_blob_bytes;
	uint16_t asm_blob_crc;
	uint16_t asm_field_count;
	uint16_t asm_sample_bytes;
	uint8_t asm_chunk_count;
	uint8_t asm_next;
	bool asm_active;
} log_decoder_t;

/**
 * @brief Reset the decoder: no schema installed.
 */
void LogDecoder_init(log_decoder_t *dec);

/**
 * @brief Take one schema frame payload.
 * Chunk 0 starts a new schema. When the last chunk arrives and the blob passes
 * every check, the new schema replaces the installed one. A partial or rejected
 * schema never changes the installed one.
 * @return ESP_OK when the frame was taken (the schema may still be incomplete).
 * @return ESP_ERR_INVALID_ARG for a NULL argument.
 * @return ESP_FAIL when the frame or the finished schema was rejected.
 */
esp_err_t LogDecoder_acceptSchemaFrame(log_decoder_t *dec, const uint8_t *payload, uint16_t len);

/** @brief true when a schema read from the log is installed. */
bool LogDecoder_hasSchema(const log_decoder_t *dec);

/** @brief Number of columns of the installed layout. */
uint16_t LogDecoder_fieldCount(const log_decoder_t *dec);

/**
 * @brief Write the CSV header line (column names) into buf, NUL-terminated.
 * @return Characters written without the NUL, or -1 if no schema is installed
 *         or buf is too small.
 */
int LogDecoder_csvHeader(const log_decoder_t *dec, char *buf, size_t size);

/**
 * @brief Decode one sample into a CSV line in buf, NUL-terminated.
 * @param sample Sample frame payload.
 * @param len    Bytes available in sample.
 * @return Characters written without the NUL, or -1 if no schema is installed,
 *         the sample is too short or buf is too small.
 */
int LogDecoder_csvLine(const log_decoder_t *dec, const uint8_t *sample, uint16_t len, char *buf, size_t size);
