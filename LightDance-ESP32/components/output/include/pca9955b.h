#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_err.h"
#include "pca9955b_config.h"
#include "structure_config.h"

typedef struct {
    uint8_t command_byte;
    union {
        uint8_t data[LD_BOARD_PCA9955B_BUFFER_DATA_LEN]; /*!< Raw access to channel color payload */
        struct {
            uint8_t ch[LD_BOARD_PCA9955B_RGB_PER_IC]
                      [LD_BOARD_PCA9955B_COLOR_BYTES_PER_PIXEL]; /*!< logical mapping: RGB channels
                                                                    per device */
        };
    };
} pca9955b_buffer_t;

typedef struct {
    i2c_master_dev_handle_t i2c_dev_handle;
    uint8_t i2c_addr;
    bool need_reset_IREF;
} pca9955b_dev_t;

/** initialize bus */
esp_err_t i2c_bus_init(gpio_num_t i2c_gpio_sda, gpio_num_t i2c_gpio_scl,
                       i2c_master_bus_handle_t* i2c_bus_handle);

/** Device lifecycle */
esp_err_t pca9955b_init(pca9955b_dev_t* pca9955b, uint8_t i2c_addr,
                        i2c_master_bus_handle_t i2c_bus_handle);
esp_err_t pca9955b_del(pca9955b_dev_t* pca9955b);

/** get frame data and transmit through i2c */
esp_err_t pca9955b_show_individual(const pca9955b_dev_t* pca9955b, const grb8_t* data_buf,
                                   uint8_t idx);
esp_err_t pca9955b_show_all(const pca9955b_dev_t* pca9955b, const grb8_t* data_buf);
