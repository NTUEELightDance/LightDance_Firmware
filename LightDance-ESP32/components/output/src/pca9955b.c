#include <string.h>

#include "esp_check.h"
#include "esp_log.h"

#include "pca9955b.h"
static const char* TAG = "PCA9955B";

/** 2-byte IREF reset command to send over I2C */
static const uint8_t IREF_cmd[2] = {PCA9955B_IREFALL_ADDR, 0xff};

/** a buffer contain 1-byte command_byte + 15-byte 0s to send over I2C */
static const pca9955b_buffer_t all_black_buffer = {
    .command_byte = PCA9955B_PWM0_AUTO_INC_CMD,
    .data = {0},
};
static inline bool unexpected_input_pin(gpio_num_t gpio_pin) {
    return (gpio_pin == GPIO_NUM_6) || (gpio_pin == GPIO_NUM_7) || (gpio_pin == GPIO_NUM_8) ||
           (gpio_pin == GPIO_NUM_9) || (gpio_pin == GPIO_NUM_10) || (gpio_pin == GPIO_NUM_11) ||
           !GPIO_IS_VALID_OUTPUT_GPIO(gpio_pin);
}
static inline bool valid_i2c_address(uint8_t addr) {
    return (addr >= 0x1F && addr <= 0x23) || (addr >= 0x5B && addr <= 0x5F);
}
static inline void pca9955b_store_grb_as_rgb(pca9955b_buffer_t* buffer, uint8_t pixel_idx,
                                             grb8_t color) {
    buffer->ch[pixel_idx][0] = color.r; /*!< Red channel */
    buffer->ch[pixel_idx][1] = color.g; /*!< Green channel */
    buffer->ch[pixel_idx][2] = color.b; /*!< Blue channel */
}
esp_err_t i2c_bus_init(gpio_num_t i2c_gpio_sda, gpio_num_t i2c_gpio_scl,
                       i2c_master_bus_handle_t* i2c_bus_handle) {
    esp_err_t ret = ESP_OK;

    // check if i2c_bus_handle pointer exist
    ESP_RETURN_ON_FALSE(i2c_bus_handle, ESP_ERR_INVALID_ARG, TAG,
                        "I2C bus initialization rejected: output handle pointer is NULL");

    // check gpio input pin (only prevent wrong input when calling this bus_init, cannot prevent
    // wrong wiring)
    ESP_RETURN_ON_FALSE(
        i2c_gpio_sda != i2c_gpio_scl, ESP_ERR_INVALID_ARG, TAG,
        "I2C bus initialization rejected, input GPIO_SDA and GPIO_SCL is not distinct");
    ESP_RETURN_ON_FALSE(!unexpected_input_pin(i2c_gpio_sda), ESP_ERR_INVALID_ARG, TAG,
                        "I2C bus initialization rejected, input GPIO_SDA is not valid: gpio_sda=%d",
                        i2c_gpio_sda);
    ESP_RETURN_ON_FALSE(!unexpected_input_pin(i2c_gpio_scl), ESP_ERR_INVALID_ARG, TAG,
                        "I2C bus initialization rejected, input GPIO_SCL is not valid: gpio_scl=%d",
                        i2c_gpio_scl);

    *i2c_bus_handle = NULL; /*!< clear previous bus */

    // Configuration
    i2c_master_bus_config_t i2c_bus_config = {
        .i2c_port = I2C_NUM_0,                               /*!< Use I2C port 0 */
        .sda_io_num = i2c_gpio_sda,                          /*!< SDA GPIO pin */
        .scl_io_num = i2c_gpio_scl,                          /*!< SCL GPIO pin */
        .clk_source = I2C_CLK_SRC_DEFAULT,                   /*!< Select default clock source */
        .glitch_ignore_cnt = LD_BOARD_I2C_GLITCH_IGNORE_CNT, /*!< Glitch filter */
        .flags.enable_internal_pullup =
            LD_CFG_ENABLE_INTERNAL_PULLUP, /*!< Enable internal weak pull-ups */
    };

    // Initialize I2C bus
    ret = i2c_new_master_bus(&i2c_bus_config, i2c_bus_handle);

    if (ret != ESP_OK) {
        *i2c_bus_handle = NULL;
        ESP_LOGE(TAG, "I2C bus creation failed: sda_gpio=%d scl_gpio=%d err=%s", i2c_gpio_sda,
                 i2c_gpio_scl, esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGD(TAG, "I2C bus initialized: sda_gpio=%d scl_gpio=%d frequency_hz=%lu", i2c_gpio_sda,
             i2c_gpio_scl, (unsigned long)LD_CFG_I2C_FREQ_HZ);
    return ESP_OK;
}

esp_err_t pca9955b_init(pca9955b_dev_t* pca9955b, uint8_t i2c_addr,
                        i2c_master_bus_handle_t i2c_bus_handle) {
    esp_err_t ret = ESP_OK;

    ESP_RETURN_ON_FALSE(i2c_bus_handle, ESP_ERR_INVALID_ARG, TAG,
                        "pca9955b initialization rejected, I2C bus handle pointer is NULL");
    ESP_RETURN_ON_FALSE(pca9955b, ESP_ERR_INVALID_ARG, TAG,
                        "pca9955b initialization rejected, device pointer is NULL");
    ESP_RETURN_ON_FALSE(
        valid_i2c_address(i2c_addr), ESP_ERR_INVALID_ARG, TAG,
        "pca9955b initialization rejected, I2C address is not valid: address=0x%02x", i2c_addr);

    // clear all device previous data
    memset(pca9955b, 0, sizeof(*pca9955b));
    pca9955b->i2c_addr = i2c_addr;
    pca9955b->need_reset_IREF = I2C_DEFAULT_NEED_RESET_IREF;

    // mount device to bus
    i2c_device_config_t i2c_dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7, /*!< 7-bit address mode */
        .device_address = i2c_addr,            /*!< Target device address */
        .scl_speed_hz = LD_CFG_I2C_FREQ_HZ,    /*!< Bus clock frequency */
        .flags.disable_ack_check = false,      // We want to ensure device is connected
    };

    ret = i2c_master_bus_add_device(i2c_bus_handle, &i2c_dev_config, &pca9955b->i2c_dev_handle);
    ESP_GOTO_ON_ERROR(ret, err, TAG, "I2C device registration unsuccessful: address=0x%02x",
                      pca9955b->i2c_addr);

    ESP_LOGD(TAG, "I2C device registration successful: address=0x%02x", i2c_addr);
    ESP_LOGD(TAG, "pca9955b start to send initial all zero signals");

    // write all IREF to 0xff
    ret = i2c_master_transmit(pca9955b->i2c_dev_handle, IREF_cmd, sizeof(IREF_cmd),
                              LD_CFG_I2C_TIMEOUT_MS);
    ESP_GOTO_ON_ERROR(ret, err_dev, TAG, "I2C device set IREF unsuccessful: address=0x%02x",
                      pca9955b->i2c_addr);

    ESP_LOGD(TAG, "I2C device set IREF successful: address=0x%02x", i2c_addr);
    // I2C send all 0 signal to clear LED output (black)
    ret = i2c_master_transmit(pca9955b->i2c_dev_handle, (const uint8_t*)&all_black_buffer,
                              sizeof(pca9955b_buffer_t), LD_CFG_I2C_TIMEOUT_MS);
    ESP_GOTO_ON_ERROR(ret, err_dev, TAG,
                      "I2C device write all black command unsuccessful: address=0x%02x",
                      pca9955b->i2c_addr);

    ESP_LOGD(TAG, "I2C device initialization successful: address=0x%02x", pca9955b->i2c_addr);
    return ESP_OK;

err:
    memset(pca9955b, 0, sizeof(*pca9955b));
    return ret;
err_dev:
    // If hardware init failed, remove the device from the bus to prevent leaks
    if (pca9955b->i2c_dev_handle) {
        i2c_master_bus_rm_device(pca9955b->i2c_dev_handle);
    }
    memset(pca9955b, 0, sizeof(*pca9955b));
    return ret;
}

esp_err_t pca9955b_del(pca9955b_dev_t* pca9955b) {
    if (!pca9955b) {
        ESP_LOGD(TAG, "pca9955b deinitialization, pca9955b device object does not exist.");
        return ESP_OK;
    } else if (!pca9955b->i2c_dev_handle) {
        ESP_LOGD(TAG,
                 "pca9955b deinitialization, pca9955b device object does not connect to the bus: "
                 "address=0x%02x",
                 pca9955b->i2c_addr);
        memset(pca9955b, 0, sizeof(*pca9955b));
        return ESP_OK;
    } else {
        esp_err_t ret = ESP_OK;
        ret = i2c_master_transmit(pca9955b->i2c_dev_handle, (const uint8_t*)&all_black_buffer,
                                  sizeof(pca9955b_buffer_t), LD_CFG_I2C_TIMEOUT_MS);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "Black out all LED failed: address=0x%02x err=%s", pca9955b->i2c_addr,
                     esp_err_to_name(ret));
        } else {
            ESP_LOGD(TAG, "Black out all LED successfully: address=0x%02x", pca9955b->i2c_addr);
        }
        ret = ESP_OK;
        ret = i2c_master_bus_rm_device(pca9955b->i2c_dev_handle);
        ESP_RETURN_ON_ERROR(ret, TAG, "I2C device removal failed: address=0x%02x",
                            pca9955b->i2c_addr);

        ESP_LOGD(TAG,
                 "pca9955b deinitialization successful, disconnect pca9955b device from the bus: "
                 "address=0x%02x",
                 pca9955b->i2c_addr);
        /** Clear device */
        memset(pca9955b, 0, sizeof(*pca9955b));
        return ESP_OK;
    }
}

