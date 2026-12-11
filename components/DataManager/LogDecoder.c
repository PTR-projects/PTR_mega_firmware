#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_err.h"

#include "LogSchema.h"
#include "LogDecoder.h"

static const char *TAG = "LogDecoder";

//----- Private helpers ----------

static void LogDecoder_resetAssembly(log_decoder_t *dec){
	dec->asm_active = false;
	dec->asm_filled = 0;
	dec->asm_next = 0;
}

static float LogDecoder_float16(uint16_t bits){
	uint16_t exp = (bits >> 10) & 0x1Fu;
	uint16_t frac = bits & 0x03FFu;
	float magnitude;
	float sign = (bits & 0x8000u) ? -1.0f : 1.0f;

	if(exp == 0){
		magnitude = ldexpf((float)frac / 1024.0f, -14);
	} else if(exp == 31){
		magnitude = ldexpf(1.0f, 128);
	} else {
		magnitude = ldexpf(1.0f + (float)frac / 1024.0f, (int)exp - 15);
	}

	return sign * magnitude;
}

/**
 * @brief Walk the assembled blob. With fill false it only validates; with
 * fill true it writes dec->fields. Install calls it twice, so a blob that
 * fails halfway never touches the installed fields.
 */
static bool LogDecoder_walkBlob(log_decoder_t *dec, bool fill){
	uint16_t pos = 0;
	uint16_t cursor = 0;

	if(dec->asm_field_count == 0 || dec->asm_field_count > LOG_SCHEMA_MAX_FIELDS){
		return false;
	}
	if(dec->asm_sample_bytes == 0 || dec->asm_sample_bytes > LOG_SCHEMA_MAX_PAYLOAD){
		return false;
	}

	for(uint16_t i = 0; i < dec->asm_field_count; i++){
		log_decoder_field_t field;
		uint8_t name_len;
		uint8_t size;

		if(pos >= dec->asm_blob_bytes){
			return false;
		}
		name_len = dec->asm_blob[pos++];
		if(name_len < 1 || name_len > LOG_SCHEMA_NAME_MAX){
			return false;
		}
		if((uint32_t)pos + name_len + 5u + 8u > dec->asm_blob_bytes){
			return false;
		}

		memcpy(field.name, &dec->asm_blob[pos], name_len);
		field.name[name_len] = '\0';
		pos = (uint16_t)(pos + name_len);

		field.type = dec->asm_blob[pos++];
		field.unit = dec->asm_blob[pos++];
		field.bit_off = dec->asm_blob[pos++];
		field.bit_len = dec->asm_blob[pos++];
		field.advance = dec->asm_blob[pos++];
		memcpy(&field.scale, &dec->asm_blob[pos], sizeof(float));
		pos = (uint16_t)(pos + sizeof(float));
		memcpy(&field.offset, &dec->asm_blob[pos], sizeof(float));
		pos = (uint16_t)(pos + sizeof(float));

		size = LogSchema_typeSize(field.type);
		if(size == 0){
			return false;
		}
		if(field.bit_len != 0 &&
				((uint16_t)field.bit_off + field.bit_len) > ((uint16_t)size * 8u)){
			return false;
		}
		if((uint32_t)cursor + size > dec->asm_sample_bytes){
			return false;
		}
		cursor = (uint16_t)(cursor + field.advance);
		if(cursor > dec->asm_sample_bytes){
			return false;
		}

		if(fill){
			dec->fields[i] = field;
		}
	}

	return pos == dec->asm_blob_bytes;
}

static bool LogDecoder_installSchema(log_decoder_t *dec){
	if(!LogDecoder_walkBlob(dec, false)){
		return false;
	}
	(void)LogDecoder_walkBlob(dec, true);
	dec->field_count = dec->asm_field_count;
	dec->sample_bytes = dec->asm_sample_bytes;
	return true;
}

