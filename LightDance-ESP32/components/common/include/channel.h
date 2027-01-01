#pragma once

#include "board_config.h"
#include <stdint.h>

typedef struct {
    uint8_t of_enabled[BOARD_OF_NUM];
    uint16_t strip_pixel_count[BOARD_WS2812B_NUM];
} channel_config_t;
