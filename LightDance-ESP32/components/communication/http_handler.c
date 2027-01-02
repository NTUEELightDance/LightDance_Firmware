#include "http_handler.h"

#include <strings.h>

#include "esp_app_desc.h"
#include "esp_check.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"

#include "freertos/FreeRTOS.h"

#include "app.h"
#include "http_server.h"
#include "scheduler.h"
#include "upload.h"

#include "cJSON.h"

static const char* TAG = "http_handler";

#define HTTP_409 "409 Conflict"
#define HTTP_501 "501 Not Implemented"
#define HTTP_503 "503 Service Unavailable"

// cJSON stores numbers as double, which is exact only up to 2^53.
#define MAX_EXACT_INTEGER 9007199254740992.0

static cJSON* recv_json(httpd_req_t* req) {
    char buf[256];
    size_t size = req->content_len;

    if (size == 0 || size >= sizeof(buf)) {
        return NULL;
    }

    size_t received = 0;
    while (received < size) {
        int ret = httpd_req_recv(req, buf + received, size - received);
        if (ret <= 0)
            return NULL;
        received += ret;
    }

    buf[received] = '\0';
    return cJSON_Parse(buf);
}

static esp_err_t send_ok(httpd_req_t* req) {
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

// error is for programs to compare, msg is for people to read. Neither is escaped.
static esp_err_t send_error(httpd_req_t* req, const char* status, const char* error,
                            const char* msg) {
    ESP_LOGW(TAG, "%s %s: %s %s", req->uri, status, error, msg);

    char response[160];
    snprintf(response, sizeof(response), "{\"ok\":false,\"error\":\"%s\",\"msg\":\"%s\"}", error,
             msg);

    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, response);
}

static esp_err_t send_bad_json(httpd_req_t* req) {
    return send_error(req, HTTPD_400, "BAD_JSON", "body is not valid JSON");
}

// For commands that other components do not support yet, so that callers do not take them as done.
static esp_err_t send_not_implemented(httpd_req_t* req) {
    return send_error(req, HTTP_501, "NOT_IMPLEMENTED", "not supported by this firmware yet");
}

// Delay light, like legacy's preparation light: solid red from when a play is accepted, for
// prep_ms. It always goes off PREP_MARGIN_US before the play, so the app has left its test state
// when the play arrives.
#define PREP_MARGIN_US (100 * 1000LL)

static esp_timer_handle_t s_prep_timer = NULL;
static portMUX_TYPE s_prep_lock = portMUX_INITIALIZER_UNLOCKED;
static bool s_prep_on = false;
// The play the light was shown for, so resending the same play does not light it again.
static int64_t s_prep_target_tsf = -1;

// Stops the light's timer and returns whether the light was on. The caller turns it off.
static bool prep_light_take(void) {
    esp_timer_stop(s_prep_timer);

    taskENTER_CRITICAL(&s_prep_lock);
    bool was_on = s_prep_on;
    s_prep_on = false;
    taskEXIT_CRITICAL(&s_prep_lock);

    return was_on;
}

static void prep_light_off(void) {
    if (prep_light_take()) {
        app_send_stop();
        ESP_LOGI(TAG, "delay light off");
    }
}

static void prep_timer_callback(void* arg) {
    prep_light_off();
}

static void prep_light_on(int64_t target_tsf, int64_t duration_us) {
    if (target_tsf == s_prep_target_tsf)
        return;
    s_prep_target_tsf = target_tsf;

    esp_timer_stop(s_prep_timer);
    taskENTER_CRITICAL(&s_prep_lock);
    s_prep_on = true;
    taskEXIT_CRITICAL(&s_prep_lock);

    app_send_test_solid(255, 0, 0);
    esp_timer_start_once(s_prep_timer, duration_us);
    ESP_LOGI(TAG, "delay light on for %" PRId64 " ms", duration_us / 1000);
}

// from_ms, the position in the pattern to start from, travels through the scheduler as user_ctx.
static void delayed_app_send_play(void* user_ctx) {
    uint32_t from_ms = (uint32_t)(uintptr_t)user_ctx;

    // Normally already off; if not, the app must leave its test state before the play. No log
    // here, so the play is not delayed.
    if (prep_light_take())
        app_send_stop();

    // TODO: app_send_play_from(from_ms) once the app can start in the middle of a pattern. Until
    // then post_api_play only schedules from_ms 0.
    (void)from_ms;
    app_send_play();
}

