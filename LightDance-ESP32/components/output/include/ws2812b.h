#pragma once
#include "driver/gpio.h"
#include "driver/rmt_encoder.h"
#include "driver/rmt_tx.h"
#include "esp_err.h"
#include "structure_config.h"
#include "ws2812b_config.h"
#include "ws2812b_encoder.h"

#include <stdint.h>

typedef struct {
    rmt_channel_handle_t rmt_channel; /*!< RMT TX channel handle */
    rmt_encoder_handle_t rmt_encoder; /*!< RMT encoder handle */
    gpio_num_t gpio_num;
    uint16_t pixel_num;
} ws2812b_dev_t;

/** Device Lifecycle */
esp_err_t ws2812b_init(ws2812b_dev_t* ws2812b, gpio_num_t gpio_num, uint16_t pixel_num);
esp_err_t ws2812b_del(ws2812b_dev_t* ws2812b);

/** Get data and transmit through RMT */
esp_err_t ws2812b_show_all(const ws2812b_dev_t* ws2812b, const grb8_t* data_buf);
// non-blocking transmit num 0 ~ idx LED data
esp_err_t ws2812b_show_to_idx(const ws2812b_dev_t* ws2812b, const grb8_t* data_buf, uint16_t idx);
