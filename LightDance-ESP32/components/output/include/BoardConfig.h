#pragma once
#include <stdint.h>

/*================================================================*/
// from LD_CORE

/** Number of PCA9955B chips on the I2C bus. */
#define LD_BOARD_PCA9955B_NUM 8

/** I2C pins used by LedController bus init. */
#define LD_BOARD_I2C_SDA_GPIO GPIO_NUM_21
#define LD_BOARD_I2C_SCL_GPIO GPIO_NUM_22

/** I2C glitch filter count used by master bus config. */
#define LD_BOARD_I2C_GLITCH_IGNORE_CNT 7

// default every I2C output nedd IREF
#define I2C_DEFAULT_NEED_RESET_IREF true

/*================================================================*/
// from LD_CONFIG

/** I2C pullup resistance used by master bus config. */
#define LD_CFG_ENABLE_INTERNAL_PULLUP 1

#define LD_CFG_I2C_FREQ_HZ 400000
#define LD_CFG_I2C_TIMEOUT_MS 2

/*================================================================*/
#define PCA9955B_PWM0_ADDR 0x08 // Address of PWM0 register
#define PCA9955B_AUTO_INC 0x80  // Auto-Increment for all registers
#define PCA9955B_IREFALL_ADDR 0x45