static esp_err_t post_api_play(httpd_req_t* req) {
    cJSON* json = recv_json(req);
    if (!json)
        return send_bad_json(req);

    const cJSON* play_at = cJSON_GetObjectItemCaseSensitive(json, "play_at");
    bool is_number = cJSON_IsNumber(play_at);
    double value = is_number ? play_at->valuedouble : 0;

    // Optional: where in the pattern to start, so a paused show can resume in sync.
    const cJSON* from = cJSON_GetObjectItemCaseSensitive(json, "from_ms");
    bool from_ok = from == NULL || cJSON_IsNumber(from);
    double from_value = cJSON_IsNumber(from) ? from->valuedouble : 0;

    // Optional: how long to show the delay light, from now.
    const cJSON* prep = cJSON_GetObjectItemCaseSensitive(json, "prep_ms");
    bool prep_ok = prep == NULL || cJSON_IsNumber(prep);
    double prep_value = cJSON_IsNumber(prep) ? prep->valuedouble : 0;
    cJSON_Delete(json);

    if (!is_number)
        return send_error(req, HTTPD_400, "MISSING_FIELD", "play_at must be a number");

    if (value < 0 || value > MAX_EXACT_INTEGER)
        return send_error(req, HTTPD_400, "BAD_VALUE", "play_at is out of range");

    if (!from_ok || from_value < 0 || from_value > UINT32_MAX)
        return send_error(req, HTTPD_400, "BAD_VALUE", "from_ms must be a number from 0 to 2^32-1");

    if (!prep_ok || prep_value < 0 || prep_value > UINT32_MAX)
        return send_error(req, HTTPD_400, "BAD_VALUE", "prep_ms must be a number from 0 to 2^32-1");

    uint32_t from_ms = (uint32_t)from_value;
    uint32_t prep_ms = (uint32_t)prep_value;
    if (from_ms != 0)
        return send_error(req, HTTP_501, "NOT_IMPLEMENTED", "the app cannot start mid-pattern yet");

    // A play during an upload could start on a half-written pattern.
    upload_status_t upload;
    upload_get_status(&upload);
    if (upload.state == UPLOAD_RUNNING)
        return send_error(req, HTTP_409, "BAD_STATE", "an upload is running");

    int64_t play_at_tsf = (int64_t)value;
    esp_err_t err =
        delayed_execute_at(delayed_app_send_play, (void*)(uintptr_t)from_ms, play_at_tsf);

    ESP_LOGI(TAG, "play at %" PRId64 " from %" PRIu32 " ms, prep %" PRIu32 " ms: %s", play_at_tsf,
             from_ms, prep_ms, esp_err_to_name(err));

    if (err == ESP_OK) {
        int64_t pending_tsf, remaining_us;
        void* pending_ctx;
        int64_t light_us = 0;
        if (delayed_execute_get_pending(&pending_tsf, &remaining_us, &pending_ctx)) {
            light_us = remaining_us - PREP_MARGIN_US;
            if ((int64_t)prep_ms * 1000 < light_us)
                light_us = (int64_t)prep_ms * 1000;
        }

        if (light_us > 0) {
            prep_light_on(play_at_tsf, light_us);
        } else {
            s_prep_target_tsf = -1;
            prep_light_off();
        }
    }

    switch (err) {
        case ESP_OK:
            return send_ok(req);
        case ESP_ERR_INVALID_STATE:
            return send_error(req, HTTP_503, "TSF_NOT_READY", "no beacon received yet");
        case ESP_ERR_TIMEOUT:
            return send_error(req, HTTPD_400, "TSF_PAST", "play_at is past or within 20 ms");
        default:
            return send_error(req, HTTPD_500, "SCHEDULE_FAIL", esp_err_to_name(err));
    }
}

static esp_err_t post_api_pause(httpd_req_t* req) {
    ESP_LOGI(TAG, "pause");

    // TODO: app_pause()

    return send_not_implemented(req);
}

static esp_err_t post_api_stop(httpd_req_t* req) {
    ESP_LOGI(TAG, "stop");

    // Cancel first, otherwise a scheduled play could start after this stop. The stop also turns
    // the delay light off.
    delayed_execute_cancel();
    s_prep_target_tsf = -1;
    if (prep_light_take())
        ESP_LOGI(TAG, "delay light off");
    app_send_stop();

    return send_ok(req);
}

// Like legacy LPS_CMD_CANCEL: drops the scheduled play and its delay light, but leaves whatever is
// playing now alone.
static esp_err_t post_api_cancel(httpd_req_t* req) {
    ESP_LOGI(TAG, "cancel");

    delayed_execute_cancel();
    s_prep_target_tsf = -1;
    prep_light_off();

    return send_ok(req);
}

static bool is_color_value(const cJSON* item) {
    return cJSON_IsNumber(item) && item->valuedouble >= 0 && item->valuedouble <= 255;
}

