#pragma once

#include <stdint.h>

typedef enum {
    APP_STATE_READY,
    APP_STATE_PLAYING,
    APP_STATE_TESTING,
    APP_STATE_ERROR,
} app_state_t;

typedef enum {
    APP_EVENT_PLAY,
    APP_EVENT_STOP,
    APP_EVENT_TEST,
    APP_EVENT_ERROR,
} app_event_type_t;

typedef struct {
    app_event_type_t type;

    union {
        struct {
            uint8_t r, g, b;
        } test;
    } data;
} app_event_t;

void app_fsm_dispatch(const app_event_t* event);
app_state_t app_fsm_get_state(void);
