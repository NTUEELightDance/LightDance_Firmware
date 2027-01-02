#pragma once

#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    UPLOAD_IDLE, // nothing since boot
    UPLOAD_RUNNING,
    UPLOAD_DONE,
    UPLOAD_FAILED,
} upload_state_t;

typedef struct {
    upload_state_t state;
    uint64_t received; // bytes checked so far
    uint64_t total;    // file size from the header, 0 until the header arrives
    const char* error; // for programs, e.g. "BAD_FORMAT"; NULL unless UPLOAD_FAILED
    const char* msg;   // for people; NULL unless UPLOAD_FAILED
} upload_status_t;

// Downloads pattern.dat from an http:// url in a background task, checking it against
// PT_Format_v2.0.0 as it arrives. Only one download runs at a time.
//
// ESP_ERR_INVALID_STATE: a download is already running
// ESP_ERR_NO_MEM:        could not start the task
esp_err_t upload_start(const char* url);

void upload_get_status(upload_status_t* status);

#ifdef __cplusplus
}
#endif
