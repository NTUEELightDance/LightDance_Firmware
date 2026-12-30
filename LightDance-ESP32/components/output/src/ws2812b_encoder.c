#include "ws2812b_encoder.h"
#include "esp_check.h"

static const char* TAG = "ws2812B_encoder";

// Composite RMT encoder for WS2812B,
typedef struct {
    rmt_encoder_t base;           // Base RMT encoder interface
    rmt_encoder_t* bytes_encoder; // Sub-encoder translating RGB bytes into bit0/bit1 RMT symbols
    rmt_encoder_t* copy_encoder;  // Sub-encoder copying raw RMT symbols (used for reset pulse)
    int state;                    // Encoding state machine (sending pixel data or reset code)
    rmt_symbol_word_t reset_code; // Precomputed RMT symbol for the WS2812B low-level reset pulse
} ws2812b_encoder_t;

static RMT_ENCODER_FUNC_ATTR

    esp_err_t
    rmt_new_encoder(rmt_encoder_handle_t* ret_encoder) {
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