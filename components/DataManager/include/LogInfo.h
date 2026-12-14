#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

/**
 * @brief Build information frame of the measurement log.
 *
 * Written once per logging session, after the schema frames, as one SimpleFS
 * packet with the same preamble as the schema (SFS_HEADER_SCHEMA, 0xAA56).
 * Readers tell the two apart by the magic in the first 4 bytes:
 * LOG_SCHEMA_MAGIC 'PTL1' for schema chunks, LOG_INFO_MAGIC 'PTI1' for this
 * frame. The firmware's own CSV decoders (web UI, SD export) skip it by magic;
 * it is there for anyone reading meas.bin.
 *
 * Payload (packed, little-endian), zero-padded to the 122-byte SimpleFS payload.
 * Text fields are ASCII, NUL-padded, and not NUL-terminated when full.
 *
 *   payload  packet  size  field
 *     0        4      4    magic        LOG_INFO_MAGIC ("PTI1")
 *     4        8      1    version      LOG_INFO_VERSION
 *     5        9      1    flags        LOG_INFO_FLAG_*
 *     6       10     40    git_hash     full commit hash (hex)
 *    46       50     25    build_date   "2026-12-11T17:48:05+01:00"
 *    71       75     32    build_host   computer that built the firmware
 *   103      107     19    (zero)       free for later versions
 *
 * "packet" is the offset in the 128-byte SimpleFS packet (4-byte header first).
 */

#define LOG_INFO_MAGIC          0x31495450u  /*!< Bytes 'P''T''I''1' on the wire. */
#define LOG_INFO_VERSION        1u
#define LOG_INFO_FLAG_DIRTY     0x01u        /*!< Built with uncommitted changes. */
#define LOG_INFO_GIT_HASH_LEN   40u
#define LOG_INFO_DATE_LEN       25u
#define LOG_INFO_HOST_LEN       32u

typedef struct __attribute__((__packed__)) {
	uint32_t magic;
	uint8_t version;
	uint8_t flags;
	char git_hash[LOG_INFO_GIT_HASH_LEN];
	char build_date[LOG_INFO_DATE_LEN];
	char build_host[LOG_INFO_HOST_LEN];
} log_info_frame_t;

/** @brief What goes into the frame. Longer strings are cut to their field. */
typedef struct {
	const char *git_hash;	/*!< Full commit hash. */
	bool dirty;				/*!< Built with uncommitted changes. */
	const char *build_date;	/*!< Build time, ISO 8601. */
	const char *build_host;	/*!< Computer name. */
} log_info_src_t;

/**
 * @brief Fill buf with an info frame.
 * @param[out] len Frame length, for Storage_writeHeader().
 * @return ESP_OK, or ESP_ERR_INVALID_ARG for NULL arguments or a short buf.
 */
esp_err_t LogInfo_build(uint8_t *buf, uint16_t buf_size, const log_info_src_t *src, uint16_t *len);
