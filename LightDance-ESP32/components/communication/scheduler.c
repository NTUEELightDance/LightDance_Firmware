#include "scheduler.h"

#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_wifi.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char* TAG = "scheduler";

#define MIN_DELAY_US (20 * 1000LL)

// Crystals differ by about 40 ppm (36 ms over 15 min), so read the TSF again every
// RESYNC_INTERVAL_US while waiting, and once more shortly before firing. The router is assumed
// never to restart during a show, so every correction is applied.
#define RESYNC_INTERVAL_US (10 * 1000 * 1000LL)
#define RESYNC_BEFORE_US (500 * 1000LL)

static SemaphoreHandle_t s_mutex = NULL;
static esp_timer_handle_t s_timer_handle = NULL;

// Guarded by s_mutex.
static bool s_pending = false;
static int64_t s_target_tsf = 0;
static int64_t s_target_local = 0;
static void (*s_task)(void*) = NULL;
static void* s_user_ctx = NULL;

static bool s_has_fired = false;
static int64_t s_last_target_tsf = 0;
static int64_t s_last_fired_tsf = 0;
static void* s_last_user_ctx = NULL;

// Converts a TSF time to esp_timer time.
static esp_err_t tsf_to_local(int64_t target_tsf, int64_t* target_local) {
    int64_t now_tsf = esp_wifi_get_tsf_time(WIFI_IF_STA);
    int64_t now_local = esp_timer_get_time();

    if (now_tsf == 0) {
        return ESP_ERR_INVALID_STATE;
    }

    *target_local = now_local + (target_tsf - now_tsf);
    return ESP_OK;
}

// Waits until RESYNC_BEFORE_US before the target, but at most RESYNC_INTERVAL_US at a time. Waits
// until the target itself once it is closer than RESYNC_BEFORE_US.
static esp_err_t start_timer(void) {
    int64_t remaining = s_target_local - esp_timer_get_time();

    if (remaining > RESYNC_BEFORE_US) {
        remaining -= RESYNC_BEFORE_US;
        if (remaining > RESYNC_INTERVAL_US) {
            remaining = RESYNC_INTERVAL_US;
        }
    } else if (remaining < 0) {
        remaining = 0;
    }

    return esp_timer_start_once(s_timer_handle, remaining);
}

static void resync(void) {
    int64_t target_local;

    if (tsf_to_local(s_target_tsf, &target_local) != ESP_OK) {
        ESP_LOGW(TAG, "No TSF, keeping the original time");
        return;
    }

    s_target_local = target_local;
}

static void timer_callback(void* arg) {
    bool fired = false;
    int64_t target_tsf = 0, fired_tsf = 0;

    xSemaphoreTake(s_mutex, portMAX_DELAY);

    if (s_pending) {
        if (s_target_local > esp_timer_get_time()) {
            resync();
            start_timer();
        } else {
            s_pending = false;
            s_has_fired = true;
            s_last_target_tsf = s_target_tsf;
            s_last_fired_tsf = esp_wifi_get_tsf_time(WIFI_IF_STA);
            s_last_user_ctx = s_user_ctx;
            s_task(s_user_ctx);
            fired = true;
            target_tsf = s_last_target_tsf;
            fired_tsf = s_last_fired_tsf;
        }
    }

    xSemaphoreGive(s_mutex);

    // After the task and outside the lock, so logging never delays the task.
    if (fired) {
        ESP_LOGI(TAG, "Fired at TSF %" PRId64 ", %" PRId64 " us after the target", fired_tsf,
                 fired_tsf - target_tsf);
    }
}

esp_err_t scheduler_init(void) {
    ESP_RETURN_ON_FALSE(s_mutex == NULL, ESP_ERR_INVALID_STATE, TAG, "Already initialized");

    const esp_timer_create_args_t config = {
        .callback = timer_callback,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "scheduler",
    };
    ESP_RETURN_ON_ERROR(esp_timer_create(&config, &s_timer_handle), TAG, "Failed to create timer");

    s_mutex = xSemaphoreCreateMutex();
    ESP_RETURN_ON_FALSE(s_mutex != NULL, ESP_ERR_NO_MEM, TAG, "Failed to create mutex");

    return ESP_OK;
}

static esp_err_t schedule_locked(void (*task)(void*), void* user_ctx, int64_t target_tsf) {
    if (s_pending && s_target_tsf == target_tsf && s_task == task && s_user_ctx == user_ctx) {
        return ESP_OK;
    }

    int64_t target_local;
    esp_err_t err = tsf_to_local(target_tsf, &target_local);
    if (err != ESP_OK) {
        return err;
    }

    int64_t delay = target_local - esp_timer_get_time();
    if (delay < MIN_DELAY_US) {
        return ESP_ERR_TIMEOUT;
    }

    esp_timer_stop(s_timer_handle);

    s_target_tsf = target_tsf;
    s_target_local = target_local;
    s_task = task;
    s_user_ctx = user_ctx;

    err = start_timer();
    s_pending = err == ESP_OK;
    return err;
}

esp_err_t delayed_execute_at(void (*task)(void*), void* user_ctx, int64_t target_tsf) {
    ESP_RETURN_ON_FALSE(s_mutex != NULL, ESP_FAIL, TAG, "Not initialized");
    ESP_RETURN_ON_FALSE(task != NULL, ESP_FAIL, TAG, "No task");

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    esp_err_t err = schedule_locked(task, user_ctx, target_tsf);
    xSemaphoreGive(s_mutex);

    return err;
}

esp_err_t delayed_execute_cancel(void) {
    ESP_RETURN_ON_FALSE(s_mutex != NULL, ESP_FAIL, TAG, "Not initialized");

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    esp_timer_stop(s_timer_handle);
    s_pending = false;
    xSemaphoreGive(s_mutex);

    return ESP_OK;
}

bool delayed_execute_get_pending(int64_t* target_tsf, int64_t* remaining_us, void** user_ctx) {
    ESP_RETURN_ON_FALSE(s_mutex != NULL, false, TAG, "Not initialized");

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool pending = s_pending;
    if (pending) {
        *target_tsf = s_target_tsf;
        // From the local clock, so it still works while Wi-Fi is down.
        *remaining_us = s_target_local - esp_timer_get_time();
        if (*remaining_us < 0) {
            *remaining_us = 0;
        }
        *user_ctx = s_user_ctx;
    }
    xSemaphoreGive(s_mutex);

    return pending;
}

bool delayed_execute_get_last_fire(int64_t* target_tsf, int64_t* fired_tsf, void** user_ctx) {
    ESP_RETURN_ON_FALSE(s_mutex != NULL, false, TAG, "Not initialized");

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool has_fired = s_has_fired;
    if (has_fired) {
        *target_tsf = s_last_target_tsf;
        *fired_tsf = s_last_fired_tsf;
        *user_ctx = s_last_user_ctx;
    }
    xSemaphoreGive(s_mutex);

    return has_fired;
}
