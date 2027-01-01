#pragma once

#include "board_config.h"
#include "color.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    grb_t of[BOARD_OF_NUM];
    grb_t strips[BOARD_WS2812B_NUM][BOARD_WS2812B_MAX_PIXEL];
} frame_data_t;

typedef struct {
    uint32_t start_time_ms;
    bool fade;
    frame_data_t data;
} frame_t;