// data_buf must be grb8_t[5]
esp_err_t pca9955b_show_all(const pca9955b_dev_t* pca9955b, const grb8_t* data_buf) {
    ESP_RETURN_ON_FALSE(pca9955b, ESP_ERR_INVALID_ARG, TAG,
                        "pca9955b show grb rejected, pca9955b pointer is NULL");
    ESP_RETURN_ON_FALSE(
        pca9955b->i2c_dev_handle, ESP_ERR_INVALID_ARG, TAG,
        "pca9955b show grb rejected, pca9955b is not connected to the bus: address=0x%02x",
        pca9955b->i2c_addr);
    ESP_RETURN_ON_FALSE(data_buf, ESP_ERR_INVALID_ARG, TAG,
                        "pca9955b show grb rejected, input data pointer is NULL: address=0x%02x",
                        pca9955b->i2c_addr);

    esp_err_t ret = ESP_OK;
    // defaultly, set IREF to 255 every time before transmit data
    if (pca9955b->need_reset_IREF) {
        ret = i2c_master_transmit(pca9955b->i2c_dev_handle, IREF_cmd, sizeof(IREF_cmd),
                                  LD_CFG_I2C_TIMEOUT_MS);
        ESP_RETURN_ON_ERROR(ret, TAG, "I2C device set IREF unsuccessful: address=0x%02x",
                            pca9955b->i2c_addr);
        ESP_LOGD(TAG, "IREF restored: address=0x%02x", pca9955b->i2c_addr);
    }

    // grb_to_rgb_buf is a local variable
    // changing grb data into rgb, which I2C requires
    pca9955b_buffer_t grb_to_rgb_buf;
    grb_to_rgb_buf.command_byte = PCA9955B_PWM0_AUTO_INC_CMD;
    for (uint8_t i = 0; i < LD_BOARD_PCA9955B_RGB_PER_IC; i++) {
        pca9955b_store_grb_as_rgb(&grb_to_rgb_buf, i, data_buf[i]);
    }
    ESP_LOGD(TAG, "grb data has been converted into rgb: address=0x%02x", pca9955b->i2c_addr);

    // Transmit Buffer (Burst Write)
    // Send 16 bytes: Command Byte (PWM0 + AUTO_INC) + 15 Color Bytes
    ret = ESP_OK;
    ret = i2c_master_transmit(pca9955b->i2c_dev_handle, (const uint8_t*)&grb_to_rgb_buf,
                              sizeof(pca9955b_buffer_t), LD_CFG_I2C_TIMEOUT_MS);
    ESP_RETURN_ON_ERROR(ret, TAG, "I2C device transmit buffer unsuccessful: address=0x%02x",
                        pca9955b->i2c_addr);
    ESP_LOGD(TAG, "I2C device transmit buffer successful: address=0x%02x", pca9955b->i2c_addr);
    return ESP_OK;
}

