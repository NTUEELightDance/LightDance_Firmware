#pragma once
#include "pca9955b_config.h"
#include "ws2812b_config.h"
#include <stdint.h>
/*================================================================*/
// struct from LD_FRAME
typedef struct {
    uint8_t g, r, b;
} grb8_t;

typedef struct {
    /** Per-channel pixels for PCA9955B outputs. */
    grb8_t pca9955b[LD_BOARD_PCA9955B_CH_NUM];
    /** Per-strip pixels for WS2812B outputs. */
    grb8_t ws2812b[LD_BOARD_WS2812B_NUM][LD_BOARD_WS2812B_MAX_PIXEL_NUM];
} frame_data;