#include "ws2812b.h"
#include "esp_check.h"
#include "esp_log.h"
#include <string.h>
static const char* TAG = "WS2812B";

// TODO
static inline bool expected_gpio_pin(gpio_num_t pin) {
    return true;
}
static esp_err_t rmt_new_ws2812b_channel(rmt_channel_handle_t* channel, gpio_num_t gpio_num) {
    ESP_RETURN_ON_FALSE(channel, ESP_ERR_INVALID_ARG, TAG,
                        "ws2812b initialization failed: device pointer is NULL");
    ESP_RETURN_ON_FALSE(expected_gpio_pin(gpio_num), ESP_ERR_INVALID_ARG, TAG,
                        "ws2812b initialization failed: invalid gpio input pin");

    rmt_tx_channel_config_t tx_config = {.gpio_num = gpio_num,
                                         .clk_src = RMT_CLK_SRC_DEFAULT,
                                         .resolution_hz = LD_BOARD_WS2812B_RMT_RESOLUTION_HZ,
                                         .mem_block_symbols = LD_BOARD_RMT_MEM_BLOCK_SYMBOLS,
                                         .trans_queue_depth = LD_BOARD_RMT_TRANS_QUEUE_DEPTH,
                                         .intr_priority = LD_BOARD_RMT_INTR_PRIORITY,
                                         .flags.with_dma = 0};

    // create tx_channel, or return error
    ESP_RETURN_ON_ERROR(rmt_new_tx_channel(&tx_config, channel), TAG,
                        "RMT TX channel creation failed: gpio=%d", gpio_num);
    return ESP_OK;
}

esp_err_t ws2812b_init(ws2812b_dev_t* ws2812b, gpio_num_t gpio_num, uint16_t pixel_num) {
    ESP_RETURN_ON_FALSE(ws2812b, ESP_ERR_INVALID_ARG, TAG,
                        "ws2812b initialization failed: device pointer is NULL");
    ESP_RETURN_ON_FALSE(expected_gpio_pin(gpio_num), ESP_ERR_INVALID_ARG, TAG,
                        "ws2812b initialization failed: invalid gpio input pin");
    ESP_RETURN_ON_FALSE(pixel_num <= 300, ESP_ERR_INVALID_ARG, TAG,
                        "ws2812b initialization failed: device pointer is NULL");

    /** clear device */
    memset(ws2812b, 0, sizeof(ws2812b_dev_t));

    ws2812b->gpio_num = gpio_num;
    ws2812b->pixel_num = pixel_num;

    esp_err_t ret = ESP_OK;
    ret = rmt_new_ws2812b_encoder(ws2812b->rmt_encoder);
    if (ret != ESP_OK) {
    }
}
