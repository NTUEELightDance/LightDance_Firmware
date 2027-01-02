#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Checks for pattern.dat, as defined in PT_Format_v2.0.0.

#define PATTERN_HEADER_SIZE 80
#define PATTERN_OF_CHANNELS 40
#define PATTERN_STRIPS 8
#define PATTERN_MAX_LEDS_PER_STRIP 300

typedef struct {
    uint32_t frame_count; // N
    uint32_t frame_size;  // S = 9 + 3P
    uint32_t duration_ms;
    uint64_t file_size; // 80 + N * S
} pattern_info_t;

// Tracks the rules that span frames: timestamps start at 0 and increase, and the last frame has
// fade 0. Start with all zeros.
typedef struct {
    uint32_t frames_checked;
    uint32_t last_timestamp_ms;
} pattern_frames_t;

// CRC-32/ISO-HDLC. Start with crc = 0 and pass the result back in to continue over more data.
uint32_t pattern_crc32(uint32_t crc, const void* data, size_t len);

// Returns NULL if the header is valid and fills info, otherwise a short reason.
const char* pattern_check_header(const uint8_t header[PATTERN_HEADER_SIZE], pattern_info_t* info);

// Checks frame number frames->frames_checked, which is info->frame_size bytes long. Returns NULL if
// it is valid, otherwise a short reason.
const char* pattern_check_frame(const pattern_info_t* info, pattern_frames_t* frames,
                                const uint8_t* frame);

#ifdef __cplusplus
}
#endif
