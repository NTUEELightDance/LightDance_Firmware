#include "pattern_file_reader.h"
#include "esp_log.h"
#include <inttypes.h>
#include <limits.h>

//======================== Variables ========================//

enum { FILE_HEADER_SIZE = 80 };
enum {
    MAGIC_OFFSET = 0,
    VERSION_OFFSET = 4,
    RESERVED_OFFSET = 6,
    FRAME_COUNT_OFFSET = 8,
    FRAME_SIZE_OFFSET = 12,
    DUR_TIME_OFFSET = 16,
    OF_CH_OFFSET = 20,
    STRIP_CH_OFFSET = 60,
    CRC_OFFSET = 76
};

static const char* HEADER_READER_TAG = "HEADER_READER";
static const char* FRAME_READER_TAG = "FRAME_READER";

static const uint8_t expected_magic[4] = {0x4C, 0x44, 0x50, 0x54};
static const uint8_t expected_major_version = 2;
static const uint8_t expected_minor_version = 0;

static const grb_t COLOR_OFF = {0, 0, 0};

//=================== CRC helper function ===================//

static inline void crc_compute_u8(uint32_t* crc, const uint8_t val) {
    uint32_t c = *crc ^ (uint32_t)val;
    for (int bit = 0; bit < 8; ++bit) {
        c = (c & 1U) ? ((c >> 1) ^ 0xEDB88320U) : (c >> 1);
    }
    *crc = c;
}

static inline void crc_compute_u16(uint32_t* crc, const uint16_t val) {
    crc_compute_u8(crc, (uint8_t)(val & 0xFFU));
    crc_compute_u8(crc, (uint8_t)((val >> 8) & 0xFFU));
}

static inline void crc_compute_u32(uint32_t* crc, const uint32_t val) {
    crc_compute_u8(crc, (uint8_t)(val & 0xFFU));
    crc_compute_u8(crc, (uint8_t)((val >> 8) & 0xFFU));
    crc_compute_u8(crc, (uint8_t)((val >> 16) & 0xFFU));
    crc_compute_u8(crc, (uint8_t)((val >> 24) & 0xFFU));
}

//================== Little Endian Decoder ==================//

static inline uint16_t read_u16_le(const uint8_t* data) {
    return ((uint16_t)data[0]) | ((uint16_t)data[1] << 8);
}

static inline uint32_t read_u32_le(const uint8_t* data) {
    return ((uint32_t)data[0]) | ((uint32_t)data[1] << 8) | ((uint32_t)data[2] << 16) |
           ((uint32_t)data[3] << 24);
}

