#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t scheduler_init(void);

// Runs task(user_ctx) when the Wi-Fi TSF reaches target_tsf (us). Only one task can be pending: a
// new one replaces the old one, and repeating the same task, user_ctx and target changes nothing.
// task runs in the esp_timer task with the scheduler locked: it must not block or use this API.
//
// ESP_ERR_INVALID_STATE: no TSF yet (not connected, or no beacon received)
// ESP_ERR_TIMEOUT:       target has passed or is less than 20 ms away
esp_err_t delayed_execute_at(void (*task)(void*), void* user_ctx, int64_t target_tsf);

// Once this returns, the pending task will not run.
esp_err_t delayed_execute_cancel(void);

// Returns whether a task is pending, and if so its target TSF, how long until it runs (us) and its
// user_ctx.
bool delayed_execute_get_pending(int64_t* target_tsf, int64_t* remaining_us, void** user_ctx);

// Returns whether a task has fired since boot, and if so the target TSF, the TSF read just before
// the task ran, and its user_ctx.
bool delayed_execute_get_last_fire(int64_t* target_tsf, int64_t* fired_tsf, void** user_ctx);

#ifdef __cplusplus
}
#endif
