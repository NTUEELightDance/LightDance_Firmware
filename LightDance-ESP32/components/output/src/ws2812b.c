#include "ws2812b.h"
#include "esp_check.h"
#include "esp_log.h"
#include <string.h>
static const char* TAG = "WS2812B";

static const rmt_transmit_config_t rmt_tx_config = {
    .loop_count = 0,
    .flags = {.eot_level = 0, .queue_nonblocking = 1},
};
static const uint8_t all_black_command_buf[LD_BOARD_WS2812B_BUFFER_DATA_LEN] = {0};
// TODO
static inline bool unexpected_gpio_pin(gpio_num_t gpio_pin) {
    return (gpio_pin == GPIO_NUM_6) || (gpio_pin == GPIO_NUM_7) || (gpio_pin == GPIO_NUM_8) ||
           (gpio_pin == GPIO_NUM_9) || (gpio_pin == GPIO_NUM_10) || (gpio_pin == GPIO_NUM_11) ||
           !GPIO_IS_VALID_OUTPUT_GPIO(gpio_pin);
}
static esp_err_t rmt_new_ws2812b_channel(rmt_channel_handle_t* channel, gpio_num_t gpio_num) {
    ESP_RETURN_ON_FALSE(channel, ESP_ERR_INVALID_ARG, TAG,
                        "ws2812b initialization failed: channel pointer is NULL, gpio=%d",
                        gpio_num);
    ESP_RETURN_ON_FALSE(!unexpected_gpio_pin(gpio_num), ESP_ERR_INVALID_ARG, TAG,
                        "ws2812b initialization failed: invalid gpio output pin, gpio=%d",
                        gpio_num);

    rmt_tx_channel_config_t tx_channel_config = {
        .gpio_num = gpio_num,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = LD_BOARD_WS2812B_RMT_RESOLUTION_HZ,
        .mem_block_symbols = LD_BOARD_RMT_MEM_BLOCK_SYMBOLS,
        .trans_queue_depth = LD_BOARD_RMT_TRANS_QUEUE_DEPTH,
        .intr_priority = LD_BOARD_RMT_INTR_PRIORITY,
        .flags.with_dma = 0,
    };

    // create tx_channel, or return error
    ESP_RETURN_ON_ERROR(rmt_new_tx_channel(&tx_channel_config, channel), TAG,
                        "RMT TX channel creation failed, gpio=%d", gpio_num);
    return ESP_OK;
}

esp_err_t ws2812b_init(ws2812b_dev_t* ws2812b, gpio_num_t gpio_num, uint16_t pixel_num) {
    esp_err_t ret = ESP_OK;
    bool rmt_enabled = false;

    ESP_RETURN_ON_FALSE(ws2812b, ESP_ERR_INVALID_ARG, TAG,
                        "ws2812b initialization unsuccessful: device pointer is NULL, gpio=%d",
                        gpio_num);
    ESP_RETURN_ON_FALSE(!unexpected_gpio_pin(gpio_num), ESP_ERR_INVALID_ARG, TAG,
                        "ws2812b initialization unsuccessful: invalid gpio output pin, gpio=%d",
                        gpio_num);
    ESP_RETURN_ON_FALSE(
        pixel_num <= LD_BOARD_WS2812B_MAX_PIXEL_NUM, ESP_ERR_INVALID_ARG, TAG,
        "ws2812b initialization unsuccessful: invalid LED pixel number, gpio=%d pixel_num=%u",
        gpio_num, pixel_num);

    /** clear device */
    memset(ws2812b, 0, sizeof(ws2812b_dev_t));

    ws2812b->gpio_num = gpio_num;
    ws2812b->pixel_num = pixel_num;

    /** establish ws2812b rmt_encoder */
    ESP_GOTO_ON_ERROR(rmt_new_ws2812b_encoder(&ws2812b->rmt_encoder), err, TAG,
                      "ws2812b initialization unsuccessful: RMT encoder failed, gpio=%d", gpio_num);

    /** establish ws2812b rmt_channel */
    ESP_GOTO_ON_ERROR(rmt_new_ws2812b_channel(&ws2812b->rmt_channel, ws2812b->gpio_num), err, TAG,
                      "ws2812b initialization unsuccessful: RMT channel setup failed, gpio=%d",
                      gpio_num);
    /** set lowest GPIO drive strength to prevent overshoot */
    ESP_GOTO_ON_ERROR(
        gpio_set_drive_capability(gpio_num, GPIO_DRIVE_CAP_0), err, TAG,
        "ws2812b initialization unsuccessful: GPIO drive capability setup failed, gpio=%d",
        gpio_num);

    /** enable RMT */
    ESP_GOTO_ON_ERROR(rmt_enable(ws2812b->rmt_channel), err, TAG,
                      "ws2812b initialization unsuccessful: RMT channel enable failed, gpio=%d",
                      gpio_num);

    rmt_enabled = true;

    /** Send LED initial all zero signal */
    ESP_GOTO_ON_ERROR(
        rmt_transmit(ws2812b->rmt_channel, ws2812b->rmt_encoder, all_black_command_buf,
                     LD_BOARD_WS2812B_BUFFER_DATA_LEN, &rmt_tx_config),
        err, TAG,
        "ws2812b initialization unsuccessful: initial blackout transmission failed, gpio=%d "
        "pixels=%u",
        gpio_num, pixel_num);

    /** non-blocking transmit, wait until all data are sent */
    ESP_GOTO_ON_ERROR(rmt_tx_wait_all_done(ws2812b->rmt_channel, LD_CFG_RMT_TIMEOUT_MS), err, TAG,
                      "ws2812b initialization unsuccessful: initial blackout transmission timeout, "
                      "gpio=%d pixels=%u",
                      gpio_num, pixel_num);

    ESP_LOGD(TAG, "ws2812b initialization successful, gpio=%d pixels=%u", gpio_num, pixel_num);

    return ESP_OK;

err:
    if (rmt_enabled) {
        rmt_disable(ws2812b->rmt_channel);
    }
    if (ws2812b->rmt_channel) {
        rmt_del_channel(ws2812b->rmt_channel);
        ws2812b->rmt_channel = NULL;
    }
    if (ws2812b->rmt_encoder) {
        rmt_del_encoder(ws2812b->rmt_encoder);
        ws2812b->rmt_encoder = NULL;
    }
    memset(ws2812b, 0, sizeof(ws2812b_dev_t));
    return ret;
}