static esp_err_t post_api_test(httpd_req_t* req) {
    cJSON* json = recv_json(req);
    if (!json)
        return send_bad_json(req);

    const cJSON* mode = cJSON_GetObjectItemCaseSensitive(json, "mode");
    esp_err_t ret;

    if (!cJSON_IsString(mode)) {
        ret = send_error(req, HTTPD_400, "MISSING_FIELD", "mode must be a string");
    } else if (strcmp(mode->valuestring, "solid") == 0) {
        const cJSON* color = cJSON_GetObjectItemCaseSensitive(json, "color");
        const cJSON* r = cJSON_GetObjectItemCaseSensitive(color, "r");
        const cJSON* g = cJSON_GetObjectItemCaseSensitive(color, "g");
        const cJSON* b = cJSON_GetObjectItemCaseSensitive(color, "b");

        if (is_color_value(r) && is_color_value(g) && is_color_value(b)) {
            ESP_LOGI(TAG, "test solid: %d %d %d", r->valueint, g->valueint, b->valueint);
            app_send_test_solid(r->valueint, g->valueint, b->valueint);
            ret = send_ok(req);
        } else {
            ret = send_error(req, HTTPD_400, "BAD_VALUE", "color needs r, g and b from 0 to 255");
        }
    } else if (strcmp(mode->valuestring, "rainbow") == 0) {
        ESP_LOGI(TAG, "test rainbow");
        // TODO: app_send_test_rainbow() once the app has it.
        ret = send_not_implemented(req);
    } else {
        ret = send_error(req, HTTPD_400, "BAD_VALUE", "mode must be solid or rainbow");
    }

    cJSON_Delete(json);
    return ret;
}

static esp_err_t post_api_reset(httpd_req_t* req) {
    ESP_LOGI(TAG, "reset");

    // TODO: app_reset()

    return send_not_implemented(req);
}

static esp_err_t post_api_upload(httpd_req_t* req) {
    cJSON* json = recv_json(req);
    if (!json)
        return send_bad_json(req);

    const cJSON* url = cJSON_GetObjectItemCaseSensitive(json, "url");
    esp_err_t ret;

    if (!cJSON_IsString(url) || url->valuestring[0] == '\0') {
        ret = send_error(req, HTTPD_400, "MISSING_FIELD", "url must be a non-empty string");
    } else if (strncasecmp(url->valuestring, "http://", 7) != 0) {
        // Only the local network: no TLS, so the download is as fast as it can be.
        ret = send_error(req, HTTPD_400, "BAD_VALUE", "url must start with http://");
    } else {
        // An upload means the show is not running: drop everything pending so the pattern is not
        // replaced under a scheduled play, and the download gets the whole link.
        delayed_execute_cancel();
        s_prep_target_tsf = -1;
        prep_light_off();

        esp_err_t err = upload_start(url->valuestring);
        ESP_LOGI(TAG, "upload %s: %s", url->valuestring, esp_err_to_name(err));

        if (err == ESP_OK)
            ret = send_ok(req);
        else if (err == ESP_ERR_INVALID_STATE)
            ret = send_error(req, HTTP_409, "BAD_STATE", "an upload is already running");
        else
            ret = send_error(req, HTTPD_500, "NO_MEMORY", "cannot start the download");
    }

    cJSON_Delete(json);
    return ret;
}

static esp_err_t post_api_update(httpd_req_t* req) {
    cJSON* json = recv_json(req);
    if (!json)
        return send_bad_json(req);

    const cJSON* url = cJSON_GetObjectItemCaseSensitive(json, "url");
    esp_err_t ret;

    if (cJSON_IsString(url) && url->valuestring[0] != '\0') {
        ESP_LOGI(TAG, "update: %s", url->valuestring);
        // TODO: app_http_ota(url) once the app has it; the app downloads and flashes the firmware.
        // Before calling it, cancel everything pending like post_api_upload does.
        ret = send_not_implemented(req);
    } else {
        ret = send_error(req, HTTPD_400, "MISSING_FIELD", "url must be a non-empty string");
    }

    cJSON_Delete(json);
    return ret;
}

static esp_err_t get_api_time(httpd_req_t* req) {
    int64_t tsf = esp_wifi_get_tsf_time(WIFI_IF_STA);

    if (tsf == 0) {
        return send_error(req, HTTP_503, "TSF_NOT_READY", "no beacon received yet");
    }

    char response[32];
    snprintf(response, sizeof(response), "{\"tsf_us\":%" PRId64 "}", tsf);
    ESP_LOGI(TAG, "time: %s", response);

    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, response);
}

