#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "esp_err.h"

#include "LogSchema.h"
#include "LogInfo.h"

_Static_assert(sizeof(log_info_frame_t) == 103, "log_info_frame_t size changed: update the layout in LogInfo.h");
_Static_assert(sizeof(log_info_frame_t) <= LOG_SCHEMA_MAX_PAYLOAD, "log_info_frame_t must fit one SimpleFS packet");

/* Copy at most size bytes of src (NULL = empty) into a zeroed field. */
static void LogInfo_copyText(char *dst, size_t size, const char *src){
	size_t n = 0;

	if(src == NULL){
		return;
	}
	while(n < size && src[n] != '\0'){
		n++;
	}
	memcpy(dst, src, n);
}

esp_err_t LogInfo_build(uint8_t *buf, uint16_t buf_size, const log_info_src_t *src, uint16_t *len){
	log_info_frame_t frame;

	if(buf == NULL || src == NULL || len == NULL || buf_size < sizeof(frame)){
		return ESP_ERR_INVALID_ARG;
	}

	memset(&frame, 0, sizeof(frame));
	frame.magic = LOG_INFO_MAGIC;
	frame.version = LOG_INFO_VERSION;
	frame.flags = src->dirty ? LOG_INFO_FLAG_DIRTY : 0u;
	LogInfo_copyText(frame.git_hash, sizeof(frame.git_hash), src->git_hash);
	LogInfo_copyText(frame.build_date, sizeof(frame.build_date), src->build_date);
	LogInfo_copyText(frame.build_host, sizeof(frame.build_host), src->build_host);

	memcpy(buf, &frame, sizeof(frame));
	*len = (uint16_t)sizeof(frame);
	return ESP_OK;
}
