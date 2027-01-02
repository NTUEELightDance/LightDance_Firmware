#include "storage_writer.h"
#include "esp_err.h"
#include "esp_log.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>

static const char* TAG = "storage_functions";
static FILE* file = NULL;

esp_err_t storage_open(const char* file_path) {
    ESP_LOGI(TAG, "Opening file");

    if (file_path == NULL) {
        ESP_LOGE(TAG, "file open rejected: path is NULL");
        return ESP_ERR_INVALID_ARG;
    }

    if (file != NULL) {
        ESP_LOGW(TAG,
                 "file open request ignored because another output file is already open: "
                 "requested_path=%s",
                 file_path);
        return ESP_ERR_INVALID_STATE;
    }

    file = fopen(file_path, "wb");
    if (file == NULL) {
        ESP_LOGE(TAG, "file open failed: path=%s mode=wb errno=%d (%s)", file_path, errno,
                 strerror(errno));
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "output file opened: path=%s", file_path);
    return ESP_OK;
}

esp_err_t storage_write(const void* data, size_t len) {
    if (file == NULL) {
        ESP_LOGE(TAG, "file write rejected: no output file is open requested_bytes=%u",
                 (unsigned)len);
        return ESP_ERR_INVALID_STATE;
    }
    if (data == NULL && len > 0) {
        ESP_LOGE(TAG, "file write rejected: data pointer is NULL requested_bytes=%u",
                 (unsigned)len);
        return ESP_ERR_INVALID_ARG;
    }

    size_t bw = fwrite(data, 1, len, file);
    if (bw != len) {
        ESP_LOGE(TAG, "file write failed: written=%u requested=%u errno=%d (%s)", (unsigned)bw,
                 (unsigned)len, errno, strerror(errno));
        return ESP_FAIL;
    }

    return ESP_OK;
}

esp_err_t storage_close(void) {
    if (file == NULL) {
        ESP_LOGE(TAG, "file close rejected: no output file is open");
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t ret = ESP_OK;

    if (fflush(file) != 0) {
        ESP_LOGE(TAG, "file flush failed: errno=%d (%s)", errno, strerror(errno));
        ret = ESP_FAIL;
    }

    if (fclose(file) != 0) {
        ESP_LOGE(TAG, "file close failed: errno=%d (%s)", errno, strerror(errno));
        ret = ESP_FAIL;
    }
    file = NULL;
    return ret;
}