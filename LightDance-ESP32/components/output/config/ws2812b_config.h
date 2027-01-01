#pragma once
#include <stdint.h>
/*================================================================*/
// WS2812B from LD_CORE
/** Number of WS2812B strips driven by RMT. */
#define LD_BOARD_WS2812B_NUM 8
/** Per-strip compile-time maximum pixel capacity. */
#define LD_BOARD_WS2812B_MAX_PIXEL_NUM 100

/** WS2812B color payload shape. */
#define LD_BOARD_WS2812B_COLOR_BYTES_PER_PIXEL 3
#define LD_BOARD_WS2812B_BUFFER_DATA_LEN                                                           \
    (LD_BOARD_WS2812B_MAX_PIXEL_NUM * LD_BOARD_WS2812B_COLOR_BYTES_PER_PIXEL)

/** WS2812B RMT timing and channel capacity. */
#define LD_BOARD_WS2812B_RMT_RESOLUTION_HZ 10000000
#define LD_BOARD_RMT_MEM_BLOCK_SYMBOLS 128
#define LD_BOARD_RMT_TRANS_QUEUE_DEPTH 4
#define LD_BOARD_RMT_INTR_PRIORITY 0

/** WS2812B waveform timings in microseconds. */
#define LD_BOARD_WS2812B_T0H_US 0.3
#define LD_BOARD_WS2812B_T0L_US 0.9
#define LD_BOARD_WS2812B_T1H_US 0.9
#define LD_BOARD_WS2812B_T1L_US 0.3

/** WS2812B reset low duration in microseconds. */
#define LD_BOARD_WS2812B_RESET_US 50

/* RMT configuration */
#define LD_CFG_RMT_TIMEOUT_MS 10

/** encoder state: 0 -> send pixel data, 1 -> reset code */
#define WS2812B_ENCODER_STATE_SEND_DATA 0
#define WS2812B_ENCODER_STATE_SEND_RESET 1

/** Convert WS2812B waveform durations into ticks by rounding to nearest*/
#define WS2812B_US_TO_TICKS(us)                                                                    \
    ((uint32_t)(0.5 + (us) * (double)(LD_BOARD_WS2812B_RMT_RESOLUTION_HZ) / 1000000))

/** WS2812B encoder voltage config*/
#define RMT_BYTES_ENCODER_CONFIG_DEFAULT()                                                         \
    {                                                                                              \
        .bit0 =                                                                                    \
            {                                                                                      \
                .level0 = 1,                                                                       \
                .duration0 = WS2812B_US_TO_TICKS(LD_BOARD_WS2812B_T0H_US), /*!< T0H 0.3us */       \
                .level1 = 0,                                                                       \
                .duration1 = WS2812B_US_TO_TICKS(LD_BOARD_WS2812B_T0L_US), /*!< T0L 0.9us */       \
            },                                                                                     \
        .bit1 =                                                                                    \
            {                                                                                      \
                .level0 = 1,                                                                       \
                .duration0 = WS2812B_US_TO_TICKS(LD_BOARD_WS2812B_T1H_US), /*!< T1H 0.9us */       \
                .level1 = 0,                                                                       \
                .duration1 = WS2812B_US_TO_TICKS(LD_BOARD_WS2812B_T1L_US), /*!< T1L 0.3us */       \
            },                                                                                     \
        .flags =                                                                                   \
            {                                                                                      \
                .msb_first = 1, /*!< Encode MSB first (GRB order compliance) */                    \
            },                                                                                     \
    }

/*! Reset code length for WS2812B: 50 us (converted to configured RMT ticks) */
#define WS2812B_RESET_TICKS WS2812B_US_TO_TICKS(LD_BOARD_WS2812B_RESET_US / 2.0)

/** 50us low voltage */
#define WS2812B_RESET_CODE_DEFAULT()                                                               \
    ((rmt_symbol_word_t){                                                                          \
        .level0 = 0,                      /*!< Hold low during reset */                            \
        .duration0 = WS2812B_RESET_TICKS, /*!< Reset duration (ticks) */                           \
        .level1 = 0,                                                                               \
        .duration1 = WS2812B_RESET_TICKS,                                                          \
    })
