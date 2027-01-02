#include "pattern.h"

static uint32_t read_u32(const uint8_t* p) {
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t read_u16(const uint8_t* p) {
    return p[0] | (p[1] << 8);
}

uint32_t pattern_crc32(uint32_t crc, const void* data, size_t len) {
    // Reflected polynomial 0x04C11DB7, processed 4 bits at a time.
    static const uint32_t table[16] = {
        0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4,
        0x4DB26158, 0x5005713C, 0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C,
        0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C,
    };
    const uint8_t* p = data;

    crc = ~crc;
    while (len--) {
        crc ^= *p++;
        crc = (crc >> 4) ^ table[crc & 0x0F];
        crc = (crc >> 4) ^ table[crc & 0x0F];
    }
    return ~crc;
}

const char* pattern_check_header(const uint8_t header[PATTERN_HEADER_SIZE], pattern_info_t* info) {
    if (header[0] != 'L' || header[1] != 'D' || header[2] != 'P' || header[3] != 'T')
        return "bad magic";
    if (header[4] != 2)
        return "unsupported version";
    if (header[6] != 0 || header[7] != 0)
        return "reserved bytes are not zero";
    if (read_u32(header + 76) != pattern_crc32(0, header, 76))
        return "header CRC mismatch";

    uint32_t pixels = 0;
    for (int i = 0; i < PATTERN_OF_CHANNELS; i++) {
        uint8_t flag = header[20 + i];
        if (flag > 1)
            return "OF flag is not 0 or 1";
        pixels += flag;
    }
    for (int i = 0; i < PATTERN_STRIPS; i++) {
        uint16_t leds = read_u16(header + 60 + 2 * i);
        if (leds > PATTERN_MAX_LEDS_PER_STRIP)
            return "too many LEDs on a strip";
        pixels += leds;
    }

    info->frame_count = read_u32(header + 8);
    info->frame_size = read_u32(header + 12);
    info->duration_ms = read_u32(header + 16);

    if (info->frame_count == 0)
        return "no frames";
    if (info->frame_size != 9 + 3 * pixels)
        return "frame_size does not match the channels";

    info->file_size =
        PATTERN_HEADER_SIZE + (uint64_t)info->frame_count * (uint64_t)info->frame_size;
    return NULL;
}

const char* pattern_check_frame(const pattern_info_t* info, pattern_frames_t* frames,
                                const uint8_t* frame) {
    uint32_t size = info->frame_size;

    if (read_u32(frame + size - 4) != pattern_crc32(0, frame, size - 4))
        return "frame CRC mismatch";

    uint32_t timestamp_ms = read_u32(frame);
    uint8_t fade = frame[4];

    if (frames->frames_checked == 0 ? timestamp_ms != 0 : timestamp_ms <= frames->last_timestamp_ms)
        return "timestamps must start at 0 and increase";
    if (timestamp_ms >= info->duration_ms)
        return "frame starts after duration_ms";
    if (fade > 1)
        return "fade is not 0 or 1";
    if (frames->frames_checked == info->frame_count - 1 && fade != 0)
        return "last frame has fade 1";

    frames->frames_checked++;
    frames->last_timestamp_ms = timestamp_ms;
    return NULL;
}