// data_buf must be only grb8_t
esp_err_t pca9955b_show_individual(const pca9955b_dev_t* pca9955b, const grb8_t* data_buf,
                                   uint8_t idx) {
    ESP_RETURN_ON_FALSE(pca9955b, ESP_ERR_INVALID_ARG, TAG,
                        "pca9955b show grb rejected: pca9955b pointer is NULL");
    ESP_RETURN_ON_FALSE(
        pca9955b->i2c_dev_handle, ESP_ERR_INVALID_ARG, TAG,
        "pca9955b show grb rejected, pca9955b is not connected to the bus: address=0x%02x",
        pca9955b->i2c_addr);
    ESP_RETURN_ON_FALSE(data_buf, ESP_ERR_INVALID_ARG, TAG,
                        "pca9955b show grb rejected, input data pointer is NULL: address=0x%02x",
                        pca9955b->i2c_addr);
    ESP_RETURN_ON_FALSE(idx < LD_BOARD_PCA9955B_RGB_PER_IC, ESP_ERR_INVALID_ARG, TAG,
                        "pca9955b show grb rejected, index out of range: address=0x%02x idx=%d",
                        pca9955b->i2c_addr, idx);

    esp_err_t ret = ESP_OK;
    // set IREF to 255 every time before transmit data
    if (pca9955b->need_reset_IREF) {
        ret = i2c_master_transmit(pca9955b->i2c_dev_handle, IREF_cmd, sizeof(IREF_cmd),
                                  LD_CFG_I2C_TIMEOUT_MS);
        ESP_RETURN_ON_ERROR(ret, TAG, "I2C device set IREF unsuccessful: address=0x%02x",
                            pca9955b->i2c_addr);
        ESP_LOGD(TAG, "IREF restored: address=0x%02x", pca9955b->i2c_addr);
    }

    // tx_cmd is a local variable, storing a command byte and a rgb data
    //  changing grb data into rgb, which I2C requires
    uint8_t tx_cmd[1 + LD_BOARD_PCA9955B_COLOR_BYTES_PER_PIXEL] = {
        (uint8_t)((PCA9955B_PWM0_ADDR + idx * LD_BOARD_PCA9955B_COLOR_BYTES_PER_PIXEL) |
                  PCA9955B_AUTO_INC),
        data_buf->r, data_buf->g, data_buf->b};
    ESP_LOGD(TAG, "grb data has been changed into rgb: address=0x%02x", pca9955b->i2c_addr);

    // Transmit Buffer (Burst Write)
    // Send 4 bytes: Command Byte (PWM0 + AI) + 3 Color Bytes
    ret = ESP_OK;
    ret = i2c_master_transmit(pca9955b->i2c_dev_handle, tx_cmd, sizeof(tx_cmd),
                              LD_CFG_I2C_TIMEOUT_MS);
    ESP_RETURN_ON_ERROR(ret, TAG, "I2C device transmit buffer unsuccessful: address=0x%02x",
                        pca9955b->i2c_addr);
    ESP_LOGD(TAG, "I2C device transmit buffer successful: address=0x%02x", pca9955b->i2c_addr);

    return ESP_OK;
}
