#include "ws2812b_encoder.h"
#include "ws2812b_config.h"
#include <stdlib.h>

/** Composite RMT encoder for WS2812B*/
typedef struct {
    rmt_encoder_t base;           // Base RMT encoder interface
    rmt_encoder_t* bytes_encoder; // Sub-encoder translating RGB bytes into bit0/bit1 RMT symbols
    rmt_encoder_t* copy_encoder;  // Sub-encoder copying raw RMT symbols (used for reset pulse)
    uint8_t state;                // Encoding state machine (0 -> send pixel data, 1 -> reset code)
    rmt_symbol_word_t reset_code; // Precomputed RMT symbol for the WS2812B low-level reset pulse
} ws2812b_encoder_t;

/** buffer [bytes_encoder->encode()], reset_code [copy_encoder->encode()] */
static RMT_ENCODER_FUNC_ATTR size_t ws2812b_encoder_encode(rmt_encoder_t* rmt_encoder,
                                                           rmt_channel_handle_t rmt_channel,
                                                           const void* buffer, size_t buffer_size,
                                                           rmt_encode_state_t* ret_state) {

    /** Input pointer must not be NULL */
    if (ret_state == NULL) {
        return 0;
    }
    if (rmt_encoder == NULL || rmt_channel == NULL || buffer == NULL) {
        *ret_state = RMT_ENCODING_RESET;
        return 0;
    }

    /** retrieve rmt_encoder(pointer to base) and get the memory location of
       ws2812b_encoder(ws2812b_encoder_t) */
    ws2812b_encoder_t* ws2812b_encoder = __containerof(rmt_encoder, ws2812b_encoder_t, base);

    /** sub encoder handle (rmt_encoder_handle_t is a pointer to rmt_encoder_t)*/
    rmt_encoder_handle_t bytes_encoder = ws2812b_encoder->bytes_encoder;
    rmt_encoder_handle_t copy_encoder = ws2812b_encoder->copy_encoder;

    size_t encoded_symbols = 0;

    /**
     * RMT_ENCODING_RESET = 00
     * RMT_ENCODING_COMPLETE = 01
     * RMT_ENCODING_MEM_FULL = 10
     */

    /**  Session state from sub-encoder calls */
    rmt_encode_state_t session_state = RMT_ENCODING_RESET;
    /** Output flags to return */
    rmt_encode_state_t state = RMT_ENCODING_RESET;

    switch (ws2812b_encoder->state) {
        case WS2812B_ENCODER_STATE_SEND_DATA: /*!< Encode pixel bytes */
            encoded_symbols += bytes_encoder->encode(bytes_encoder, rmt_channel, buffer,
                                                     buffer_size, &session_state);
            /** switch state only when encoding is complete */
            if (session_state & RMT_ENCODING_COMPLETE) {
                ws2812b_encoder->state = WS2812B_ENCODER_STATE_SEND_RESET;
            }
            if (session_state & RMT_ENCODING_MEM_FULL) {
                state |= RMT_ENCODING_MEM_FULL;
                break; /*!< Abort on RMT symbol memory full */
            }
        /** fall-through  */
        case WS2812B_ENCODER_STATE_SEND_RESET: /*!< complete encoding, send WS2812B reset symbol */
            encoded_symbols +=
                copy_encoder->encode(copy_encoder, rmt_channel, &ws2812b_encoder->reset_code,
                                     sizeof(ws2812b_encoder->reset_code), &session_state);
            if (session_state & RMT_ENCODING_COMPLETE) {
                ws2812b_encoder->state = WS2812B_ENCODER_STATE_SEND_DATA; /*!< reset FSM state */
                state |= RMT_ENCODING_COMPLETE;
            }
            if (session_state & RMT_ENCODING_MEM_FULL) {
                state |= RMT_ENCODING_MEM_FULL; /*!< Re-arm reset on next call */
            }
            break;
    }

    *ret_state = state;
    return encoded_symbols;
}

