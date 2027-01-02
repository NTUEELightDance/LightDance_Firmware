#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

// Blocks until connected, or returns ESP_ERR_TIMEOUT after 30 s.
// Reconnection keeps running in the background in both cases.
esp_err_t wifi_connect(const char* ssid, const char* pwd);

#ifdef __cplusplus
}
#endif