//====================== Header reader ======================//
esp_err_t read_header(FILE* pattern_file, ch_info_t* ch) {
    if (pattern_file == NULL || ch == NULL) {
        ESP_LOGE(HEADER_READER_TAG, "Input file pointer or output ch_info pointer is NULL");
        return ESP_FAIL;
    }
    if (fseek(pattern_file, 0, SEEK_SET) != 0) {
        ESP_LOGE(HEADER_READER_TAG, "File pointer cannot be moved to header of pattern.dat.");
        return ESP_FAIL;
    }

    uint32_t crc = 0xFFFFFFFFU;
    ch_info_t temp = {0};

    //========== Read all header data ==========//
    uint8_t header_binary_data[FILE_HEADER_SIZE] = {0};

    if (fread(header_binary_data, 1, sizeof(header_binary_data), pattern_file) !=
        sizeof(header_binary_data)) {
        ESP_LOGE(HEADER_READER_TAG, "Header data is missing or truncated.");
        return ESP_FAIL;
    }

    //========== Magic number ==========//
    uint8_t file_magic_byte[4] = {0};

    for (int i = 0; i < 4; ++i) {
        file_magic_byte[i] = header_binary_data[MAGIC_OFFSET + i];
        if (file_magic_byte[i] != expected_magic[i]) {
            ESP_LOGE(HEADER_READER_TAG, "Invalid Magic Byte[%d]: 0x%02X, expected: 0x%02X", i,
                     file_magic_byte[i], expected_magic[i]);
            return ESP_FAIL;
        }
    }

    //========== Version number ==========//
    uint8_t file_version_byte[2] = {0};
    file_version_byte[0] = header_binary_data[VERSION_OFFSET + 0];
    file_version_byte[1] = header_binary_data[VERSION_OFFSET + 1];

    if (file_version_byte[0] != expected_major_version ||
        file_version_byte[1] != expected_minor_version) {
        ESP_LOGE(HEADER_READER_TAG, "File version is unexpected, expected:%u.%u file input:%u.%u",
                 expected_major_version, expected_minor_version, file_version_byte[0],
                 file_version_byte[1]);
        return ESP_FAIL;
    }

    //========== Reserved byte ==========//
    uint8_t file_reserved_byte[2] = {1, 1};
    file_reserved_byte[0] = header_binary_data[RESERVED_OFFSET + 0];
    file_reserved_byte[1] = header_binary_data[RESERVED_OFFSET + 1];

    if (file_reserved_byte[0] != 0 || file_reserved_byte[1] != 0) {
        ESP_LOGE(HEADER_READER_TAG, "File reserved byte is not zero.");
        return ESP_FAIL;
    }

    //========== Frame count ==========//
    temp.frame_count = read_u32_le(header_binary_data + FRAME_COUNT_OFFSET);

    //========== Frame size ==========//
    temp.single_frame_size = read_u32_le(header_binary_data + FRAME_SIZE_OFFSET);

    //========== Total duration time ==========//
    temp.total_duration_time_ms = read_u32_le(header_binary_data + DUR_TIME_OFFSET);

    //========== OF channel enable ==========//
    uint32_t of_num = 0;
    for (int i = 0; i < LD_BOARD_TOTAL_OF_NUM; ++i) {
        temp.of_ch_enable[i] = header_binary_data[OF_CH_OFFSET + i];
        if (temp.of_ch_enable[i] != 0 && temp.of_ch_enable[i] != 1) {
            ESP_LOGE(HEADER_READER_TAG, "The %d-th OF ch enable flag is invalid(file input:%u).", i,
                     temp.of_ch_enable[i]);
            return ESP_FAIL;
        }
        of_num += temp.of_ch_enable[i];
    }

    //========== Number of LED on strip ==========//
    uint32_t strip_led_count = 0;
    for (int i = 0; i < LD_BOARD_WS2812B_NUM; ++i) {
        temp.strip_ch_num[i] = read_u16_le(header_binary_data + STRIP_CH_OFFSET + (i * 2));
        if (temp.strip_ch_num[i] > LD_BOARD_WS2812B_MAX_PIXEL_NUM) {
            ESP_LOGE(HEADER_READER_TAG, "The %d-th strip LED count is invalid(file input:%u).", i,
                     temp.strip_ch_num[i]);
            return ESP_FAIL;
        }
        strip_led_count += temp.strip_ch_num[i];
    }

    //========== CRC verification ==========//
    uint32_t file_crc = read_u32_le(header_binary_data + CRC_OFFSET);

    for (int i = 0; i < CRC_OFFSET; ++i) {
        crc_compute_u8(&crc, header_binary_data[i]);
    }

    crc ^= 0xFFFFFFFFU;

    if (file_crc != crc) {
        ESP_LOGE(HEADER_READER_TAG, "File crc is mismatched, file:%" PRIu32 ", calc:%" PRIu32 ".",
                 file_crc, crc);
        return ESP_FAIL;
    }

    //========== Frame size verification ==========//
    int calc_frame_size = 9 + 3 * (of_num + strip_led_count);
    if (calc_frame_size != temp.single_frame_size) {
        ESP_LOGE(HEADER_READER_TAG, "Frame number is mismatched, file:%u, calc:%u.",
                 temp.frame_count, calc_frame_size);
        return ESP_FAIL;
    }

    *ch = temp;

    return ESP_OK;
}