static bool LogDecoder_readMeas(const uint8_t *sample, uint16_t len, uint16_t cursor,
		const log_decoder_field_t *field, double *meas){
	uint8_t size = LogSchema_typeSize(field->type);
	const uint8_t *p;

	if(size == 0 || (uint32_t)cursor + size > len){
		return false;
	}

	p = sample + cursor;
	if(field->bit_len != 0){
		uint64_t word = 0;
		uint64_t mask;
		for(uint8_t i = 0; i < size; i++){
			word |= ((uint64_t)p[i]) << (8u * i);
		}
		mask = (field->bit_len >= 64) ? UINT64_MAX : ((1ULL << field->bit_len) - 1ULL);
		word = (word >> field->bit_off) & mask;
		*meas = (double)word;
		return true;
	}

	switch(field->type){
	case LOG_TYPE_I8: {
		int8_t v;
		memcpy(&v, p, sizeof(v));
		*meas = v;
		break;
	}
	case LOG_TYPE_U8: {
		uint8_t v;
		memcpy(&v, p, sizeof(v));
		*meas = v;
		break;
	}
	case LOG_TYPE_I16: {
		int16_t v;
		memcpy(&v, p, sizeof(v));
		*meas = v;
		break;
	}
	case LOG_TYPE_U16: {
		uint16_t v;
		memcpy(&v, p, sizeof(v));
		*meas = v;
		break;
	}
	case LOG_TYPE_I32: {
		int32_t v;
		memcpy(&v, p, sizeof(v));
		*meas = v;
		break;
	}
	case LOG_TYPE_U32: {
		uint32_t v;
		memcpy(&v, p, sizeof(v));
		*meas = v;
		break;
	}
	case LOG_TYPE_F16: {
		uint16_t v;
		memcpy(&v, p, sizeof(v));
		*meas = LogDecoder_float16(v);
		break;
	}
	case LOG_TYPE_F32: {
		float v;
		memcpy(&v, p, sizeof(v));
		*meas = v;
		break;
	}
	case LOG_TYPE_F64: {
		double v;
		memcpy(&v, p, sizeof(v));
		*meas = v;
		break;
	}
	default:
		return false;
	}
	return true;
}

/* Append formatted text at buf[*pos]; false (and nothing kept) if it does not fit. */
static bool LogDecoder_append(char *buf, size_t size, size_t *pos, const char *fmt, ...){
	va_list args;
	int n;

	if(*pos >= size){
		return false;
	}
	va_start(args, fmt);
	n = vsnprintf(buf + *pos, size - *pos, fmt, args);
	va_end(args);
	if(n < 0 || (size_t)n >= size - *pos){
		buf[*pos] = '\0';
		return false;
	}
	*pos += (size_t)n;
	return true;
}

static bool LogDecoder_printMeas(char *buf, size_t size, size_t *pos,
		const log_decoder_field_t *field, double meas){
	bool is_float = (field->type == LOG_TYPE_F16 || field->type == LOG_TYPE_F32 || field->type == LOG_TYPE_F64);
	double value = meas * (double)field->scale - (double)field->offset;

	if(!is_float && field->scale == 1.0f && field->offset == 0.0f){
		if(field->type == LOG_TYPE_I8 || field->type == LOG_TYPE_I16 || field->type == LOG_TYPE_I32){
			return LogDecoder_append(buf, size, pos, "%ld", (long)meas);
		}
		return LogDecoder_append(buf, size, pos, "%lu", (unsigned long)meas);
	}

	return LogDecoder_append(buf, size, pos, "%.6g", value);
}


//----- Public API ----------

void LogDecoder_init(log_decoder_t *dec){
	if(dec == NULL){
		return;
	}
	memset(dec, 0, sizeof(*dec));
}

