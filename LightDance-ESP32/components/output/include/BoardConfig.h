#pragma once
#include <stdint.h>

/*================================================================*/
// PCA9955B from LD_CORE

/** Number of PCA9955B chips on the I2C bus. */
#define LD_BOARD_PCA9955B_NUM 8
/** RGB outputs per PCA9955B chip. */
#define LD_BOARD_PCA9955B_RGB_PER_IC 5
/** Total PCA9955B RGB channels. */
#define LD_BOARD_PCA9955B_CH_NUM (LD_BOARD_PCA9955B_RGB_PER_IC * LD_BOARD_PCA9955B_NUM)

/** PCA9955B color payload shape. */
#define LD_BOARD_PCA9955B_COLOR_BYTES_PER_PIXEL 3
#define LD_BOARD_PCA9955B_BUFFER_DATA_LEN (LD_BOARD_PCA9955B_RGB_PER_IC * LD_BOARD_PCA9955B_COLOR_BYTES_PER_PIXEL)

/** I2C pins used by LedController bus init. */
#define LD_BOARD_I2C_SDA_GPIO GPIO_NUM_21
#define LD_BOARD_I2C_SCL_GPIO GPIO_NUM_22

/** I2C glitch filter count used by master bus config. */
#define LD_BOARD_I2C_GLITCH_IGNORE_CNT 7

// default every I2C output nedd IREF
#define I2C_DEFAULT_NEED_RESET_IREF true

#define PCA9955B_PWM0_ADDR 0x08 // Address of PWM0 register
#define PCA9955B_AUTO_INC 0x80  // Auto-Increment for all registers
#define PCA9955B_IREFALL_ADDR 0x45
#define PCA9955B_PWM0_AUTO_INC_CMD (PCA9955B_PWM0_ADDR | PCA9955B_AUTO_INC) // command byte

/*================================================================*/
// WS2812B from LD_CORE
/** Number of WS2812B strips driven by RMT. */
#define LD_BOARD_WS2812B_NUM 8
/** Per-strip compile-time maximum pixel capacity. */
#define LD_BOARD_WS2812B_MAX_PIXEL_NUM 100

/*================================================================*/
// from LD_CONFIG

/** I2C pullup resistance used by master bus config. */
#define LD_CFG_ENABLE_INTERNAL_PULLUP 1

#define LD_CFG_I2C_FREQ_HZ 400000
#define LD_CFG_I2C_TIMEOUT_MS 2

/*================================================================*/
// struct from LD_FRAME
typedef struct
{
    uint8_t g, r, b;
} grb8_t;

typedef struct
{
    /** Per-channel pixels for PCA9955B outputs. */
    grb8_t pca9955b[LD_BOARD_PCA9955B_CH_NUM];
    /** Per-strip pixels for WS2812B outputs. */
    grb8_t ws2812b[LD_BOARD_WS2812B_NUM][LD_BOARD_WS2812B_MAX_PIXEL_NUM];
} frame_data;