static const char* reset_reason_name(esp_reset_reason_t reason) {
    switch (reason) {
        case ESP_RST_POWERON:
            return "POWERON";
        case ESP_RST_EXT:
            return "EXT";
        case ESP_RST_SW:
            return "SW";
        case ESP_RST_PANIC:
            return "PANIC";
        case ESP_RST_INT_WDT:
            return "INT_WDT";
        case ESP_RST_TASK_WDT:
            return "TASK_WDT";
        case ESP_RST_WDT:
            return "WDT";
        case ESP_RST_DEEPSLEEP:
            return "DEEPSLEEP";
        case ESP_RST_BROWNOUT:
            return "BROWNOUT";
        default:
            return "UNKNOWN";
    }
}

static esp_err_t get_api_status(httpd_req_t* req) {
    // TODO: battery_mV from app_get_status() once the app has it; null until then.

    uint8_t mac[6] = {0};
    int rssi = 0;
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    esp_wifi_sta_get_rssi(&rssi);

    // A list so more commands (e.g. pause) can be added later; only play exists for now.
    char pending[128] = "[]";
    int64_t pending_tsf, remaining_us;
    void* pending_ctx;
    if (delayed_execute_get_pending(&pending_tsf, &remaining_us, &pending_ctx))
        snprintf(pending, sizeof(pending),
                 "[{\"cmd\":\"play\",\"target_tsf\":%" PRId64 ",\"remaining_us\":%" PRId64
                 ",\"from_ms\":%" PRIu32 "}]",
                 pending_tsf, remaining_us, (uint32_t)(uintptr_t)pending_ctx);

    char last_fire[128] = "null";
    int64_t target_tsf, fired_tsf;
    void* fired_ctx;
    if (delayed_execute_get_last_fire(&target_tsf, &fired_tsf, &fired_ctx))
        snprintf(last_fire, sizeof(last_fire),
                 "{\"cmd\":\"play\",\"target_tsf\":%" PRId64 ",\"fired_tsf\":%" PRId64
                 ",\"from_ms\":%" PRIu32 "}",
                 target_tsf, fired_tsf, (uint32_t)(uintptr_t)fired_ctx);

    // The latest upload, so the PC can follow its progress and see how it ended.
    char job[224] = "null";
    upload_status_t upload;
    upload_get_status(&upload);
    if (upload.state != UPLOAD_IDLE) {
        static const char* const state_names[] = {"idle", "running", "done", "failed"};
        int progress = upload.total ? (int)(upload.received * 100 / upload.total) : 0;
        char error[128] = "null";
        if (upload.error)
            snprintf(error, sizeof(error), "{\"error\":\"%s\",\"msg\":\"%s\"}", upload.error,
                     upload.msg);
        snprintf(job, sizeof(job),
                 "{\"type\":\"upload\",\"state\":\"%s\",\"progress\":%d,\"error\":%s}",
                 state_names[upload.state], progress, error);
    }

    char response[768];
    snprintf(response, sizeof(response),
             "{\"rssi\":%d,\"battery_mV\":null,\"mac\":\"" MACSTR "\","
             "\"pending\":%s,\"last_fire\":%s,\"job\":%s,\"reset_reason\":\"%s\",\"fw\":\"%s\"}",
             rssi, MAC2STR(mac), pending, last_fire, job, reset_reason_name(esp_reset_reason()),
             esp_app_get_description()->version);
    ESP_LOGI(TAG, "status: %s", response);

    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, response);
}

esp_err_t http_register_api() {
    ESP_RETURN_ON_ERROR(scheduler_init(), TAG, "Failed to initialize scheduler");

    const esp_timer_create_args_t prep_timer_config = {
        .callback = prep_timer_callback,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "prep_light",
    };
    ESP_RETURN_ON_ERROR(esp_timer_create(&prep_timer_config, &s_prep_timer), TAG,
                        "Failed to create delay light timer");

    http_server_register_post("/api/play", post_api_play, NULL);
    http_server_register_post("/api/pause", post_api_pause, NULL);
    http_server_register_post("/api/stop", post_api_stop, NULL);
    http_server_register_post("/api/cancel", post_api_cancel, NULL);
    http_server_register_post("/api/test", post_api_test, NULL);
    http_server_register_post("/api/reset", post_api_reset, NULL);
    http_server_register_post("/api/upload", post_api_upload, NULL);
    http_server_register_post("/api/update", post_api_update, NULL);

    http_server_register_get("/api/time", get_api_time, NULL);
    http_server_register_get("/api/status", get_api_status, NULL);

    return ESP_OK;
}