static esp_err_t ws2812b_encoder_del(rmt_encoder_t* rmt_encoder) {
    esp_err_t ret = ESP_OK;
    esp_err_t last_error = ESP_OK;
    if (rmt_encoder == NULL) {
        return ESP_ERR_INVALID_ARG; /*!< Encoder handle must not be NULL */
    }

    /** recover ws2812b_encoder */
    ws2812b_encoder_t* ws2812b_encoder = __containerof(rmt_encoder, ws2812b_encoder_t, base);

    /** delete pixel byte encoder */
    if (ws2812b_encoder->bytes_encoder) {
        ret = rmt_del_encoder(ws2812b_encoder->bytes_encoder);
        if (ret != ESP_OK) {
            last_error = ret;
        }
    }
    /** delete reset copy encoder */
    if (ws2812b_encoder->copy_encoder) {
        ret = rmt_del_encoder(ws2812b_encoder->copy_encoder);
        if (ret != ESP_OK) {
            last_error = ret;
        }
    }

    free(ws2812b_encoder); /*!< free composite encoder */
    return last_error;
}

static RMT_ENCODER_FUNC_ATTR esp_err_t ws2812b_encoder_reset(rmt_encoder_t* rmt_encoder) {
    esp_err_t ret = ESP_OK;
    esp_err_t last_error = ESP_OK;
    if (rmt_encoder == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    /** recover ws2812b_encoder */
    ws2812b_encoder_t* ws2812b_encoder = __containerof(rmt_encoder, ws2812b_encoder_t, base);

    /** reset pixel byte encoder */
    if (ws2812b_encoder->bytes_encoder) {
        ret = rmt_encoder_reset(ws2812b_encoder->bytes_encoder);
        if (ret != ESP_OK) {
            last_error = ret;
        }
    } else {
        return ESP_ERR_INVALID_STATE;
    }
    /** reset copy encoder */
    if (ws2812b_encoder->copy_encoder) {
        ret = rmt_encoder_reset(ws2812b_encoder->copy_encoder);
        if (ret != ESP_OK) {
            last_error = ret;
        }
    } else {
        return ESP_ERR_INVALID_STATE;
    }

    /** restore FSM state */
    ws2812b_encoder->state = WS2812B_ENCODER_STATE_SEND_DATA;
    return last_error;
}

esp_err_t rmt_new_ws2812b_encoder(rmt_encoder_handle_t* ret_encoder) {
    esp_err_t ret = ESP_OK;
    if (ret_encoder == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *ret_encoder = NULL; /*!< Clear output before allocation */

    /** set up ws2812b_encoder on heap */
    ws2812b_encoder_t* ws2812b_encoder = rmt_alloc_encoder_mem(sizeof(ws2812b_encoder_t));
    if (!ws2812b_encoder) {
        return ESP_ERR_NO_MEM; /*!< Heap allocation failed */
    }

    /** Initialize sub-encoder pointers */
    ws2812b_encoder->bytes_encoder = NULL; /*!< Will hold bit waveform encoder */
    ws2812b_encoder->copy_encoder = NULL;  /*!< Will hold reset-symbol encoder */

    /** Create pixel byte waveform encoder (bit timing config) */
    rmt_bytes_encoder_config_t rmt_bytes_encoder_config = RMT_BYTES_ENCODER_CONFIG_DEFAULT();
    ret = rmt_new_bytes_encoder(&rmt_bytes_encoder_config, &ws2812b_encoder->bytes_encoder);
    if (ret != ESP_OK) {
        free(ws2812b_encoder);
        return ret;
    }

    /** Create copy encoder for reset symbol transmission */
    rmt_copy_encoder_config_t rmt_copy_encoder_config = {};
    ret = rmt_new_copy_encoder(&rmt_copy_encoder_config, &ws2812b_encoder->copy_encoder);
    if (ret != ESP_OK) {
        rmt_del_encoder(ws2812b_encoder->bytes_encoder);
        free(ws2812b_encoder);
        return ret;
    }

    /** Bind RMT encoder interface callbacks */
    ws2812b_encoder->base.encode =
        ws2812b_encoder_encode; /*!< Pixel byte encoding stage callback */
    ws2812b_encoder->base.del =
        ws2812b_encoder_del; /*!< Cleanup callback for composite + sub-encoders */
    ws2812b_encoder->base.reset =
        ws2812b_encoder_reset; /*!< Reset callback to restore encoder FSM */

    /** Assign precomputed WS2812B reset symbol */
    ws2812b_encoder->reset_code = WS2812B_RESET_CODE_DEFAULT();
    ws2812b_encoder->state = WS2812B_ENCODER_STATE_SEND_DATA;

    *ret_encoder = &ws2812b_encoder->base; /*!< Return base interface pointer as encoder handle */
    return ESP_OK;
}