esp_err_t read_frame(FILE* pattern_file, uint32_t frame_idx, const ch_info_t* ch,
                     frame_table_t* output_frame) {
    if (pattern_file == NULL || ch == NULL || output_frame == NULL) {
        ESP_LOGE(FRAME_READER_TAG,
                 "File pointer, channel info pointer or output frame pointer is NULL.");
        return ESP_FAIL;
    }

    if (frame_idx >= ch->frame_count) {
        ESP_LOGE(FRAME_READER_TAG, "Invalid frame_idx:%" PRIu32, frame_idx);
        return ESP_FAIL;
    }

    uint64_t offset =
        (uint64_t)frame_idx * (uint64_t)ch->single_frame_size + (uint64_t)FILE_HEADER_SIZE;
    if (offset > (uint64_t)LONG_MAX) {
        ESP_LOGE(FRAME_READER_TAG, "Frame %" PRIu32 " offset is exceeding fseek limit.", frame_idx);
        return ESP_FAIL;
    }

    uint32_t crc = 0xFFFFFFFFU;

    if (fseek(pattern_file, offset, SEEK_SET) != 0) {
        ESP_LOGE(FRAME_READER_TAG, "File pointer cannot be moved to given position.");
        return ESP_FAIL;
    }

    //========== Start time ==========//
    if (fread(&output_frame->start_time_ms, 1, sizeof(output_frame->start_time_ms), pattern_file) !=
        sizeof(output_frame->start_time_ms)) {
        ESP_LOGE(FRAME_READER_TAG, "Start time of %" PRIu32 "-th frame is missing or truncated.",
                 frame_idx);
        return ESP_FAIL;
    }
    crc_compute_u32(&crc, output_frame->start_time_ms);

    //========== Fade ==========//
    uint8_t fade_reg = 0;
    if (fread(&fade_reg, 1, sizeof(fade_reg), pattern_file) != sizeof(fade_reg)) {
        ESP_LOGE(FRAME_READER_TAG, "Fade flag of %u-th frame is missing or truncated.", frame_idx);
        return ESP_FAIL;
    }
    if (fade_reg != 0 && fade_reg != 1) {
        ESP_LOGE(FRAME_READER_TAG,
                 "Fade flag of %" PRIu32 "-th frame is %u(invalid, expected 0/1).", frame_idx,
                 fade_reg);
        return ESP_FAIL;
    }
    crc_compute_u8(&crc, fade_reg);
    output_frame->fade = (fade_reg == 0) ? false : true;

    //========== OF color ==========//

    grb_t of_color_reg = COLOR_OFF;
    for (int i = 0; i < LD_BOARD_TOTAL_OF_NUM; ++i) {
        if (ch->of_ch_enable[i] == 0) {
            (output_frame->LED_colors).ofs_color[i] = COLOR_OFF;
        } else if (ch->of_ch_enable[i] == 1) {
            if (fread(&of_color_reg, 1, sizeof(of_color_reg), pattern_file) !=
                sizeof(of_color_reg)) {
                ESP_LOGE(FRAME_READER_TAG,
                         "The color of %d-th OF of %" PRIu32 "-th frame is missing or truncated.",
                         i, frame_idx);
                return ESP_FAIL;
            }
            output_frame->LED_colors.ofs_color[i] = of_color_reg;
            crc_compute_u8(&crc, output_frame->LED_colors.ofs_color[i].g);
            crc_compute_u8(&crc, output_frame->LED_colors.ofs_color[i].r);
            crc_compute_u8(&crc, output_frame->LED_colors.ofs_color[i].b);
        }
    }

    //========== Strip color ==========//
    for (int i = 0; i < LD_BOARD_WS2812B_NUM; ++i) {
        if (ch->strip_ch_num[i] > LD_BOARD_WS2812B_MAX_PIXEL_NUM) {
            ESP_LOGE(FRAME_READER_TAG, "Invalid count of LED on %d-th strip(max: %d)", i,
                     LD_BOARD_WS2812B_MAX_PIXEL_NUM);
            return ESP_FAIL;
        }
        grb_t strip_color_reg = COLOR_OFF;
        for (int j = 0; j < ch->strip_ch_num[i]; ++j) {
            if (fread(&strip_color_reg, 1, sizeof(strip_color_reg), pattern_file) !=
                sizeof(strip_color_reg)) {
                ESP_LOGE(FRAME_READER_TAG,
                         "The color of %d-th LED on %d-th strip of %" PRIu32
                         "-th frame is missing or truncated.",
                         j, i, frame_idx);
                return ESP_FAIL;
            }
            output_frame->LED_colors.strips_colors[i][j] = strip_color_reg;
            crc_compute_u8(&crc, output_frame->LED_colors.strips_colors[i][j].g);
            crc_compute_u8(&crc, output_frame->LED_colors.strips_colors[i][j].r);
            crc_compute_u8(&crc, output_frame->LED_colors.strips_colors[i][j].b);
        }
        for (int j = ch->strip_ch_num[i]; j < LD_BOARD_WS2812B_MAX_PIXEL_NUM; ++j) {
            output_frame->LED_colors.strips_colors[i][j] = COLOR_OFF;
        }
    }

    //========== CRC verification ==========//
    uint32_t file_crc = 0;
    if (fread(&file_crc, 1, sizeof(file_crc), pattern_file) != sizeof(file_crc)) {
        ESP_LOGE(FRAME_READER_TAG, "File crc is missing or truncated.");
        return ESP_FAIL;
    }

    crc ^= 0xFFFFFFFFU;
    if (file_crc != crc) {
        ESP_LOGE(FRAME_READER_TAG,
                 "%" PRIu32 "-th frame crc is mismatched, file:%" PRIu32 ", calc:%" PRIu32 ".",
                 frame_idx, file_crc, crc);
        return ESP_FAIL;
    }

    return ESP_OK;
}

// TODO:
/*
optimize for loop reading information
input information verification
binary search for timestamps
EOF handle
error handling
file verificaiton(frame size)
 */