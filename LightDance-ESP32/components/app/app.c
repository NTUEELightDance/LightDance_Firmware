#include "app.h"

#include "app_fsm.h"

#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static QueueHandle_t s_queue = NULL;
static TaskHandle_t s_task_handle = NULL;

static void app_task(void*) {
    app_event_t event;

    while (true) {
        xQueueReceive(s_queue, &event, portMAX_DELAY);
        app_fsm_dispatch(&event);
    }
}

esp_err_t app_init(void) {
    s_queue = xQueueCreate(50, sizeof(app_event_t));
    xTaskCreatePinnedToCore(app_task, "app_task", 8192, NULL, 5, &s_task_handle, 1);

    return ESP_OK;
}

esp_err_t app_send_play(void) {
    app_event_t event;
    event.type = APP_EVENT_PLAY;
    xQueueSend(s_queue, &event, 0);
    return ESP_OK;
}

esp_err_t app_send_stop(void) {
    app_event_t event;
    event.type = APP_EVENT_STOP;
    xQueueSend(s_queue, &event, 0);
    return ESP_OK;
}

esp_err_t app_send_test_solid(uint8_t r, uint8_t g, uint8_t b) {
    app_event_t event;
    event.type = APP_EVENT_PLAY;
    event.data.test.r = r;
    event.data.test.g = g;
    event.data.test.b = b;
    xQueueSend(s_queue, &event, 0);
    return ESP_OK;
}
