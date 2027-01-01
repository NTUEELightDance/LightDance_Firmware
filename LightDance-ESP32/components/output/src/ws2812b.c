#include "ws2812b.h"
#include "esp_check.h"
#include "esp_log.h"
#include <string.h>
static const char* TAG = "WS2812B";

// TODO
static inline bool expected_gpio_pin(gpio_num_t pin) {
    return true;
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
