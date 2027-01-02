#pragma once

#include "config.h"
#include "esp_err.h"
#include <stdint.h>
#include <stdio.h>

esp_err_t read_header(FILE* pattern_file, ch_info_t* ch);
esp_err_t read_frame(FILE* pattern_file, uint32_t frame_idx, const ch_info_t* ch,
                     frame_table_t* output_frame);