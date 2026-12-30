#include "ws2812b_encoder.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "ws2812b_config.h"

/** Composite RMT encoder for WS2812B*/
typedef struct {
    rmt_encoder_t base;           // Base RMT encoder interface
    rmt_encoder_t* bytes_encoder; // Sub-encoder translating RGB bytes into bit0/bit1 RMT symbols
    rmt_encoder_t* copy_encoder;  // Sub-encoder copying raw RMT symbols (used for reset pulse)
    int state;                    // Encoding state machine (sending pixel data or reset code)
    rmt_symbol_word_t reset_code; // Precomputed RMT symbol for the WS2812B low-level reset pulse
} ws2812b_encoder_t;

static RMT_ENCODER_FUNC_ATTR size_t ws2812b_encoder_encode(rmt_encoder_t* rmt_encoder,
                                                           rmt_channel_handle_t rmt_channel,
                                                           const void* buffer, size_t buffer_size,
                                                           rmt_encode_state_t* ret_state) {
    /** retrieve rmt_encoder(pointer to base) and get the memory location of
       ws2812b_encoder(ws2812b_encoder_t) */
    ws2812b_encoder_t* ws2812b_encoder = __containerof(rmt_encoder, ws2812b_encoder_t, base);

    /** sub encoder handle (rmt_encoder_handle_t is a pointer to rmt_encoder_t)*/
    rmt_encoder_handle_t bytes_encoder = ws2812b_encoder->bytes_encoder;
    rmt_encoder_handle_t copy_encoder = ws2812b_encoder->copy_encoder;

    size_t encoded_symbols = 0;

    /*
        RMT_ENCODING_RESET = 00
        RMT_ENCODING_COMPLETE = 01
        RMT_ENCODING_MEM_FULL = 10
    */

    /**  Session state from sub-encoder calls */
    rmt_encode_state_t session_state = RMT_ENCODING_RESET;
    /** Output flags to return */
    rmt_encode_state_t state = RMT_ENCODING_RESET;

    switch (ws2812b_encoder->state) {
        case 0: /** Encode pixel bytes */
            encoded_symbols += bytes_encoder->encode(bytes_encoder, rmt_channel, buffer,
                                                     buffer_size, &session_state);
            if (session_state & RMT_ENCODING_COMPLETE) {
                ws2812b_encoder->state = 1; // switch state only when encoding is complete
            }
            if (session_state & RMT_ENCODING_MEM_FULL) {
                state |= RMT_ENCODING_MEM_FULL;
                break; /** Abort on RMT symbol memory full */
            }
        // fall-through
        case 1: /** complete encoding, send WS2812B reset symbol */
            encoded_symbols +=
                copy_encoder->encode(copy_encoder, rmt_channel, &ws2812b_encoder->reset_code,
                                     sizeof(ws2812b_encoder->reset_code), &session_state);
            if (session_state & RMT_ENCODING_COMPLETE) {
                ws2812b_encoder->state = 0; // reset FSM state
                state |= RMT_ENCODING_COMPLETE;
            }
            if (session_state & RMT_ENCODING_MEM_FULL) {
                state |= RMT_ENCODING_MEM_FULL; // Re-arm reset on next call
            }
            break;
    }

    *ret_state = state;
    return encoded_symbols;
}

esp_err_t rmt_new_encoder(rmt_encoder_handle_t* ret_encoder) {
    esp_err_t ret = ESP_OK;
    if (ret == NULL) {
        *ret_encoder = NULL;
        return ESP_ERR_INVALID_ARG;
    }

    *ret_encoder = NULL; /*!< Clear output before allocation */
    ws2812b_encoder_t* ws2812b_encoder = calloc(1, sizeof(ws2812b_encoder_t));
    if (!ws2812b_encoder) {
        return ESP_ERR_NO_MEM; /*!< Heap allocation failed */
    }
}