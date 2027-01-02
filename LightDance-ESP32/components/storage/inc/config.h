#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Number of WS2812B strips driven by RMT. */
#define LD_BOARD_WS2812B_NUM 8
/* Per-strip compile-time maximum pixel capacity. */
#define LD_BOARD_WS2812B_MAX_PIXEL_NUM 300

/* Number of PCA9955B chips. */
#define LD_BOARD_PCA9955B_NUM 8
/*Number of LED per PCA9955B*/
#define LD_BOARD_PCA9955B_MAX_PIXEL_NUM 5
/*Total number of OF*/
#define LD_BOARD_TOTAL_OF_NUM (LD_BOARD_PCA9955B_MAX_PIXEL_NUM * LD_BOARD_PCA9955B_NUM)

typedef struct {
    /* OF ch is on or not(can only be 0 or 1) */
    uint8_t of_ch_enable[LD_BOARD_TOTAL_OF_NUM];
    /* The number of LED on the strip(range:0~300) */
    uint16_t strip_ch_num[LD_BOARD_WS2812B_NUM];

    /* Total number of frames */
    uint32_t frame_count;
    /* Data size of a single frame */
    uint32_t single_frame_size;
    /* Duration time of whole show */
    uint32_t total_duration_time_ms;
} ch_info_t;

typedef struct {
    uint8_t g, r, b;
} grb_t;

typedef struct {
    /* LED color of each OF */
    grb_t ofs_color[LD_BOARD_TOTAL_OF_NUM];
    /* All LED color on each strip */
    grb_t strips_colors[LD_BOARD_WS2812B_NUM][LD_BOARD_WS2812B_MAX_PIXEL_NUM];
} frame_color_data_t;

typedef struct {
    /* Start time of this frame */
    uint32_t start_time_ms;
    /* Whether this frame will fade or not */
    bool fade;
    /* Color of LED(including both OF and strip) */
    frame_color_data_t LED_colors;
} frame_table_t;