#include "app_fsm.h"

static app_state_t g_app_state = APP_STATE_READY;

static void transition_to(app_state_t next_state) {
    g_app_state = next_state;
}

static void handle_ready(const app_event_t* event) {
    switch (event->type) {
        case APP_EVENT_PLAY:
            transition_to(APP_STATE_PLAYING);
            break;
        case APP_EVENT_TEST:
            transition_to(APP_STATE_TESTING);
            break;
        case APP_EVENT_ERROR:
            transition_to(APP_STATE_ERROR);
            break;
        default:
            break;
    }
}

static void handle_playing(const app_event_t* event) {
    switch (event->type) {
        case APP_EVENT_STOP:
            transition_to(APP_STATE_READY);
            break;
        case APP_EVENT_ERROR:
            transition_to(APP_STATE_ERROR);
            break;
        default:
            break;
    }
}

static void handle_testing(const app_event_t* event) {
    switch (event->type) {
        case APP_EVENT_TEST:
            transition_to(APP_STATE_TESTING);
            break;
        case APP_EVENT_STOP:
            transition_to(APP_STATE_READY);
            break;
        case APP_EVENT_ERROR:
            transition_to(APP_STATE_ERROR);
            break;
        default:
            break;
    }
}

static void handle_error(const app_event_t* event) {
    switch (event->type) {
        default:
            break;
    }
}

void app_fsm_dispatch(const app_event_t* event) {
    switch (g_app_state) {
        case APP_STATE_READY:
            handle_ready(event);
            break;
        case APP_STATE_PLAYING:
            handle_playing(event);
            break;
        case APP_STATE_TESTING:
            handle_testing(event);
            break;
        case APP_STATE_ERROR:
            break;
        default:
            break;
    }
}

app_state_t app_fsm_get_state(void) {
    return g_app_state;
}
