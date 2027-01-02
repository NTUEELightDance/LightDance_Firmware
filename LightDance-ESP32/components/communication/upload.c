#include "upload.h"

#include <stdlib.h>
#include <string.h>

#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "pattern.h"

static const char* TAG = "upload";

#define STORAGE_LABEL "storage"

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static upload_status_t s_status = {.state = UPLOAD_IDLE}; // Guarded by s_lock.

// TODO: replace these four with the storage component's API once it exists. Until then the file is
// downloaded and checked, then thrown away.
static esp_err_t storage_begin(uint64_t size) {
    return ESP_OK;
}

static esp_err_t storage_write(const void* data, size_t len) {
    return ESP_OK;
}

static esp_err_t storage_finish(void) {
    return ESP_OK;
}

static void storage_abort(void) {}

static void set_progress(uint64_t received, uint64_t total) {
    taskENTER_CRITICAL(&s_lock);
    s_status.received = received;
    s_status.total = total;
    taskEXIT_CRITICAL(&s_lock);
}

// Reads exactly len bytes. Returns how many arrived, or -1 if the connection failed.
static int read_full(esp_http_client_handle_t client, uint8_t* buf, int len) {
    int got = 0;

    while (got < len) {
        int ret = esp_http_client_read(client, (char*)buf + got, len - got);
        if (ret < 0)
            return -1;
        if (ret == 0)
            break;
        got += ret;
    }
    return got;
}

// Downloads and checks the whole file. Returns NULL on success, otherwise sets *msg and returns the
// error code.
static const char* download(esp_http_client_handle_t client, const char** msg) {
    if (esp_http_client_open(client, 0) != ESP_OK) {
        *msg = "cannot connect to the server";
        return "HTTP_FAIL";
    }

    int64_t content_length = esp_http_client_fetch_headers(client);
    if (esp_http_client_get_status_code(client) != 200) {
        *msg = "server did not answer 200";
        return "HTTP_FAIL";
    }

    uint8_t header[PATTERN_HEADER_SIZE];
    int got = read_full(client, header, sizeof(header));
    if (got < 0) {
        *msg = "connection lost";
        return "HTTP_FAIL";
    }
    if (got < (int)sizeof(header)) {
        *msg = "file is shorter than a header";
        return "SIZE_MISMATCH";
    }

    pattern_info_t info;
    *msg = pattern_check_header(header, &info);
    if (*msg)
        return "BAD_FORMAT";

    const esp_partition_t* partition =
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, STORAGE_LABEL);
    if (partition && info.file_size > partition->size) {
        *msg = "file is larger than the storage partition";
        return "TOO_LARGE";
    }
    if (content_length > 0 && (uint64_t)content_length != info.file_size) {
        *msg = "Content-Length does not match the header";
        return "SIZE_MISMATCH";
    }

    ESP_LOGI(TAG, "%" PRIu32 " frames of %" PRIu32 " bytes, %" PRIu64 " bytes in all",
             info.frame_count, info.frame_size, info.file_size);

    if (storage_begin(info.file_size) != ESP_OK ||
        storage_write(header, sizeof(header)) != ESP_OK) {
        *msg = "cannot write the file";
        return "STORAGE_FAIL";
    }
    set_progress(sizeof(header), info.file_size);

    uint8_t* frame = malloc(info.frame_size);
    if (!frame) {
        *msg = "frame does not fit in memory";
        return "NO_MEMORY";
    }

    const char* error = NULL;
    pattern_frames_t frames = {0};
    uint64_t received = sizeof(header);

    for (uint32_t i = 0; i < info.frame_count && !error; i++) {
        got = read_full(client, frame, info.frame_size);
        if (got < 0) {
            *msg = "connection lost";
            error = "HTTP_FAIL";
        } else if (got < (int)info.frame_size) {
            *msg = "file is shorter than the header says";
            error = "SIZE_MISMATCH";
        } else if ((*msg = pattern_check_frame(&info, &frames, frame)) != NULL) {
            error = "BAD_FORMAT";
        } else if (storage_write(frame, info.frame_size) != ESP_OK) {
            *msg = "cannot write the file";
            error = "STORAGE_FAIL";
        } else {
            received += info.frame_size;
            set_progress(received, info.file_size);
        }
    }
    free(frame);

    if (error)
        return error;

    uint8_t extra;
    if (read_full(client, &extra, 1) != 0) {
        *msg = "file is longer than the header says";
        return "SIZE_MISMATCH";
    }
    if (storage_finish() != ESP_OK) {
        *msg = "cannot write the file";
        return "STORAGE_FAIL";
    }
    return NULL;
}

static void upload_task(void* arg) {
    char* url = arg;
    const char* error = NULL;
    const char* msg = NULL;

    esp_http_client_config_t config = {
        .url = url,
        .timeout_ms = 10000,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);

    if (client) {
        error = download(client, &msg);
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
    } else {
        error = "HTTP_FAIL";
        msg = "bad URL or no memory";
    }

    if (error) {
        storage_abort();
        ESP_LOGW(TAG, "%s failed: %s (%s)", url, error, msg);
    } else {
        ESP_LOGI(TAG, "%s done", url);
    }
    free(url);

    taskENTER_CRITICAL(&s_lock);
    s_status.state = error ? UPLOAD_FAILED : UPLOAD_DONE;
    s_status.error = error;
    s_status.msg = msg;
    taskEXIT_CRITICAL(&s_lock);

    vTaskDelete(NULL);
}

esp_err_t upload_start(const char* url) {
    taskENTER_CRITICAL(&s_lock);
    bool running = s_status.state == UPLOAD_RUNNING;
    if (!running)
        s_status = (upload_status_t){.state = UPLOAD_RUNNING};
    taskEXIT_CRITICAL(&s_lock);

    if (running)
        return ESP_ERR_INVALID_STATE;

    char* copy = strdup(url);
    // TLS needs a large stack. Below the HTTP server's priority so that requests stay fast.
    if (copy && xTaskCreate(upload_task, "upload", 8192, copy, 3, NULL) == pdPASS)
        return ESP_OK;

    free(copy);
    taskENTER_CRITICAL(&s_lock);
    s_status = (upload_status_t){
        .state = UPLOAD_FAILED, .error = "NO_MEMORY", .msg = "cannot start the download"};
    taskEXIT_CRITICAL(&s_lock);
    return ESP_ERR_NO_MEM;
}

void upload_get_status(upload_status_t* status) {
    taskENTER_CRITICAL(&s_lock);
    *status = s_status;
    taskEXIT_CRITICAL(&s_lock);
}