esp_err_t ws2812b_del(ws2812b_dev_t* ws2812b) {
    esp_err_t ret = ESP_OK;

    if (!ws2812b) {
        ESP_LOGD(TAG, "ws2812b deinitialization successful: ws2812b device does not exist");
        return ESP_OK;
    }

    /** best effort send all black signal */
    if (ws2812b->rmt_channel && ws2812b->rmt_encoder) {
        // prevent deinitialization before transmission ends
        rmt_tx_wait_all_done(ws2812b->rmt_channel, LD_CFG_RMT_TIMEOUT_MS);

        ret = rmt_transmit(ws2812b->rmt_channel, ws2812b->rmt_encoder, all_black_command_buf,
                           LD_BOARD_WS2812B_BUFFER_DATA_LEN, &rmt_tx_config);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "Black out all LED failed: gpio=%d err=%s", ws2812b->gpio_num,
                     esp_err_to_name(ret));
        } else {
            ret = rmt_tx_wait_all_done(ws2812b->rmt_channel, LD_CFG_RMT_TIMEOUT_MS);
            if (ret != ESP_OK) {
                ESP_LOGW(TAG, "Black out all LED timeout: gpio=%d err=%s", ws2812b->gpio_num,
                         esp_err_to_name(ret));
            } else {
                ESP_LOGD(TAG, "Black out all LED successful: gpio=%d", ws2812b->gpio_num);
            }
        }
        rmt_disable(ws2812b->rmt_channel);
        rmt_del_channel(ws2812b->rmt_channel);
        rmt_del_encoder(ws2812b->rmt_encoder);
        gpio_reset_pin(ws2812b->gpio_num);
    }

    ESP_LOGD(TAG, "ws2812b deinitialization successful, gpio=%d", ws2812b->gpio_num);
    /** clear device */
    memset(ws2812b, 0, sizeof(ws2812b_dev_t));
    return ESP_OK;
}

// non-blocking transmit num 0 ~ idx LED data
esp_err_t ws2812b_show_to_idx(const ws2812b_dev_t* ws2812b, const grb8_t* data_buf, uint16_t idx) {
    esp_err_t ret = ESP_OK;

    ESP_RETURN_ON_FALSE(ws2812b, ESP_ERR_INVALID_ARG, TAG,
                        "ws2812b show grb rejected: ws2812b pointer is NULL");
    ESP_RETURN_ON_FALSE(ws2812b->rmt_encoder, ESP_ERR_INVALID_ARG, TAG,
                        "ws2812b show grb rejected: ws2812b encoder is not established, gpio=%d",
                        ws2812b->gpio_num);
    ESP_RETURN_ON_FALSE(ws2812b->rmt_channel, ESP_ERR_INVALID_ARG, TAG,
                        "ws2812b show grb rejected: ws2812b channel is not established, gpio=%d",
                        ws2812b->gpio_num);
    ESP_RETURN_ON_FALSE(data_buf, ESP_ERR_INVALID_ARG, TAG,
                        "ws2812b show grb rejected: data buffer is NULL");
    if (ws2812b->pixel_num == 0) {
        return ESP_OK;
    }
    ESP_RETURN_ON_FALSE(idx < ws2812b->pixel_num, ESP_ERR_INVALID_ARG, TAG,
                        "ws2812b show grb rejected: input idx is invalid, gpio=%d",
                        ws2812b->gpio_num);

    ret = rmt_transmit(ws2812b->rmt_channel, ws2812b->rmt_encoder, data_buf,
                       (idx + 1) * LD_BOARD_WS2812B_COLOR_BYTES_PER_PIXEL, &rmt_tx_config);
    ESP_RETURN_ON_ERROR(ret, TAG, "ws2812b show grb rejected: transmission failed, gpio=%d",
                        ws2812b->gpio_num);
    return ESP_OK;
}

/**
 * non-blocking transmit all data buffer
 * defaultly, idx == ws2812b->pixel_num -1
 * before transmission ends, must not alter data_buf
 */
esp_err_t ws2812b_show_all(const ws2812b_dev_t* ws2812b, const grb8_t* data_buf) {
    ESP_RETURN_ON_FALSE(ws2812b, ESP_ERR_INVALID_ARG, TAG,
                        "ws2812b show grb rejected: ws2812b pointer is NULL");
    uint16_t total_idx = ws2812b->pixel_num - 1;
    return ws2812b_show_to_idx(ws2812b, data_buf, total_idx);
}