esp_err_t LogDecoder_acceptSchemaFrame(log_decoder_t *dec, const uint8_t *payload, uint16_t len){
	log_schema_chunk_hdr_t hdr;
	uint32_t blob_offset;
	uint16_t slice;

	if(dec == NULL || payload == NULL){
		return ESP_ERR_INVALID_ARG;
	}
	if(len < sizeof(hdr)){
		return ESP_FAIL;
	}

	memcpy(&hdr, payload, sizeof(hdr));
	if(hdr.magic != LOG_SCHEMA_MAGIC){
		return ESP_FAIL;
	}
	if(hdr.version != LOG_SCHEMA_VERSION || hdr.flags != LOG_SCHEMA_FLAG_LE){
		ESP_LOGW(TAG, "Ignoring schema version %u flags 0x%02X", hdr.version, hdr.flags);
		LogDecoder_resetAssembly(dec);
		return ESP_FAIL;
	}
	if(hdr.chunk_count == 0 || hdr.chunk_index >= hdr.chunk_count){
		LogDecoder_resetAssembly(dec);
		return ESP_FAIL;
	}

	if(hdr.chunk_index == 0){
		LogDecoder_resetAssembly(dec);
		dec->asm_active = true;
		dec->asm_chunk_count = hdr.chunk_count;
		dec->asm_blob_bytes = hdr.blob_bytes;
		dec->asm_blob_crc = hdr.blob_crc;
		dec->asm_field_count = hdr.field_count;
		dec->asm_sample_bytes = hdr.sample_bytes;
		dec->asm_next = 0;
	}

	if(!dec->asm_active ||
			hdr.chunk_index != dec->asm_next ||
			hdr.chunk_count != dec->asm_chunk_count ||
			hdr.blob_bytes != dec->asm_blob_bytes ||
			hdr.blob_crc != dec->asm_blob_crc ||
			hdr.field_count != dec->asm_field_count ||
			hdr.sample_bytes != dec->asm_sample_bytes){
		LogDecoder_resetAssembly(dec);
		return ESP_FAIL;
	}

	blob_offset = (uint32_t)hdr.chunk_index * LOG_SCHEMA_SLICE;
	if(blob_offset >= hdr.blob_bytes || hdr.blob_bytes > LOG_SCHEMA_BLOB_MAX){
		LogDecoder_resetAssembly(dec);
		return ESP_FAIL;
	}

	slice = (uint16_t)(hdr.blob_bytes - blob_offset);
	if(slice > LOG_SCHEMA_SLICE){
		slice = LOG_SCHEMA_SLICE;
	}
	if((uint32_t)sizeof(hdr) + slice > len){
		LogDecoder_resetAssembly(dec);
		return ESP_FAIL;
	}
	if((uint32_t)dec->asm_filled + slice > hdr.blob_bytes){
		LogDecoder_resetAssembly(dec);
		return ESP_FAIL;
	}

	memcpy(&dec->asm_blob[dec->asm_filled], payload + sizeof(hdr), slice);
	dec->asm_filled = (uint16_t)(dec->asm_filled + slice);
	dec->asm_next++;

	if(dec->asm_next != dec->asm_chunk_count){
		return ESP_OK;
	}
	if(dec->asm_filled != dec->asm_blob_bytes ||
			LogSchema_crc16(dec->asm_blob, dec->asm_filled) != dec->asm_blob_crc ||
			!LogDecoder_installSchema(dec)){
		ESP_LOGW(TAG, "Schema rejected");
		LogDecoder_resetAssembly(dec);
		return ESP_FAIL;
	}

	ESP_LOGI(TAG, "Schema installed: %u fields", dec->field_count);
	LogDecoder_resetAssembly(dec);
	return ESP_OK;
}

bool LogDecoder_hasSchema(const log_decoder_t *dec){
	return dec != NULL && dec->field_count > 0;
}

uint16_t LogDecoder_fieldCount(const log_decoder_t *dec){
	return dec != NULL ? dec->field_count : 0;
}

int LogDecoder_csvHeader(const log_decoder_t *dec, char *buf, size_t size){
	size_t pos = 0;

	if(dec == NULL || buf == NULL || size == 0){
		return -1;
	}
	buf[0] = '\0';
	if(dec->field_count == 0){
		return -1;
	}
	for(uint16_t i = 0; i < dec->field_count; i++){
		if(!LogDecoder_append(buf, size, &pos, "%s%s", (i > 0) ? ";" : "", dec->fields[i].name)){
			return -1;
		}
	}
	if(!LogDecoder_append(buf, size, &pos, "\n")){
		return -1;
	}
	return (int)pos;
}

int LogDecoder_csvLine(const log_decoder_t *dec, const uint8_t *sample, uint16_t len, char *buf, size_t size){
	uint16_t cursor = 0;
	size_t pos = 0;

	if(dec == NULL || sample == NULL || buf == NULL || size == 0){
		return -1;
	}
	buf[0] = '\0';
	if(dec->field_count == 0){
		return -1;
	}
	for(uint16_t i = 0; i < dec->field_count; i++){
		double meas = 0;

		if(!LogDecoder_readMeas(sample, len, cursor, &dec->fields[i], &meas)){
			buf[0] = '\0';
			return -1;
		}
		if(i > 0 && !LogDecoder_append(buf, size, &pos, ";")){
			buf[0] = '\0';
			return -1;
		}
		if(!LogDecoder_printMeas(buf, size, &pos, &dec->fields[i], meas)){
			buf[0] = '\0';
			return -1;
		}
		cursor = (uint16_t)(cursor + dec->fields[i].advance);
	}
	if(!LogDecoder_append(buf, size, &pos, "\n")){
		buf[0] = '\0';
		return -1;
	}
	return (int)pos;
}
